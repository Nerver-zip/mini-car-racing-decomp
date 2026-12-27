#pragma once

// Choosing, downloading and activating signed releases.

#include "mcr/launcher/http.hpp"
#include "mcr/launcher/installation.hpp"
#include "mcr/launcher/trust.hpp"

#include <optional>
#include <string>
#include <vector>

namespace mcr::launcher {

// What this installation has accepted so far, stored as trust.json in its
// root. Losing it only loses replay protection for the next check; it can
// never add trust, since every root must chain from the built-in one.
struct TrustState {
    std::vector<std::string> roots; // envelopes after the built-in root
    FeedMark stable, experimental;
    [[nodiscard]] FeedMark &mark(Channel channel) noexcept {
        return channel == Channel::stable ? stable : experimental;
    }
};
[[nodiscard]] TrustState load_trust_state(const std::filesystem::path &root);
void save_trust_state(const std::filesystem::path &root, const TrustState &state);

struct UpdateContext {
    std::string feed_url;
    Root root; // built-in
    std::string target;
    std::string launcher_version; // the running launcher
    bool loopback_http{};
};

struct UpdateCheck {
    Feed feed;
    bool expired{};
    Seconds checked{};
};
// Fetch newer roots and the channel's feed, verify both and remember them in
// `root`. It reads and writes nothing else, so it may run during a race.
[[nodiscard]] UpdateCheck check_for_updates(const std::filesystem::path &root, HttpClient &http,
                                            const UpdateContext &context, Channel channel,
                                            Seconds now, ProgressSink &progress);
// Mark installed versions that the publisher revoked. Returns whether the
// record changed.
bool apply_revocations(Record &record, const Feed &feed);

// What to install to reach the newest usable releases.
struct UpdatePlan {
    std::optional<Release> launcher, game;
    std::vector<Release> assets;
    // A newer game exists but no launcher that can manage it.
    std::string blocked;
    [[nodiscard]] bool empty() const noexcept { return !launcher && !game && assets.empty(); }
    [[nodiscard]] std::uint64_t download_size() const noexcept {
        auto size = (launcher ? launcher->size : 0) + (game ? game->size : 0);
        for (const auto &package : assets)
            size += package.size;
        return size;
    }
};
// The release page of the most important part of an offer; empty when the feed
// names none.
[[nodiscard]] std::string notes_page(const UpdatePlan &plan);
// What the feed says about one version for this system, or null.
[[nodiscard]] const Release *find_release(const Feed &feed, Component component,
                                          std::string_view version, std::string_view target,
                                          std::string_view asset = {});
[[nodiscard]] UpdatePlan plan_update(const Feed &feed, const Record &record,
                                     const UpdateContext &context);
// Reaching one particular game release, older or newer, plus the launcher
// it needs.
[[nodiscard]] UpdatePlan plan_version(const Feed &feed, const Record &record,
                                      const UpdateContext &context, const std::string &version);
// Complete a plan with the asset packages that its game reads, or else the
// active game: those that are missing in `folder`, outdated or withdrawn. An
// optional package is only kept up to date, never added.
void plan_assets(UpdatePlan &plan, const Feed &feed, const Record &record,
                 const std::filesystem::path &folder);
// A large package that the active game can use and the player may ask for.
struct OptionalPackage {
    app::AssetNeed need;
    std::string installed; // its version, or empty
    std::uint64_t installed_size{};
    std::optional<Release> offer; // what the feed has instead of nothing or an old one
};
[[nodiscard]] std::vector<OptionalPackage> optional_packages(const Feed *feed,
                                                             const Installation &installation);
// Releases for this target, newest first; revoked ones are included, marked.
[[nodiscard]] std::vector<Release> releases_for(const Feed &feed, Component component,
                                                std::string_view target);

// Download and verify everything in the plan before anything changes, then
// install the packages. Nothing is selected yet.
void fetch_plan(Installation &installation, const UpdatePlan &plan, const UpdateContext &context,
                HttpClient &http, const Probe &probe, ProgressSink &progress);

enum class NextStep : std::uint8_t {
    done,
    // The new launcher must start now; it continues with pending_game.
    restart_launcher,
    // Everything is installed; the switch waits until the game ends.
    wait_for_game,
};
// Select the plan's versions: the launcher first, the game after it runs.
[[nodiscard]] NextStep activate_plan(Installation &installation, const UpdatePlan &plan,
                                     const std::filesystem::path &profile,
                                     const std::filesystem::path &other_profile = {});

// Check the launcher's version and profile compatibility before backing up
// the saves and changing the selection.
void switch_game(Installation &installation, std::string version,
                 const std::filesystem::path &profile,
                 const std::filesystem::path &other_profile = {});

} // namespace mcr::launcher
