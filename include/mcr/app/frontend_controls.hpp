#pragma once

#include "mcr/app/frontend_compose.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// Logical screen coordinates are integers on the 640x480 menu canvas.
// Native event handling and the coverage tool use the same template order.
struct FrontendControl {
    std::string label;
    render::FrontendRect bounds{};
    FrontendAction action{FrontendAction::close_panel};
    bool enabled{true};
    std::optional<FrontendAction> selection_action;
    std::optional<std::size_t> binding_index;
    FrontendWidgetKind kind{FrontendWidgetKind::button};
    std::optional<FrontendSlider> slider{};
    // False for the extra hit areas of one control (list and combo rows).
    bool tab_stop{true};
    // Session list row or immutable player ID attached to a LAN action.
    std::uint32_t network_target{};

    // A radio button can have its own selection action.
    [[nodiscard]] FrontendAction activation() const noexcept {
        return selection_action.value_or(action);
    }
};

[[nodiscard]] std::string_view frontend_screen_name(FrontendScreen screen) noexcept;
[[nodiscard]] std::vector<FrontendControl> frontend_controls(const FrontendNavigationState &state);

[[nodiscard]] bool frontend_emblem_control(const FrontendControl &control) noexcept;
[[nodiscard]] bool frontend_activates_on_release(const FrontendControl &control) noexcept;
[[nodiscard]] bool frontend_box_open(const FrontendNavigationState &state) noexcept;
[[nodiscard]] bool frontend_list_row(const FrontendNavigationState &state,
                                     const FrontendControl &control) noexcept;
[[nodiscard]] int step_frontend_control_focus(const std::vector<FrontendControl> &controls,
                                              int focused, int direction);
// The Tour screens are not lists: an arrow key moves to the nearest sign or
// button in its direction. Between the two it goes to the button that goes on,
// and to the sign that is chosen. Tab keeps the order of the list.
[[nodiscard]] int step_frontend_road_focus(const FrontendNavigationState &state,
                                           const std::vector<FrontendControl> &controls,
                                           int focused, FrontendKey key) noexcept;
// Where a key leads, and what is chosen on the way.
struct FocusStep {
    int focused{};
    std::optional<FrontendAction> action;
};
// The statistics: the pages are a column on the left, and open under the
// focus. Right leads into the page, where up and down move in its list.
[[nodiscard]] FocusStep step_frontend_stats(const FrontendNavigationState &state,
                                            const std::vector<FrontendControl> &controls,
                                            int focused, FrontendKey key);
// The modes of Single Player are such a column as well. Up and down also change
// the mode from its buttons on the right, where the screen opens.
[[nodiscard]] FocusStep step_frontend_modes(const FrontendNavigationState &state,
                                            const std::vector<FrontendControl> &controls,
                                            int focused, FrontendKey key);
[[nodiscard]] int frontend_default_focus(const FrontendNavigationState &state,
                                         const std::vector<FrontendControl> &controls);

// The strings in the widget list borrow storage from controls.
[[nodiscard]] std::vector<FrontendWidget>
frontend_widgets(const FrontendNavigationState &state, const std::vector<FrontendControl> &controls,
                 int focused, int pressed = -1);

} // namespace mcr::app
