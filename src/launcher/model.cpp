#include "mcr/launcher/model.hpp"

#include "mcr/core/semver.hpp"
#include "mcr/platform/desktop.hpp"
#include "mcr/platform/files.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <fstream>
#include <set>
#include <utility>

namespace mcr::launcher {
namespace fs = std::filesystem;
using Kind = LauncherError::Kind;

namespace {
constexpr const char *menu_key = "mini-car-racing-launcher";
constexpr const char *menu_name = "Mini Car Racing";

bool same_file(const fs::path &a, const fs::path &b) {
    std::error_code error;
    return a == b || (fs::equivalent(a, b, error) && !error);
}
fs::path menu_icon(const Installation &installation) {
    return installation.directory(Component::launcher, installation.record().launcher.active) /
           "mini-car-racing.png";
}
} // namespace

struct Model::Look {
    Choice choice;
    Setup setup;
    std::atomic<bool> done{};
    std::jthread thread;
};

struct Model::Job {
    ProgressSink sink;
    std::atomic<bool> done{};
    std::exception_ptr error;
    std::function<void()> finish;
    std::jthread thread; // last: joins before the rest goes away
};

Model::Model(Environment environment) : env_(std::move(environment)) {
    settings = load_settings(env_.user_dir);
    const auto enhancement_file = app::load_enhancements(env_.user_dir);
    enhancements = enhancement_file.settings;
    persisted_enhancements_ = enhancements;
    enhancements_read_only_ = enhancement_file.read_only;
    if (enhancement_file.save_choice_unknown)
        save_choice_problem_ = enhancement_file.problem;
    const auto file = app::read_display_file(app::display_file(env_.user_dir));
    display = file.settings;
    if (file.problem)
        display_problem =
            "Your picture settings were damaged and have been reset. " + *file.problem;
    if (env_.updates && env_.http)
        update_ = UpdateState::unknown;
    setup_.needed = env_.rules.size();
    if (setup_mode()) {
        try {
            std::vector<Manifest> manifests;
            std::uint64_t bytes = 0;
            for (const auto &package : env_.bundle) {
                manifests.push_back(read_package(package));
                bytes += package.size;
            }
            setup_.needed = needed_space(env_.rules, manifests, bytes);
        } catch (...) {
            fail(std::current_exception());
        }
    }
    find_installation();
    if (!enhancement_file.problem.empty()) {
        log(enhancement_file.problem);
        if (!notice_)
            tell(Notice::Kind::warning, enhancement_file.problem);
    }
}

Model::~Model() {
    for (auto *job : {job_.get(), check_.get()})
        if (job)
            job->sink.cancel();
}

// ---- finding out where things stand

void Model::find_installation() {
    missing_.clear();
    if (!env_.root.empty()) {
        open_root(env_.root);
        return;
    }
    for (const auto &entry : settings.installations) {
        const auto root = platform::from_utf8(entry);
        if (Installation::present(root)) {
            if (setup_mode()) {
                // The setup program updates or repairs what is there.
                start_ = StartState::no_installation;
                choose_destination(root);
            } else {
                open_root(root);
            }
            return;
        }
        if (missing_.empty())
            missing_ = root;
    }
    start_ = missing_.empty() || setup_mode() ? StartState::no_installation
                                              : StartState::missing_location;
    if (setup_mode())
        choose_destination(default_destination());
}

void Model::open_root(const fs::path &root) {
    root_ = root;
    installation_.reset();
    menu_.reset();
    try {
        installation_ = Installation::open(root);
    } catch (const LauncherError &error) {
        log(error.detail);
        start_ = StartState::damaged;
        return;
    } catch (const std::exception &error) {
        log(error.what());
        start_ = StartState::damaged;
        return;
    }
    // Power may have failed while a new version was being tried.
    try {
        if (!installation_->game_running())
            if (const auto rejected = recover_game(*installation_, false))
                tell(Notice::Kind::warning,
                     "Version " + *rejected + " did not start properly. You are back on version " +
                         installation_->record().game.active + ".");
    } catch (const std::exception &error) {
        log(error.what());
    }
    assess();
}

// The released 0.3.0 launcher (MCRE-01 follow-up) installs a newer game
// from the signed feed by re-serializing its manifest with a formatter that
// predates the feature list, and records the version without it. Its
// retained package, whose digest the record holds, still declares the
// capabilities. Restore the unpacked manifest and the record from that
// package once, under the installation lock; never infer them otherwise.
bool Model::restore_capabilities() {
    const auto &record = installation_->record();
    const auto *active = record.find(Component::game, record.game.active);
    if (!active || active->features_declared)
        return false;
    const auto version = active->version, sha256 = active->sha256;
    const auto key = version + '@' + sha256;
    if (capabilities_checked_.contains(key))
        return false;
    try {
        const auto archive = installation_->package_file(*active);
        std::error_code missing;
        if (!fs::is_regular_file(archive, missing))
            return false; // Repair downloads it again
        // Cheap checks first: a Classic-only game has nothing to restore.
        if (!read_package({archive}).features_declared) {
            capabilities_checked_.insert(key);
            return false;
        }
        const auto directory = installation_->directory(Component::game, version);
        const auto installed = parse_manifest(
            platform::read_text(directory / "manifest.json", 4U << 20U).value_or(""));
        capabilities_checked_.insert(key);
        if (installed.features_declared || platform::hash_file(archive) != sha256)
            return false;
        const auto packaged = read_package({archive});
        auto expected = packaged;
        expected.features.clear();
        expected.features_declared = false;
        // Only the feature list may differ: anything else is damage for Repair.
        if (packaged.component != Component::game || packaged.version != version ||
            format_manifest(installed) != format_manifest(expected))
            return false;
        // Another window changing the installation or a read-only folder:
        // try again at the next start rather than interrupt anything.
        const auto lock = platform::FileLock::try_lock(installation_->paths().install_lock(),
                                                       platform::FileLock::Mode::exclusive);
        if (!lock) {
            capabilities_checked_.erase(key);
            return false;
        }
        installation_->reload();
        auto *entry = installation_->record().find(Component::game, version);
        if (!entry || entry->sha256 != sha256 || entry->features_declared)
            return false;
        platform::write_durable(directory / "manifest.json", format_manifest(packaged));
        entry->features_declared = true;
        entry->features = packaged.features;
        installation_->save();
        log("restored the feature list of game " + version + " from its package");
        return true;
    } catch (const std::exception &error) {
        log(std::string("feature list not restored: ") + error.what());
        return false;
    }
}

void Model::assess() {
    (void)restore_capabilities();
    const auto &record = installation_->record();
    supported_features_ = {};
    supports_enhanced_ = false;
    supports_shared_progress_ = false;
    launcher_problem_.clear();
    capability_problem_.clear();
    missing_assets_.clear();
    bool intact = false;
    if (const auto *active = record.find(Component::game, record.game.active)) {
        try {
            const auto directory = installation_->directory(Component::game, active->version);
            const auto manifest = parse_manifest(
                platform::read_text(directory / "manifest.json", 4U << 20U).value_or(""));
            if (manifest.component != Component::game || manifest.version != active->version)
                throw std::runtime_error("installed game manifest identifies another version");
            // A pre-Enhanced launcher can rewrite the record without the feature list.
            // Settle disagreements against the retained package, checked at install
            // against this executable's --build-info. Never infer support from a version.
            if (active->min_launcher != manifest.min_launcher ||
                active->features_declared != manifest.features_declared ||
                active->features != manifest.features) {
                const auto archive = installation_->package_file(*active);
                if (platform::hash_file(archive) != active->sha256 ||
                    format_manifest(read_package({archive})) != format_manifest(manifest))
                    throw std::runtime_error("installed capabilities differ from the package");
            }
            ProgressSink ignored;
            intact = damaged_files(manifest, directory, ignored).empty();
            if (intact)
                launcher_problem_ = launcher_requirement(env_.launcher_version, active->version,
                                                         manifest.min_launcher);
            if (intact && launcher_problem_.empty()) {
                supports_enhanced_ = manifest.features_declared;
                for (const auto &need : app::asset_needs(manifest.features))
                    if (app::find_asset_packages(installation_->paths().assets(), need).empty())
                        missing_assets_.push_back(need.name);
                for (const auto &id : manifest.features) {
                    if (const auto feature = app::find_feature(id))
                        supported_features_[*feature] = true;
                    if (id == app::classic_progress_capability)
                        supports_shared_progress_ = manifest.features_declared;
                }
            }
        } catch (const std::exception &error) {
            log(error.what());
            capability_problem_ =
                "Enhanced support could not be verified. Repair the game installation.";
        }
    }
    if (!record.complete)
        start_ = StartState::partial;
    else if (!intact)
        start_ = StartState::damaged;
    else if (!quick_check(env_.rules, installation_->paths()).good())
        start_ = StartState::damaged_data;
    else
        start_ = StartState::ready;
    list_optional();
    log("state " + std::to_string(static_cast<int>(start_)) + ", game " + record.game.active);
}

void Model::presented() {
    if (!installation_ || env_.root.empty())
        return;
    (void)change([&](Installation &installation) {
        if (installation.record().launcher.active == env_.launcher_version) {
            installation.confirm(Component::launcher);
            if (!refresh_entry_point(installation))
                log("entry point is in use");
        }
        installation.prune(1);
    });
    refresh_menu_icon();
    apply_pending();
    if (settings.check_on_start)
        check_updates();
    const auto text = platform::utf8(root_);
    if (settings.installations.empty() || settings.installations.front() != text) {
        remember_installation(settings, root_);
        save_settings();
    }
}

// ---- the applications menu

const Model::MenuState &Model::menu_state() {
    if (menu_)
        return *menu_;
    menu_.emplace();
    const auto entry = platform::read_menu_entry(env_.menu, menu_key, menu_name);
    if (!entry)
        return *menu_;
    menu_->ours = !root_.empty() && same_file(entry->program, entry_point(root_));
    // One that opens nothing any more belongs to nobody. A program that is not
    // a full path was written by somebody else, so leave it to them.
    std::error_code error;
    const bool known = entry->program.is_absolute();
    menu_->other = !menu_->ours && (!known || fs::exists(entry->program, error));
    if (menu_->other && known)
        menu_->other_root = entry->program.parent_path();
    return *menu_;
}

void Model::show_in_menu(bool wanted) {
    menu_.reset();
    try {
        if (wanted)
            add_to_menu();
        else if (menu_state().ours)
            platform::remove_menu_entry(env_.menu, menu_key, menu_name);
    } catch (const std::exception &error) {
        log(error.what());
    }
    menu_.reset();
}

void Model::add_to_menu() {
    if (!installation_)
        return;
    if (env_.menu.empty())
        throw std::runtime_error("the applications menu is not known");
    platform::add_menu_entry(env_.menu, {menu_key, menu_name,
                                         "Toy-car racing with your own Asphalt Duell disc",
                                         entry_point(root_), menu_icon(*installation_)});
}

// The icon is in the folder of one launcher version, which later updates
// remove. An icon from elsewhere is the player's own choice.
void Model::refresh_menu_icon() {
    if (!installation_ || !menu_state().ours)
        return;
    try {
        const auto entry = platform::read_menu_entry(env_.menu, menu_key, menu_name);
        const auto current = menu_icon(*installation_);
        if (!entry || entry->icon.empty() || same_file(entry->icon, current) ||
            !same_file(entry->icon.parent_path().parent_path(),
                       current.parent_path().parent_path()))
            return;
        add_to_menu();
        log("renewed the icon of the applications menu entry");
    } catch (const std::exception &error) {
        log(error.what());
    }
}

void Model::apply_pending() {
    // A launcher from another version's folder must leave the second half
    // of a combined update for the selected launcher.
    if (!installation_ || installation_->record().pending_game.empty() || playing() ||
        installation_->record().launcher.active != env_.launcher_version ||
        installation_->record().launcher.trial)
        return;
    const auto version = installation_->record().pending_game;
    const auto *entry = installation_->record().find(Component::game, version);
    if (!entry || installation_->game_running())
        return;
    const auto selected_profile = profile();
    const auto other = other_profile();
    if (change([&](Installation &installation) {
            switch_game(installation, version, selected_profile, other);
        }))
        tell(Notice::Kind::success, "Version " + version + " is ready to play.");
    else if (installation_)
        (void)change([&](Installation &installation) {
            installation.record().pending_game.clear(); // ask again instead of failing every start
            installation.save();
        });
    if (installation_)
        assess();
}

fs::path Model::other_profile() const {
    return app::unused_profile(env_.user_dir, enhancements.experience, enhancements.progress);
}

template <typename F> bool Model::change(F action) {
    if (!installation_)
        return false;
    artwork_.hold(true); // until the next update()
    try {
        const auto lock = installation_->lock_for_changes();
        installation_->reload();
        action(*installation_);
        return true;
    } catch (...) {
        fail(std::current_exception());
        return false;
    }
}

// ---- workers

void Model::begin(Work work, std::function<void(ProgressSink &)> run,
                  std::function<void()> finish) {
    if (work_ != Work::none || playing())
        return;
    notice_.reset();
    artwork_.hold(true);
    work_ = work;
    job_ = std::make_unique<Job>();
    job_->finish = std::move(finish);
    auto &job = *job_;
    job.thread = std::jthread([&job, run = std::move(run)] {
        try {
            run(job.sink);
        } catch (...) {
            job.error = std::current_exception();
        }
        job.done = true;
    });
}

ProgressSink::Snapshot Model::progress() const {
    return job_ ? job_->sink.snapshot() : ProgressSink::Snapshot{};
}

bool Model::cancelling() const { return job_ && job_->sink.cancelling(); }

void Model::update() {
    if (job_ && job_->done)
        finish_job();
    if (check_ && check_->done)
        finish_check();
    if (look_ && look_->done)
        finish_look();
    if (session_)
        finish_session();
    follow_artwork();
}

void Model::follow_artwork() {
    const bool able = installation_ && start_ == StartState::ready &&
                      supported_features_[app::Feature::enhanced_textures];
    // The program runs under the lock of a running game, so making artwork
    // makes way for everything that changes or starts one.
    artwork_.hold(work_ != Work::none || playing());
    artwork_.use(able ? installation_->program(Component::game) : fs::path{},
                 env_.user_dir / "logs", enhancements.texture_scale);
    artwork_.update();
}

void Model::finish_job() {
    const auto job = std::move(job_);
    job->thread.join();
    work_ = Work::none;
    if (!job->error) {
        job->finish();
        return;
    }
    // The worker may have completed some steps; show what is really there.
    if (!root_.empty() && Installation::present(root_))
        open_root(root_);
    fail(job->error);
}

void Model::cancel() {
    if (job_)
        job_->sink.cancel();
    if (session_ && installation_ && session_->state() == GameState::starting) {
        session_->cancel(*installation_);
        session_.reset();
        tell(Notice::Kind::info, "The start was cancelled.");
    }
}

void Model::retry() {
    if (auto again = std::exchange(retry_, nullptr)) {
        notice_.reset();
        again();
    }
}

void Model::tell(Notice::Kind kind, std::string text, Notice::Action action) {
    log(text);
    notice_ = {kind, std::move(text), action};
}

void Model::fail(const std::exception_ptr &error) {
    using Action = Notice::Action;
    const auto again = retry_ ? Action::retry : Action::none;
    try {
        std::rethrow_exception(error);
    } catch (const Cancelled &) {
        tell(Notice::Kind::info, "Cancelled. Everything is as it was before.", again);
    } catch (const LauncherError &failure) {
        if (!failure.detail.empty())
            log(failure.detail);
        auto action = again;
        switch (failure.kind) {
        case Kind::missing_source:
            setup_.has_copy = false; // it looked complete but is not
            [[fallthrough]];
        case Kind::unsupported_data:
            action = Action::locate_source;
            break;
        case Kind::destination:
            action = Action::choose_folder;
            break;
        case Kind::damaged:
            action = Action::repair;
            break;
        case Kind::profile:
            action = Action::restore_backup;
            break;
        default:
            break;
        }
        tell(Notice::Kind::error, failure.what(), action);
    } catch (const platform::FileError &failure) {
        log(failure.what());
        tell(Notice::Kind::error,
             failure.no_space() ? "The disk is full. Free some space, then try again."
             : failure.denied()
                 ? "A file could not be opened or changed because access was denied. Another "
                   "program may be using it."
                 : "A file could not be read or written. Check the disk, then try again.",
             again);
    } catch (const std::exception &failure) {
        log(failure.what());
        tell(Notice::Kind::error, "Something unexpected went wrong. Details are in the log.",
             again);
    }
}

// ---- first installation

std::vector<fs::path> Model::suggestions() const { return suggest_sources(env_.rules); }

namespace {

void look_at_destination(const DataRules &rules, Model::Setup &setup, const fs::path &path) {
    setup.destination.reset();
    setup.destination_problem.clear();
    setup.has_copy = false;
    try {
        // Originals that are already there need no second space.
        const auto programs = setup.needed - std::min(setup.needed, rules.size());
        auto destination = plan_destination(path, setup.source, programs);
        setup.has_copy = quick_check(rules, app::InstallationPaths{destination.root}).good();
        if (!setup.has_copy)
            destination = plan_destination(path, setup.source, setup.needed);
        setup.destination = std::move(destination);
    } catch (const std::exception &error) {
        setup.destination_problem = error.what();
    }
}

void look_at_source(const DataRules &rules, Model::Setup &setup, const fs::path &path) {
    setup.source = path;
    setup.originals.reset();
    setup.source_problem.clear();
    try {
        setup.originals = find_originals(rules, path);
        setup.source = setup.originals->source;
    } catch (const std::exception &error) {
        setup.source_problem = error.what();
    }
}

} // namespace

void Model::choose_source(fs::path path) {
    if (Choice choice{path, {}}; looked_.source != choice.source || !setup_.originals)
        look_at(std::move(choice));
}

void Model::choose_destination(fs::path path) {
    if (Choice choice{{}, path}; looked_.destination != choice.destination || !setup_.destination)
        look_at(std::move(choice));
}

void Model::look_at(Choice choice) {
    const auto &last = !choices_.empty() ? choices_.back() : look_ ? look_->choice : Choice{};
    if (last != choice)
        choices_.push_back(std::move(choice));
    next_look();
}

void Model::next_look() {
    if (look_ || choices_.empty())
        return;
    look_ = std::make_unique<Look>();
    look_->choice = std::move(choices_.front());
    choices_.erase(choices_.begin());
    look_->setup = setup_;
    // No old answer stands beside the new question.
    if (look_->choice.source) {
        setup_.originals.reset();
        setup_.source_problem.clear();
    }
    if (look_->choice.destination) {
        setup_.destination.reset();
        setup_.destination_problem.clear();
    }
    look_->thread = std::jthread([&look = *look_, rules = env_.rules] {
        auto &setup = look.setup;
        if (look.choice.source) {
            look_at_source(rules, setup, *look.choice.source);
            // The destination depends on it: one may not lie in the other.
            if (!look.choice.destination && setup.originals && setup.destination)
                look_at_destination(rules, setup, fs::path(setup.destination->root));
        }
        if (look.choice.destination)
            look_at_destination(rules, setup, *look.choice.destination);
        look.done = true;
    });
}

void Model::finish_look() {
    const auto look = std::move(look_);
    look->thread.join();
    setup_ = std::move(look->setup);
    if (look->choice.source)
        looked_.source = look->choice.source;
    if (look->choice.destination)
        looked_.destination = look->choice.destination;
    next_look();
    if (!look_ && std::exchange(install_wanted_, false))
        start_install();
}

void Model::install() {
    if (!setup_.ready() && !look_)
        return;
    install_wanted_ = true;
    // The drive or the free space may have changed since it was chosen.
    if (!look_)
        look_at({setup_.originals ? std::optional(setup_.source) : std::nullopt,
                 setup_.destination->root});
}

void Model::start_install() {
    if (!setup_.ready())
        return;
    retry_ = [this] { install(); };
    const auto result = std::make_shared<std::optional<Installation>>();
    const SetupRequest request{*setup_.destination, setup_.originals, env_.bundle, env_.user_dir};
    root_ = request.destination.root;
    begin(
        Work::installing,
        [this, result, request](ProgressSink &sink) {
            *result = launcher::install(env_.rules, request, env_.probe, sink);
        },
        [this, result] {
            retry_ = nullptr;
            installation_ = std::move(*result);
            setup_.finished = true;
            remember_installation(settings, root_);
            save_settings();
            assess();
        });
}

void Model::locate(fs::path root) {
    notice_.reset();
    for (const auto &candidate : {root, root / "Mini Car Racing"})
        if (Installation::present(candidate)) {
            open_root(candidate);
            remember_installation(settings, candidate);
            save_settings();
            return;
        }
    tell(Notice::Kind::error, "Mini Car Racing is not installed in that folder.",
         Notice::Action::choose_folder);
}

void Model::retry_location() { find_installation(); }

void Model::start_over() {
    start_ = StartState::no_installation;
    installation_.reset();
    notice_.reset();
}

// ---- playing

fs::path Model::good_display_file() const { return env_.user_dir / "display-last-good.cfg"; }

void Model::save_display() {
    try {
        fs::create_directories(env_.user_dir);
        platform::write_durable(app::display_file(env_.user_dir),
                                std::string_view(app::format_display_file(display)));
        display_problem.clear();
    } catch (...) {
        fail(std::current_exception());
    }
}

void Model::reset_display() {
    // The last choice that showed a picture, or else the safe defaults.
    const auto good = app::read_display_file(good_display_file());
    display = good.settings == display ? app::DisplaySettings{} : good.settings;
    save_display();
    tell(Notice::Kind::success, "Picture settings were reset.");
}

bool Model::playing() const noexcept {
    return session_ &&
           (session_->state() == GameState::starting || session_->state() == GameState::ready);
}

bool Model::can_play() const noexcept {
    if (start_ != StartState::ready || work_ != Work::none || playing() ||
        !launcher_problem_.empty())
        return false;
    const auto *active =
        installation_
            ? installation_->record().find(Component::game, installation_->record().game.active)
            : nullptr;
    if (enhancements.experience == app::Experience::enhanced && (!supports_enhanced_ || !active))
        return false;
    if (!save_choice_problem_.empty() || (shares_classic_progress() && !supports_shared_progress_))
        return false;
    return true;
}

void Model::play() {
    if (!installation_ || work_ != Work::none || playing())
        return;
    assess(); // refresh the active version and its manifest before gating Play
    if (start_ != StartState::ready)
        return;
    if (!launcher_problem_.empty()) {
        tell(Notice::Kind::warning, launcher_problem_);
        return;
    }
    if (enhancements.experience == app::Experience::enhanced && !supports_enhanced_) {
        tell(Notice::Kind::warning, capability_problem());
        return;
    }
    if (!save_choice_problem_.empty()) {
        tell(Notice::Kind::warning, save_choice_problem_ +
                                        " Choose Classic or Enhanced, and which save Enhanced "
                                        "uses, under Experience.");
        return;
    }
    if (shares_classic_progress() && !supports_shared_progress_) {
        tell(Notice::Kind::warning, shared_progress_problem());
        return;
    }
    const auto *active =
        installation_->record().find(Component::game, installation_->record().game.active);
    if (enhancements.experience == app::Experience::enhanced && !shares_classic_progress() &&
        !app::independent_profiles(profile(), other_profile())) {
        tell(Notice::Kind::warning, "Classic and Enhanced need separate save folders. "
                                    "Check the enhanced folder before playing.");
        return;
    }
    if (active && !profile_compatible(profile(), active->profile_schema)) {
        tell(Notice::Kind::warning,
             "This save was written by a newer game version. Select that version or restore "
             "a compatible backup before playing.");
        return;
    }
    if (!can_play())
        return;
    notice_.reset();
    retry_ = [this] { play(); };
    artwork_.hold(true);
    try {
        session_ =
            GameSession::start(*installation_, display, env_.user_dir, enhancements.experience,
                               enhancements.progress);
        log("started game " + session_->version());
    } catch (...) {
        fail(std::current_exception());
    }
}

void Model::finish_session() {
    const auto before = session_->state();
    const auto state = session_->poll(*installation_);
    if (state == GameState::ready && before != state) {
        log("ready: " + session_->placement());
        try {
            platform::write_durable(good_display_file(),
                                    std::string_view(app::format_display_file(display)));
        } catch (const platform::FileError &error) {
            log(error.what());
        }
        if (!settings.keep_open)
            exit_ = true;
    }
    if (state == GameState::starting || state == GameState::ready)
        return;
    const auto session = *std::exchange(session_, std::nullopt);
    retry_ = [this] { play(); };
    if (state == GameState::failed) {
        log("game failed: " + session.problem() + " code " +
            std::to_string(session.exit_code().value_or(-1)));
        std::optional<std::string> rejected;
        try {
            rejected = recover_game(*installation_, true);
        } catch (const std::exception &error) {
            log(error.what());
        }
        if (rejected)
            tell(Notice::Kind::warning,
                 "Version " + *rejected +
                     " does not work on this computer. You are back on "
                     "version " +
                     installation_->record().game.active + ".",
                 Notice::Action::retry);
        else
            tell(Notice::Kind::error, session.problem(),
                 session.placement().empty() && display != app::DisplaySettings{}
                     ? Notice::Action::reset_display
                     : Notice::Action::retry);
    }
    // Another launcher or a direct start may have changed things meanwhile.
    if (Installation::present(root_)) {
        const auto notice = std::move(notice_);
        open_root(root_);
        if (notice)
            notice_ = notice;
    } else {
        missing_ = root_;
        start_ = StartState::missing_location;
        return;
    }
    apply_pending();
}

// ---- keeping it healthy

void Model::verify() {
    if (!installation_) {
        repair();
        return;
    }
    retry_ = [this] { verify(); };
    const auto result = std::make_shared<CheckReport>();
    begin(
        Work::verifying,
        [this, result, installation = *installation_](ProgressSink &sink) {
            *result = launcher::verify(env_.rules, installation, sink);
        },
        [this, result] {
            report_ = std::move(*result);
            assess();
            if (report_->good()) {
                tell(Notice::Kind::success, "Everything is in order.");
                return;
            }
            std::string text;
            for (const auto &version : report_->versions)
                text += version.label() + " has " +
                        std::to_string(std::max<std::size_t>(version.files.size(), 1)) +
                        " damaged file(s). ";
            if (!report_->entry_point)
                text += "The start program is damaged. ";
            if (!report_->originals.good())
                text += "The copy of your Asphalt Duell files is damaged; repair will ask for "
                        "the disc.";
            tell(Notice::Kind::warning, text, Notice::Action::repair);
        });
}

void Model::repair(const std::optional<fs::path> &source) {
    std::optional<Originals> originals;
    if (source) {
        try {
            originals = find_originals(env_.rules, *source);
        } catch (...) {
            fail(std::current_exception());
            return;
        }
    }
    retry_ = [this, source] { repair(source); };
    struct Outcome {
        std::optional<Installation> installation;
        RepairResult repair;
    };
    const auto outcome = std::make_shared<Outcome>();
    begin(
        Work::repairing,
        [this, outcome, originals, root = root_, channel = settings.channel](ProgressSink &sink) {
            auto installation = [&] {
                try {
                    return Installation::open(root);
                } catch (const LauncherError &) {
                    return Installation::rebuild(root);
                }
            }();
            const auto lock = installation.lock_for_changes();
            const auto report = launcher::verify(env_.rules, installation, sink);
            auto result =
                launcher::repair(env_.rules, installation, report, originals, env_.probe, sink);
            // Versions whose own package is gone: the same signed package
            // can be downloaded again.
            if (!result.unrepaired.empty() && env_.updates && env_.http) {
                try {
                    const auto http = env_.http();
                    const auto check =
                        check_for_updates(root, *http, *env_.updates, channel, env_.now(), sink);
                    for (const auto &damaged : report.versions) {
                        if (damaged.package_good)
                            continue;
                        const auto label = damaged.label();
                        const bool assets = damaged.component == Component::assets;
                        for (const auto &release :
                             assets ? check.feed.assets
                                    : releases_for(check.feed, damaged.component,
                                                   env_.updates->target)) {
                            if (release.version != damaged.version || check.expired ||
                                release.asset.name != damaged.asset)
                                continue;
                            const auto url = resolve_url(env_.updates->feed_url, release.url);
                            const auto path =
                                installation.paths().downloads() / (release.sha256 + ".zip");
                            sink.phase("Downloading " + label, release.size);
                            download(*http, {url, path, release.size, release.sha256}, sink);
                            if (assets)
                                installation.add_assets({path}, sink);
                            else
                                installation.add({path}, env_.probe, sink);
                            std::error_code error;
                            fs::remove(path, error);
                            std::erase(result.unrepaired, label);
                        }
                    }
                    // The active launcher may carry a missing entry point.
                    (void)refresh_entry_point(installation);
                } catch (const LauncherError &error) {
                    log(std::string(error.what()) + ' ' + error.detail);
                }
            }
            installation.save();
            outcome->repair = std::move(result);
            outcome->installation = std::move(installation);
        },
        [this, outcome] {
            installation_ = std::move(outcome->installation);
            report_.reset();
            assess();
            if (outcome->repair.needs_originals) {
                tell(Notice::Kind::warning,
                     "Your Asphalt Duell files are needed once more. Insert the disc, or choose "
                     "its ISO image or the folder that holds them.",
                     Notice::Action::locate_source);
            } else if (!outcome->repair.unrepaired.empty()) {
                tell(Notice::Kind::error,
                     "Could not repair " + outcome->repair.unrepaired.front() +
                         " from this computer. Connect to the internet and try again, or run the "
                         "setup program and choose this folder.",
                     Notice::Action::retry);
            } else {
                tell(Notice::Kind::success,
                     "Repair finished. Your drivers and saves are untouched.");
            }
        });
}

std::vector<ProfileBackup> Model::backups() const {
    if (enhancements.experience == app::Experience::enhanced &&
        !app::independent_profiles(profile(), other_profile()))
        return {};
    return list_backups(profile());
}

void Model::restore(const ProfileBackup &backup) {
    if (!installation_ || playing() || work_ != Work::none)
        return;
    (void)change([&](Installation &installation) {
        if (installation.game_running())
            throw LauncherError(Kind::busy, "Close the game before restoring a backup.");
        if (!app::independent_profiles(profile(), other_profile()))
            throw LauncherError(Kind::profile, "Classic and Enhanced need separate save folders.");
        restore_backup(profile(), backup, installation.record().game.active);
        tell(Notice::Kind::success, "The backup from " + backup.taken.substr(0, 10) +
                                        " is back. The saves it replaced were backed up first.");
    });
}

void Model::clear_caches() {
    // Only the folder this project creates for rebuilt files.
    std::error_code error;
    const auto cache = env_.user_dir / "cache";
    if (fs::is_directory(fs::symlink_status(cache, error)))
        fs::remove_all(cache, error);
    if (installation_ && work_ == Work::none) {
        const auto downloads = installation_->paths().downloads();
        if (fs::is_directory(fs::symlink_status(downloads, error)))
            for (const auto &entry : fs::directory_iterator(downloads, error)) {
                const auto file = entry.path().filename().string();
                if (file.ends_with(".zip") || file.ends_with(".part") ||
                    file.ends_with(".part.json"))
                    fs::remove(entry.path(), error);
            }
    }
    tell(Notice::Kind::success, "Temporary files were removed. The game rebuilds what it needs.");
}

// ---- versions

void Model::check_updates() {
    if (!env_.updates || !env_.http || !installation_ || check_)
        return;
    update_ = UpdateState::checking;
    const auto result = std::make_shared<std::optional<UpdateCheck>>();
    check_ = std::make_unique<Job>();
    auto &job = *check_;
    job.finish = [this, result] {
        feed_ = std::move(*result);
        if (installation_ && work_ == Work::none) {
            (void)change([&](Installation &installation) {
                if (apply_revocations(installation.record(), feed_->feed))
                    installation.save();
            });
            const auto &record = installation_->record();
            const auto *active = record.find(Component::game, record.game.active);
            if (active && !active->revoked.empty())
                tell(Notice::Kind::warning, "Version " + active->version +
                                                " was withdrawn: " + active->revoked +
                                                " Choose another version when you can.");
        }
        replan();
    };
    job.thread = std::jthread([&job, this, result, root = root_, channel = settings.channel] {
        try {
            const auto http = env_.http();
            *result = check_for_updates(root, *http, *env_.updates, channel, env_.now(), job.sink);
        } catch (...) {
            job.error = std::current_exception();
        }
        job.done = true;
    });
}

void Model::finish_check() {
    const auto job = std::move(check_);
    job->thread.join();
    if (!job->error) {
        job->finish();
        return;
    }
    update_ = UpdateState::failed;
    update_detail_.clear();
    try {
        std::rethrow_exception(job->error);
    } catch (const LauncherError &error) {
        update_detail_ = error.what();
        log(update_detail_ + ' ' + error.detail);
    } catch (const std::exception &error) {
        update_detail_ = "The check for updates did not finish.";
        log(error.what());
    } catch (const Cancelled &) {
        update_ = UpdateState::unknown;
    }
}

void Model::list_optional() {
    optional_.clear();
    if (installation_)
        optional_ = launcher::optional_packages(feed_ && !feed_->expired ? &feed_->feed : nullptr,
                                                *installation_);
}

const OptionalPackage *Model::optional_package(std::string_view name) const noexcept {
    const auto found = std::ranges::find(optional_, name,
                                         [](const auto &package) { return package.need.name; });
    return found == optional_.end() ? nullptr : &*found;
}

void Model::get_packages(std::vector<std::string> names) {
    if (!installation_ || !env_.updates || playing() || work_ != Work::none)
        return;
    UpdatePlan plan;
    for (const auto &name : names)
        if (const auto *package = optional_package(name); package && package->offer)
            plan.assets.push_back(*package->offer);
    if (plan.empty())
        return;
    retry_ = [this, names] { get_packages(names); };
    install_plan(plan);
}

void Model::remove_package(std::string name) {
    const auto *package = optional_package(name);
    if (!package || package->installed.empty() || playing() || work_ != Work::none)
        return;
    notice_.reset();
    if (change([&, need = package->need](Installation &installation) {
            installation.remove_assets(need);
        }))
        tell(Notice::Kind::success, "The files were removed. You can download them again.");
    replan();
}

void Model::replan() {
    plan_ = {};
    list_optional();
    if (!feed_ || !installation_)
        return;
    update_detail_.clear();
    if (feed_->expired) {
        update_ = UpdateState::stale;
        update_detail_ = "The update information is out of date. Nothing new can be installed "
                         "until it is renewed.";
        return;
    }
    plan_ = plan_update(feed_->feed, installation_->record(), *env_.updates);
    plan_assets(plan_, feed_->feed, installation_->record(), installation_->paths().assets());
    update_detail_ = plan_.blocked;
    update_ = !plan_.empty()           ? UpdateState::available
              : !plan_.blocked.empty() ? UpdateState::blocked
                                       : UpdateState::current;
}

void Model::install_plan(const UpdatePlan &plan) {
    struct Outcome {
        std::optional<Installation> installation;
        NextStep next{};
    };
    const auto outcome = std::make_shared<Outcome>();
    const auto selected_profile = profile();
    const auto other = other_profile();
    begin(
        Work::updating,
        [this, outcome, plan, root = root_, selected_profile, other](ProgressSink &sink) {
            auto installation = Installation::open(root);
            const auto lock = installation.lock_for_changes();
            installation.reload();
            const auto http = env_.http();
            fetch_plan(installation, plan, *env_.updates, *http, env_.probe, sink);
            sink.phase("Switching versions", 0, false);
            outcome->next = activate_plan(installation, plan, selected_profile, other);
            outcome->installation = std::move(installation);
        },
        [this, outcome, plan] {
            installation_ = std::move(outcome->installation);
            assess();
            replan();
            switch (outcome->next) {
            case NextStep::done:
                if (!plan.game && !plan.assets.empty()) {
                    std::string titles;
                    for (const auto &package : plan.assets)
                        titles += (titles.empty() ? "" : " and ") + package.title;
                    tell(Notice::Kind::success,
                         titles + (plan.assets.size() > 1 ? " are ready." : " is ready."));
                    break;
                }
                tell(Notice::Kind::success, "Version " + installation_->record().game.active +
                                                " is ready. The previous version stays available.");
                break;
            case NextStep::restart_launcher:
                exit_ = relaunch_ = true;
                break;
            case NextStep::wait_for_game:
                tell(Notice::Kind::info, "Version " + plan.game->version +
                                             " is installed and takes over when the running game "
                                             "ends.");
                break;
            }
        });
}

void Model::update_now() {
    if (plan_.empty())
        return;
    retry_ = [this] { update_now(); };
    install_plan(plan_);
}

void Model::use_version(std::string version) {
    if (!installation_ || playing() || work_ != Work::none)
        return;
    notice_.reset();
    if (const auto *game = installation_->record().find(Component::game, version)) {
        if (auto problem = launcher_requirement(env_.launcher_version, version, game->min_launcher);
            !problem.empty()) {
            tell(Notice::Kind::warning, problem);
            return;
        }
        const auto selected_profile = profile();
        const auto other = other_profile();
        if (change([&](Installation &installation) {
                switch_game(installation, version, selected_profile, other);
            }))
            tell(Notice::Kind::success, "Version " + version + " is selected.");
        assess();
        replan();
        return;
    }
    if (!feed_ || feed_->expired || !env_.updates)
        return;
    retry_ = [this, version] { use_version(version); };
    try {
        auto plan = plan_version(feed_->feed, installation_->record(), *env_.updates, version);
        plan_assets(plan, feed_->feed, installation_->record(), installation_->paths().assets());
        install_plan(plan);
    } catch (...) {
        fail(std::current_exception());
    }
}

void Model::roll_back() {
    if (installation_ && !installation_->record().game.previous.empty())
        use_version(installation_->record().game.previous);
}

void Model::remove_version(std::string version) {
    if (change([&](Installation &installation) { installation.remove(Component::game, version); }))
        tell(Notice::Kind::success, "Version " + version + " was removed.");
    replan();
}

void Model::set_channel(Channel channel) {
    if (settings.channel == channel)
        return;
    settings.channel = channel;
    save_settings();
    feed_.reset();
    plan_ = {};
    if (env_.updates)
        update_ = UpdateState::unknown;
    check_updates();
}

// ---- preferences and diagnostics

void Model::save_settings() {
    try {
        launcher::save_settings(env_.user_dir, settings);
    } catch (const std::exception &error) {
        log(error.what());
    }
}

std::string Model::capability_problem() const {
    if (!launcher_problem_.empty())
        return launcher_problem_;
    if (!supports_enhanced_)
        return capability_problem_.empty()
                   ? "This game version supports Classic only. Update the game to use Enhanced."
                   : capability_problem_;
    return {};
}

bool Model::select_experience(app::Experience experience) {
    if (!installation_ || work_ != Work::none || playing())
        return false;
    // Use the last assessment for editing. Play refreshes it before starting
    // a process, so choosing a profile never blocks on hashing the game.
    if (experience == app::Experience::enhanced && !supports_enhanced_) {
        tell(Notice::Kind::warning, capability_problem());
        return false;
    }
    if (enhancements.experience == experience && save_choice_problem_.empty())
        return true;
    enhancements.experience = experience;
    return save_enhancements();
}

std::string Model::shared_progress_problem() const {
    const auto version = installation_ ? installation_->record().game.active : std::string{};
    return "Game version " + version +
           " cannot share Classic progress. Choose separate Enhanced progress under Experience, "
           "or select a newer game version.";
}

bool Model::select_progress(app::EnhancedProgress progress) {
    if (!installation_ || work_ != Work::none || playing())
        return false;
    if (progress == app::EnhancedProgress::classic && !supports_shared_progress_) {
        tell(Notice::Kind::warning, shared_progress_problem());
        return false;
    }
    if (enhancements.progress == progress && save_choice_problem_.empty())
        return true;
    const auto previous = enhancements.progress;
    enhancements.progress = progress;
    if (!save_enhancements()) {
        enhancements.progress = previous;
        return false;
    }
    return true;
}

bool Model::save_enhancements() {
    if (enhancements_read_only_) {
        enhancements = persisted_enhancements_;
        tell(Notice::Kind::warning,
             "Enhanced settings were written by a newer version and cannot be changed here.");
        return false;
    }
    try {
        app::save_enhancements(env_.user_dir, enhancements);
        persisted_enhancements_ = enhancements;
        // An explicit edit has written a readable choice.
        save_choice_problem_.clear();
        return true;
    } catch (const std::exception &error) {
        log(error.what());
        enhancements = persisted_enhancements_;
        tell(Notice::Kind::error, "Enhanced settings could not be saved.");
        return false;
    }
}

std::string redact(std::string text, const fs::path &user_dir, const fs::path &root) {
    const auto replace = [&](const std::string &from, std::string_view to) {
        if (from.size() < 3)
            return;
        for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
            text.replace(at, from.size(), to);
    };
    // Longest first, so that a folder inside another keeps its own name.
    replace(platform::utf8(root), "<installation>");
    replace(platform::utf8(user_dir), "<user data>");
    for (const char *variable : {"USERPROFILE", "HOME"})
        if (const char *home = std::getenv(variable))
            replace(home, "<home>");
    for (const char *variable : {"USERNAME", "USER", "LOGNAME"})
        if (const char *user = std::getenv(variable))
            replace(user, "<user>");
    return text;
}

void Model::log(std::string_view text) const {
    try {
        const auto folder = env_.user_dir / "logs";
        fs::create_directories(folder);
        const auto file = folder / "launcher.log";
        std::error_code error;
        if (fs::file_size(file, error) > 256U * 1024U && !error) {
            auto old = file;
            old += ".old";
            fs::rename(file, old, error);
        }
        auto line = redact(std::string(text), env_.user_dir, root_);
        std::ranges::replace(line, '\n', ' ');
        std::ofstream(file, std::ios::app)
            << (env_.now ? format_time(env_.now()) : std::string()) << ' ' << line << '\n';
    } catch (const std::exception &) {
        // Diagnostics never stop anything.
    }
}

} // namespace mcr::launcher
