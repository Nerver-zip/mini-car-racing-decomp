#pragma once

#include "mcr/app/frontend_navigation.hpp"

#include <cstdint>
#include <optional>

namespace mcr::app::test {

// Run exactly the same assertions in CTest and in the transition dumper.
// The dumper supplies recording functions that forward to the model.
struct NavigationChecks {
    FrontendTransitionResult (*apply)(FrontendNavigationState &,
                                      FrontendAction) = apply_frontend_action;
    std::optional<FrontendAction> (*escape)(const FrontendNavigationState &) =
        frontend_escape_action;
    FrontendTransitionResult (*slider)(FrontendNavigationState &, FrontendSlider, int,
                                       int) = set_frontend_option_slider;
    FrontendTransitionResult (*volume)(FrontendNavigationState &,
                                       std::uint8_t) = set_frontend_sound_volume;
    int failures{};
};

int run_navigation_checks(NavigationChecks checks = {});

} // namespace mcr::app::test
