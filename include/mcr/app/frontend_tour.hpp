#pragma once

#include "mcr/app/frontend_state.hpp"
#include "mcr/app/world_tour/campaign.hpp"

// Between FrontendTour in the state of the menus and the rules of the World Tour.
namespace mcr::app {

// The pilot's campaign, or null.
[[nodiscard]] const world_tour::Campaign *
frontend_campaign(const FrontendNavigationState &state) noexcept;
[[nodiscard]] bool frontend_can_continue_tour(const FrontendNavigationState &state) noexcept;
// The world marked on the league screen, or null.
[[nodiscard]] const world_tour::World *
frontend_tour_world(const FrontendNavigationState &state) noexcept;
[[nodiscard]] world_tour::WorldState frontend_world_state(const FrontendNavigationState &state,
                                                          world_tour::WorldRef ref);
// Where the garage, the car selector and the options lead back to.
[[nodiscard]] FrontendScreen frontend_game_menu(const FrontendNavigationState &state) noexcept;
// Lends the campaign's car and money to the garage, which all modes share.
void show_frontend_campaign(FrontendNavigationState &state);
// Marks the world that is next, or the last one when none is.
void mark_next_world(FrontendNavigationState &state);
// Keeps what the player has bought. apply_frontend_action calls this after
// every action while a World Tour is open.
void store_frontend_campaign_garage(FrontendNavigationState &state);

} // namespace mcr::app
