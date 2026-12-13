#include "screens.hpp"

#include "mcr/app/frontend_state.hpp"

#include <array>

namespace mcr::app::frontend::screens {

void compose_about(Canvas &canvas, const FrontendComposeAssets &assets) {
    const auto &font = *assets.font;
    // Template 0xDE.
    constexpr Rect panel{80, 169, 478, 297};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    plate_label(canvas, font, "Programming", {214, 189, 213, 16});
    canvas.label(font, "Oliver Groth, Christian Muth, Martin Schlott", {214, 208, 213, 16});
    plate_label(canvas, font, "Renderings", {214, 236, 213, 16});
    canvas.label(font, "Oliver Groth", {214, 254, 213, 16});
    plate_label(canvas, font, "Graphics", {214, 283, 213, 16});
    canvas.label(font, "Andreas Hartmann", {214, 303, 213, 16});
    plate_label(canvas, font, "Music", {214, 333, 213, 16});
    canvas.label(font, "Rainer Nickel", {214, 354, 213, 16});
    plate_label(canvas, font, "Beta Tester: Alexander Hutsch, Arthur Kanz, Andreas Hartmann",
                {97, 387, 446, 16});
    // CP1252 'a umlaut', as stored in the executable.
    plate_label(canvas, font, "Stefan Holl\xe4nder, Henri Schmidhuber", {97, 407, 446, 16});
}

void compose_options(Canvas &canvas, const FrontendComposeAssets &assets,
                     const FrontendNavigationState &state,
                     std::span<const FrontendWidget> widgets) {
    const auto &font = *assets.font;
    // Template 0xDB.
    if (!assets.panel_arriving) {
        canvas.label(font, "Car Graphics", {7, 85, 170, 25});
        canvas.label(font, "Sound-Volume", {7, 278, 170, 25});
    }
    for (const auto &widget : widgets) {
        if (widget.kind != FrontendWidgetKind::slider) continue;
        const auto &rect = widget.rect;
        canvas.strip(assets.slider_track, rect);
        const int thumb =
            rect.x + 23 + (rect.width - 48) * static_cast<int>(state.pending_sound_volume) / 255;
        canvas.blit(assets.slider_thumb, 9, 25, thumb, rect.y);
        if (widget.focused && assets.checkbox.size() >= 144U)
            canvas.blit(assets.checkbox.first(144U), 12, 12, rect.x + 6, rect.y + 6);
    }
}

void compose_controls(Canvas &canvas, const FrontendComposeAssets &assets,
                      const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    // Template 0xCF: title and one key name under each binding button.
    // All are static-class controls, which a sliding panel leaves out.
    if (assets.panel_arriving) return;
    // A new driver is not in the list yet; the title names the typed text.
    const auto name =
        state.pending_new_driver ? std::string_view(state.edited_driver_name) : driver_name(state);
    plate_label(canvas, font, "Configuration for " + std::string(name), {0, 91, 314, 25});
    constexpr std::array<Rect, 9U> fields{{{130, 150, 115, 25},
                                           {20, 205, 115, 25},
                                           {230, 205, 115, 25},
                                           {130, 260, 115, 25},
                                           {30, 325, 115, 25},
                                           {235, 325, 115, 25},
                                           {402, 148, 128, 25},
                                           {402, 210, 128, 25},
                                           {402, 270, 128, 25}}};
    for (std::size_t i = 0U; i < fields.size(); ++i) {
        canvas.label(font, frontend_binding_key_name(state.driver_bindings[i]), fields[i]);
    }
}

} // namespace mcr::app::frontend::screens
