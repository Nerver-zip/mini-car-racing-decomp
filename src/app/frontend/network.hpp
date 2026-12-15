#pragma once

#include "mcr/app/frontend_lan.hpp"
#include "mcr/platform/lan.hpp"

#include <filesystem>

namespace mcr::app::frontend {

// The window owns this object through every menu/race handoff.
class NetworkGame {
  public:
    explicit NetworkGame(const std::filesystem::path &data) : data_(data), endpoint(session) {}
    ~NetworkGame();
    [[nodiscard]] bool pump(FrontendNavigationState &state);
    [[nodiscard]] FrontendTransitionResult activate(FrontendNavigationState &state,
                                                    FrontendAction action, std::uint32_t target);
    void stop(FrontendNavigationState &state, lan::Reason reason);
    void trace(const FrontendNavigationState &state, std::string_view event) const;

    const std::filesystem::path &data_;
    lan::Session session;
    platform::LanEndpoint endpoint;
    LanNavigation menu;

  private:
    std::vector<platform::LanInterface> interfaces_;
    std::size_t interface_{};
    std::optional<lan::Digest> fingerprint_;
    bool active_{};
    void browse(FrontendNavigationState &state);
    void choose(FrontendNavigationState &state);
    bool listings(FrontendNavigationState &state) const;
};

} // namespace mcr::app::frontend
