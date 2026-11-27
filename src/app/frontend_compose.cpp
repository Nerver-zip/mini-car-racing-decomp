#include "mcr/app/frontend_compose.hpp"

#include "mcr/simulation/time_trial_session.hpp"

#include <string>

namespace mcr::app {
namespace {

// Static control rectangles are the RT_DIALOG rectangles of the pinned
// executable (see formats/ASPHALT-DUELL-DIALOGS.md).
void compose_course_selector(render::FrontendCanvas& canvas,
                             const FrontendComposeAssets& assets,
                             const FrontendNavigationState& state) {
    const auto& font = *assets.font;
    // Template 0x7A.
    canvas.label(font, "Select a course", {380, 23, 253, 24});
    const std::string league =
        std::string("League ") +
        static_cast<char>('A' + state.selected_course / 5U);
    canvas.label(font, league, {427, 64, 118, 18});
    canvas.label(font, "Best Driver:", {37, 118, 96, 17});
    canvas.label(font, "Best Time:", {37, 143, 96, 17});
    const auto record = state.course_record_ticks.at(state.selected_course);
    if (record > 0) {
        canvas.label(font,
                     state.course_record_drivers.at(state.selected_course),
                     {170, 118, 96, 17});
        const auto time = simulation::format_original_race_time(record);
        canvas.label(font, time.data(), {170, 143, 96, 17});
    }
    canvas.blit(assets.course_preview, 256, 128, 354, 87);
}

}  // namespace

bool frontend_screen_is_composed(FrontendScreen screen) noexcept {
    return screen == FrontendScreen::course_selector;
}

void compose_frontend_screen(render::FrontendCanvas& canvas,
                             const FrontendComposeAssets& assets,
                             const FrontendNavigationState& state,
                             std::span<const FrontendWidget> widgets) {
    canvas.blit(assets.scene, render::frontend_width, render::frontend_height,
                0, 0);
    if (assets.font == nullptr) return;
    if (state.screen == FrontendScreen::course_selector) {
        compose_course_selector(canvas, assets, state);
    }
    for (const auto& widget : widgets) {
        if (widget.kind == FrontendWidgetKind::arrow) {
            canvas.blit(assets.arrow, frontend_arrow_art_width,
                        frontend_arrow_art_height, widget.rect.x,
                        widget.rect.y);
            // The label is centred over a 58-pixel width.
            canvas.label(*assets.font, widget.label,
                         {widget.rect.x, widget.rect.y,
                          frontend_arrow_art_width + 1,
                          frontend_arrow_art_height});
        } else {
            canvas.button(assets.widgets, *assets.font, widget.label,
                          widget.rect.x, widget.rect.y, widget.rect.width,
                          widget.focused);
        }
    }
}

}  // namespace mcr::app
