#pragma once

#include <string>
#include <string_view>

namespace mcr::launcher {

// The launcher is released independently of the game.
[[nodiscard]] std::string_view launcher_version() noexcept;

// Where this build looks for updates and whom it believes. Both are fixed at
// build time; a build without them installs and plays, and says that it has
// no update service.
struct UpdateService {
    std::string_view feed_url; // folder that holds <channel>.json, ends in '/'
    std::string_view root;     // signed root document
    bool fixture{};            // a test build: marked in the interface
    [[nodiscard]] bool configured() const noexcept { return !feed_url.empty() && !root.empty(); }
};
[[nodiscard]] UpdateService update_service() noexcept;

// Every release with its notes. The page of a single version comes signed in
// the feed; this one is fixed here, so it also works without a feed.
inline constexpr const char *releases_page =
    "https://github.com/Nerver-zip/mini-car-racing-decomp/releases";

// What `mini-car-racing-launcher --build-info` prints.
[[nodiscard]] std::string launcher_build_info();

} // namespace mcr::launcher
