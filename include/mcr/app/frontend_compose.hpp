#pragma once

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_canvas.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace mcr::app {

// Special 57x31 course/vehicle arrow art (DAT 120).
inline constexpr int frontend_arrow_art_width = 57;
inline constexpr int frontend_arrow_art_height = 31;

struct FrontendComposeAssets {
    // 640x480 RGB565 background resource of the screen being composed. The
    // original art already contains title bars, label plates and value boxes.
    std::span<const std::uint16_t> scene;
    render::FrontendWidgetArt widgets;
    std::span<const std::uint16_t> arrow;
    // 256x128 course landscape with its animated overlay already applied.
    std::span<const std::uint16_t> course_preview;
    const formats::SystemFont* font{};
};

enum class FrontendWidgetKind : std::uint8_t {
    button,  // ordinary 23-pixel push button
    arrow,   // 57x31 special button
};

struct FrontendWidget {
    std::string_view label;
    render::FrontendRect rect;
    FrontendWidgetKind kind{FrontendWidgetKind::button};
    bool focused{};
};

// True when `screen` is composed from template widgets by
// compose_frontend_screen; other screens use the adapter's older path.
[[nodiscard]] bool frontend_screen_is_composed(FrontendScreen screen) noexcept;

void compose_frontend_screen(render::FrontendCanvas& canvas,
                             const FrontendComposeAssets& assets,
                             const FrontendNavigationState& state,
                             std::span<const FrontendWidget> widgets);

}  // namespace mcr::app
