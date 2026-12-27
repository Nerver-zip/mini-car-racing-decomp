#include "mcr/launcher/updater.hpp"

#include "json.hpp"

#include "mcr/core/semver.hpp"
#include "mcr/launcher/profiles.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>

namespace mcr::launcher {
namespace fs = std::filesystem;
namespace {

using Kind = LauncherError::Kind;
constexpr std::uint64_t max_document = 4U << 20U;
constexpr std::size_t max_root_steps = 64;

fs::path trust_file(const fs::path &root) { return root / "trust.json"; }

bool usable(const Release &release, const UpdateContext &context) {
    return release.target == context.target && release.revoked.empty();
}

// Exclude failed trials before choosing a game that depends on the launcher.
std::optional<Release> newest_launcher(const Feed &feed, const Record &record,
                                       const UpdateContext &context) {
    for (auto &release : releases_for(feed, Component::launcher, context.target)) {
        const auto *installed = record.find(Component::launcher, release.version);
        if (usable(release, context) && older(context.launcher_version, release.version) &&
            (!installed || installed->health != Health::failed))
            return release;
    }
    return std::nullopt;
}

fs::path download_path(const Installation &installation, const Release &release) {
    // The hash is authenticated and hexadecimal.
    return installation.paths().downloads() / (release.sha256 + ".zip");
}

} // namespace

TrustState load_trust_state(const fs::path &root) {
    TrustState state;
    const auto text = platform::read_text(trust_file(root), max_document);
    if (!text)
        return state;
    try {
        const auto json = parse_json(*text);
        for (const auto &entry : field<Json>(json, "roots"))
            state.roots.push_back(entry.get<std::string>());
        const auto mark = [&](const char *key) {
            const auto entry = field<Json>(json, key);
            return FeedMark{field<std::uint64_t>(entry, "version"),
                            field<std::string>(entry, "sha256")};
        };
        state.stable = mark("stable");
        state.experimental = mark("experimental");
        return state;
    } catch (const std::exception &) {
        return {};
    }
}

void save_trust_state(const fs::path &root, const TrustState &state) {
    const auto mark = [](const FeedMark &value) {
        return Json{{"version", value.version}, {"sha256", value.sha256}};
    };
    platform::write_durable(trust_file(root), Json{{"roots", state.roots},
                                                   {"stable", mark(state.stable)},
                                                   {"experimental", mark(state.experimental)}}
                                                  .dump(1));
}

UpdateCheck check_for_updates(const fs::path &directory, HttpClient &http,
                              const UpdateContext &context, Channel channel, Seconds now,
                              ProgressSink &progress) {
    progress.phase("Checking for updates");
    auto state = load_trust_state(directory);
    auto root = context.root;
    std::vector<std::string> chain;
    for (const auto &text : state.roots) {
        try {
            root = next_root(root, parse_envelope(text));
            chain.push_back(text);
        } catch (const LauncherError &) {
            break; // a newer launcher has a newer built-in root, or the file is damaged
        }
    }
    for (std::size_t step = 0; step < max_root_steps; ++step) {
        const auto url = context.feed_url + "root/" + std::to_string(root.version + 1) + ".json";
        const auto text = fetch_optional(http, url, max_document, progress);
        if (!text)
            break;
        root = next_root(root, parse_envelope(*text));
        chain.push_back(*text);
    }
    const auto text = fetch_text(http, context.feed_url + std::string(name(channel)) + ".json",
                                 max_document, progress);
    auto checked = check_feed(parse_envelope(text), root, channel, state.mark(channel), now);
    const bool news = chain != state.roots || state.mark(channel).sha256 != checked.mark.sha256;
    state.roots = std::move(chain);
    state.mark(channel) = checked.mark;
    if (news)
        save_trust_state(directory, state);

    return {std::move(checked.feed), checked.expired, now};
}

bool apply_revocations(Record &record, const Feed &feed) {
    bool changed = false;
    for (const auto &release : feed.releases) {
        auto *installed = record.find(release.component, release.version);
        if (installed && installed->target == release.target &&
            installed->sha256 == release.sha256 && installed->revoked != release.revoked) {
            installed->revoked = release.revoked;
            changed = true;
        }
    }
    return changed;
}

std::vector<Release> releases_for(const Feed &feed, Component component, std::string_view target) {
    std::vector<Release> result;
    for (const auto &release : feed.releases)
        if (release.component == component && release.target == target)
            result.push_back(release);
    std::ranges::sort(
        result, [](const Release &a, const Release &b) { return older(b.version, a.version); });
    return result;
}

UpdatePlan plan_update(const Feed &feed, const Record &record, const UpdateContext &context) {
    UpdatePlan plan;
    plan.launcher = newest_launcher(feed, record, context);
    const auto manager = plan.launcher ? plan.launcher->version : context.launcher_version;
    for (const auto &release : releases_for(feed, Component::game, context.target)) {
        if (!older(record.game.active, release.version))
            break;
        if (!usable(release, context))
            continue;
        // A version that already failed here is not offered again.
        const auto *installed = record.find(Component::game, release.version);
        if (installed && installed->health == Health::failed)
            continue;
        if (auto problem = launcher_requirement(manager, release.version, release.min_launcher);
            !problem.empty()) {
            if (plan.blocked.empty())
                plan.blocked = problem + " You can keep playing or run a newer setup program.";
            continue;
        }
        plan.game = release;
        break;
    }
    return plan;
}

UpdatePlan plan_version(const Feed &feed, const Record &record, const UpdateContext &context,
                        const std::string &version) {
    UpdatePlan plan;
    for (const auto &release : releases_for(feed, Component::game, context.target))
        if (release.version == version && usable(release, context))
            plan.game = release;
    if (!plan.game)
        throw LauncherError(Kind::other, "That version is not available.", version);
    if (older(context.launcher_version, plan.game->min_launcher)) {
        plan.launcher = newest_launcher(feed, record, context);
        const auto manager = plan.launcher ? plan.launcher->version : context.launcher_version;
        if (auto problem = launcher_requirement(manager, version, plan.game->min_launcher);
            !problem.empty())
            throw LauncherError(Kind::other, problem);
    }
    return plan;
}

std::string notes_page(const UpdatePlan &plan) {
    for (const auto *release :
         {plan.game ? &*plan.game : nullptr, plan.launcher ? &*plan.launcher : nullptr})
        if (release && !release->notes_url.empty())
            return release->notes_url;
    for (const auto &package : plan.assets)
        if (!package.notes_url.empty())
            return package.notes_url;
    return {};
}

const Release *find_release(const Feed &feed, Component component, std::string_view version,
                            std::string_view target, std::string_view asset) {
    const bool assets = component == Component::assets;
    for (const auto &release : assets ? feed.assets : feed.releases)
        if (release.component == component && release.version == version &&
            release.asset.name == asset && (assets || release.target == target))
            return &release;
    return nullptr;
}

namespace {

// What takes the place of the installed version, if anything has to.
const Release *better_assets(const Feed &feed, const app::AssetNeed &need,
                             const std::vector<app::AssetPackage> &installed) {
    const Release *newest = nullptr;
    for (const auto &release : feed.assets)
        if (release.asset == need && release.revoked.empty() &&
            (!newest || older(newest->version, release.version)))
            newest = &release;
    if (!newest || installed.empty() || older(installed.front().version, newest->version))
        return newest;
    // A withdrawn package gives way to the newest good one, even an older.
    const bool withdrawn = std::ranges::any_of(feed.assets, [&](const Release &release) {
        return release.asset == need && release.version == installed.front().version &&
               !release.revoked.empty();
    });
    return withdrawn ? newest : nullptr;
}

} // namespace

std::vector<OptionalPackage> optional_packages(const Feed *feed,
                                               const Installation &installation) {
    std::vector<OptionalPackage> result;
    const auto &record = installation.record();
    const auto *active = record.find(Component::game, record.game.active);
    if (!active)
        return result;
    const auto folder = installation.paths().assets();
    const auto manifests = installation.assets();
    for (auto &need : app::optional_asset_needs(active->features)) {
        const auto installed = app::find_asset_packages(folder, need);
        OptionalPackage package{std::move(need), {}, 0, {}};
        if (!installed.empty()) {
            package.installed = installed.front().version;
            for (const auto &manifest : manifests)
                if (manifest.asset == package.need && manifest.version == package.installed)
                    package.installed_size = manifest.installed_size();
        }
        if (const auto *release = feed ? better_assets(*feed, package.need, installed) : nullptr)
            package.offer = *release;
        result.push_back(std::move(package));
    }
    return result;
}

void plan_assets(UpdatePlan &plan, const Feed &feed, const Record &record,
                 const fs::path &folder) {
    plan.assets.clear();
    const auto *active = record.find(Component::game, record.game.active);
    const auto features = plan.game ? plan.game->features
                          : active  ? active->features
                                    : std::vector<std::string>{};
    for (const auto &need : app::asset_needs(features))
        if (const auto *release =
                better_assets(feed, need, app::find_asset_packages(folder, need)))
            plan.assets.push_back(*release);
    for (const auto &need : app::optional_asset_needs(features))
        if (const auto installed = app::find_asset_packages(folder, need); !installed.empty())
            if (const auto *release = better_assets(feed, need, installed))
                plan.assets.push_back(*release);
}

void fetch_plan(Installation &installation, const UpdatePlan &plan, const UpdateContext &context,
                HttpClient &http, const Probe &probe, ProgressSink &progress) {
    std::vector<const Release *> wanted;
    std::uint64_t space = 64U << 20U;
    for (const auto *release :
         {plan.launcher ? &*plan.launcher : nullptr, plan.game ? &*plan.game : nullptr}) {
        if (!release)
            continue;
        const auto *installed = installation.record().find(release->component, release->version);
        if (installed && installed->sha256 == release->sha256)
            continue;
        wanted.push_back(release);
    }
    for (const auto &release : plan.assets)
        wanted.push_back(&release);
    for (const auto *release : wanted)
        space += 2 * release->size + release->installed_size;
    if (platform::free_space(installation.paths().root) < space)
        throw LauncherError(Kind::no_space, "There is not enough free space for this update.",
                            std::to_string(space));
    for (const auto *release : wanted) {
        const auto url = resolve_url(context.feed_url, release->url);
        if (!acceptable_url(url, context.loopback_http))
            throw LauncherError(Kind::untrusted, "The update information is not valid.", url);
        const auto label = release->component == Component::assets
                               ? release->title
                               : std::string(name(release->component));
        progress.phase("Downloading " + label + ' ' + release->version, release->size);
        download(http, {url, download_path(installation, *release), release->size, release->sha256},
                 progress);
    }
    for (const auto *release : wanted) {
        const auto path = download_path(installation, *release);
        // The signed release and the package must describe the same thing.
        const auto manifest = read_package({path});
        if (manifest.component != release->component || manifest.version != release->version ||
            manifest.target != release->target || manifest.asset != release->asset ||
            (manifest.component != Component::assets &&
             manifest.min_launcher != release->min_launcher) ||
            manifest.profile_schema != release->profile_schema) {
            std::error_code error;
            fs::remove(path, error);
            throw LauncherError(Kind::untrusted,
                                "The download does not match the signed release, so it was "
                                "discarded.",
                                release->version);
        }
        if (manifest.component == Component::assets) {
            installation.add_assets({path}, progress);
        } else {
            installation.add({path}, probe, progress);
            installation.save();
        }
        std::error_code error;
        fs::remove(path, error);
    }
}

NextStep activate_plan(Installation &installation, const UpdatePlan &plan, const fs::path &profile,
                       const fs::path &other_profile) {
    auto &record = installation.record();
    if (plan.launcher && record.launcher.active != plan.launcher->version) {
        // Remember the second half before the first takes effect.
        record.pending_game = plan.game ? plan.game->version : "";
        installation.activate(Component::launcher, plan.launcher->version);
        return NextStep::restart_launcher;
    }
    if (!plan.game)
        return NextStep::done;
    try {
        switch_game(installation, plan.game->version, profile, other_profile);
    } catch (const LauncherError &error) {
        if (error.kind != Kind::busy)
            throw;
        record.pending_game = plan.game->version;
        installation.save();
        return NextStep::wait_for_game;
    }
    return NextStep::done;
}

// By value: callers pass fields of the record that this function changes.
void switch_game(Installation &installation, std::string version, const fs::path &profile,
                 const fs::path &other_profile) {
    auto &record = installation.record();
    const auto *wanted = record.find(Component::game, version);
    if (!wanted)
        throw LauncherError(Kind::other, "That version is not installed.", version);
    if (auto problem = launcher_requirement(record.launcher.active, version, wanted->min_launcher);
        !problem.empty())
        throw LauncherError(Kind::other, problem);
    if (!profile_compatible(profile, wanted->profile_schema))
        throw LauncherError(Kind::profile,
                            "Your drivers and saves were written by a newer version, which "
                            "version " +
                                version +
                                " cannot open. Nothing was changed. You can restore an older "
                                "backup under Saves and try again.");
    if (installation.game_running())
        throw LauncherError(Kind::busy, "The game is running. The change waits until it ends.");
    back_up_profiles(profile, other_profile, record.game.active);
    // Cleared together with the selection, in the same record.
    record.pending_game.clear();
    if (record.game.active == version) {
        installation.save();
        return;
    }
    installation.activate(Component::game, version);
}

} // namespace mcr::launcher
