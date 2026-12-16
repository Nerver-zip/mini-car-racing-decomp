#pragma once

#include "hud.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mcr::app::race {

struct VehicleIndicator {
    int alpha{-1};
    bool hidden{};
    using Shape = std::array<render::OriginalWeaponVisualVertex, 7>;
    std::optional<Shape> candidate;
    std::optional<Shape> vertices;

    void project(std::span<const float, 16> camera, std::array<float, 3> angles,
                 std::array<std::int32_t, 2> origin);
    void composite(std::vector<std::uint16_t> &canvas, const render::NativeRaceViewport &view,
                   std::size_t visible_spans, std::uint16_t color);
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
    VehicleIndicator *indicator{};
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
