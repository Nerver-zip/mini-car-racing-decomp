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
    // Leave after the session closed. When an eliminated host ends the
    // league, a guest shows Game Over with the host's drivers, then Main.
    void exit(FrontendNavigationState &state, const lan::Session &session);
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

// True after an agreed settlement that ends this peer's network game: the
// final result, or a Championship league that none of a guest's local
// seats survived. The original closes such a peer's session at 0x419d97
// and shows its Results, rating and Game Over locally before Main.
[[nodiscard]] bool lan_leaves_after_settlement(const lan::Session &session) noexcept;

// A host whose seats all failed a non-final league. It stays through
// Results and Overall Rating, then ends the game for every peer (Bye
// `eliminated`, 0x433df0(2) and 0x432180). Original 20261215T224049Z-2648733.
[[nodiscard]] bool lan_host_eliminated(const lan::Session &session) noexcept;

// Rows of the host's drivers that the last settlement removed. A guest
// shows these names on Game Over when the host ends the league.
[[nodiscard]] std::vector<std::string> lan_host_disqualified(const lan::Session &session);

} // namespace mcr::app
