#pragma once

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/lan/session.hpp"

namespace mcr::app {

// Local records use the original menu code page. Wire strings use UTF-8.
[[nodiscard]] std::string lan_caption(std::string_view utf8);
[[nodiscard]] std::string lan_text(std::string_view ansi, std::size_t bytes);
[[nodiscard]] std::vector<lan::Seat> lan_seats(const FrontendNavigationState &state);

// The local profile table is private to the machine. Only this mapping
// survives compaction of local survivors between championship rounds.
class LanNavigation {
  public:
    void enter(const FrontendNavigationState &state);
    void exit(FrontendNavigationState &state, lan::Reason reason);
    [[nodiscard]] std::uint8_t slot(const lan::Driver &driver) const noexcept;
    [[nodiscard]] bool sync(FrontendNavigationState &state, const lan::Session &session);
    [[nodiscard]] FrontendTransitionResult act(FrontendNavigationState &state,
                                               lan::Session &session, FrontendAction action,
                                               std::uint32_t target = 0);
    [[nodiscard]] bool options(FrontendNavigationState &state, lan::Session &session);
    void submit_chat(FrontendNavigationState &state, lan::Session &session);

  private:
    std::array<std::uint8_t, frontend_local_player_limit> slots_{};
    std::array<lan::DriverId, frontend_local_player_limit> local_{};
    lan::PeerId self_{};
    lan::Phase phase_{lan::Phase::browsing};
    std::uint64_t updates_{};
    bool pending_{};

    void garage(FrontendNavigationState &state, const lan::Room &room, bool first);
    [[nodiscard]] bool command(FrontendNavigationState &state, lan::Session &session,
                               FrontendAction action, std::uint32_t target);
};

} // namespace mcr::app
