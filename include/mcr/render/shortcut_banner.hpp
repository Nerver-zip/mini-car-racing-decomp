#pragma once

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

namespace mcr::render {

// "Illegal Shortcut!" and "Go Back!" for Enhanced. The original has no such
// message, so both lines are put together from letters of its other banners,
// which are read from the player's own archive.
using ShortcutBanner = std::array<formats::HudSprite, 2>;

// `word` gives a banner of the archive by its number. Nothing when one is
// missing or too small.
[[nodiscard]] std::optional<ShortcutBanner>
compose_shortcut_banner(const std::function<std::optional<formats::HudSprite>(std::uint16_t)> &word);

} // namespace mcr::render
