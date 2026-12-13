#pragma once

#include "hud.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

// Time Trial draws immediately. Versus draws after the renderer resolves the
// scene, when the temporary compositor and its local variables are gone.
// Only the race's HUD storage is borrowed. DriveScene clears the queued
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

    bool quadrant{};
    render::TimeTrialHudState state;
    std::optional<render::FunBannerSprites> versus;
    std::vector<Marker> markers;

    void operator()(std::vector<std::uint16_t> &canvas) const;

  private:
    const HudState &hud;
    render::TimeTrialHudSprites sprites;
};

} // namespace mcr::app::race
