#pragma once

#include "race/assets/dat.hpp"

#include "mcr/app/enhancements.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/presentation.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace mcr::platform { class SdlGamepads; }

namespace mcr::app::race {

struct FrontendWidgetPixels {
    render::FrontendPointer pointer;
    std::vector<std::uint16_t> button;
    std::vector<std::uint16_t> button_focused;
    std::vector<std::uint16_t> list_frame;
    std::vector<std::uint16_t> button_pressed;

    [[nodiscard]] render::FrontendWidgetArt art() const noexcept {
        return {button, button_focused, list_frame, button_pressed};
    }
};

[[nodiscard]] FrontendWidgetPixels load_frontend_widgets(DatFile &dat);
[[nodiscard]] render::FrontendCanvas capture_race_canvas(render::NativeRenderer &renderer);
// The frozen race below a box, and how the window shows both.
struct RaceBoxView {
    SDL_Window *window{};
    render::FrontendCanvas background;
    std::function<void(const render::FrontendCanvas &)> present;
    std::function<render::LogicalPoint(float x, float y)> locate; // from window pixels
};
[[nodiscard]] RaceBoxView classic_box_view(render::NativeRenderer &renderer);
// Run a modal dialog over the frozen race frame. `focused` starts on the
// original's initial button; app::FrontendRaceBox holds the input rules.
// Returns the activated button, or nullopt when the window is closed.
[[nodiscard]] std::optional<int>
run_race_dialog(const RaceBoxView &view, std::span<const render::FrontendRect> buttons, int focused,
                const std::function<void(render::FrontendCanvas &, int, int)> &draw,
                const render::FrontendPointer &pointer,
                const RuntimeEnhancements *runtime = nullptr,
                mcr::platform::SdlGamepads *gamepads = nullptr);

struct DialogAssets {
    formats::SystemFont font;
    FrontendWidgetPixels widgets;
};
[[nodiscard]] DialogAssets load_dialog_assets(DatFile &dat, const std::filesystem::path &font_path);

} // namespace mcr::app::race
