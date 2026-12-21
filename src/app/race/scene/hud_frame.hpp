#pragma once

#include "hud.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/vehicle_indicator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mcr::app::race {

struct VehicleIndicator : render::VehicleIndicator {
    void composite(std::vector<std::uint16_t> &canvas, const render::NativeRaceViewport &view,
                   std::size_t visible_spans, std::uint16_t color) noexcept {
        render::VehicleIndicator::composite(canvas, 640U, view, visible_spans, color);
    }
};

// Time Trial draws immediately. Versus draws after the renderer resolves the
// scene, when the temporary compositor and its local variables are gone.
// HUD storage and the viewer's dialog font are borrowed. DriveScene clears the queued
// operation before destroying that storage.
struct HudFrame {
    static constexpr std::size_t width = 640U;
    static constexpr std::size_t height = 480U;

    explicit HudFrame(const HudState &hud);
    HudFrame(HudState &&) = delete;

    struct Marker {
        formats::MinimapPixel position;
        std::array<std::uint8_t, 3> color;
    };

    std::optional<render::NativeRaceViewport> viewport;
    render::VehicleIndicator *indicator{};
    const formats::SystemFont *tag_font{};
    std::string local_name;
    render::TimeTrialHudState state;
    std::optional<render::FunBannerSprites> versus;
    std::vector<Marker> markers;
    std::optional<formats::MinimapPixel> flag;
    bool keep_flag{};

    void operator()(std::vector<std::uint16_t> &canvas, std::size_t visible_spans = 0) const;

  private:
    const HudState &hud;
    render::TimeTrialHudSprites sprites;
};

} // namespace mcr::app::race
