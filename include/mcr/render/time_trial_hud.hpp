#pragma once

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/formats/asphalt_duell_texture_bank.hpp"

#include "mcr/render/race_viewport.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

namespace mcr::render {

// Time Trial HUD reconstructed from the original full-frame captures
// (post-HUD 640x480 frames, canonical AsphaltDuell.exe). Every position below
// is measured on original frames; the sprites are the original run-coded DAT
// resources decoded with formats::decode_hud_sprite.
//
// Layout (640x480):
//  * `LAP` label (resource 218, 31x18) at (9, 1)
//  * lap number (big digits 198..207, 25x38) at (40, 1)
//  * minimap mask (155x155 coverage, 1:1) at (0, 0)
//  * vehicle marker diamond at the minimap world transform (top-left)
//  * `BT:` label (resource 242, 21x16) at (480, 20)
//  * best time digits (small digits 208..217, 13x20) from x = 500, y = 20
//  * running time digits from x = 500, y = 40
//  * timer colon = resource 223 (8x13); digit advance 13, colon advance 8
//  * status strip covers rows 460..479; health slot at x 160..211,
//    rows 461..468 (bevel in the strip), frame at 161..210 x 462..467.
inline constexpr long kHudLapLabelX = 9;
inline constexpr long kHudLapLabelY = 0;
inline constexpr long kHudLapDigitX = 40;
inline constexpr long kHudLapDigitY = 0;
inline constexpr long kHudBestLabelX = 480;
inline constexpr long kHudBestLabelY = 19;
// False-start banner ("False Start!", DAT 240) blink. FUN_0043c390 draws its
// messages only while the race tick modulo 120 exceeds 60 (0x43d757..0x43d764),
// so the phase follows the race clock, not the crossing.
inline constexpr std::int32_t kHudMessageBlinkPeriodTicks = 120;
inline constexpr std::int32_t kHudMessageBlinkOffTicks = 60;

[[nodiscard]] constexpr bool false_start_banner_visible_for(
    std::int32_t race_tick) noexcept {
    return race_tick % kHudMessageBlinkPeriodTicks > kHudMessageBlinkOffTicks;
}

inline constexpr long kHudTimerX = 500;
inline constexpr long kHudBestTimeY = 20;
inline constexpr long kHudRunningTimeY = 40;
inline constexpr long kHudDigitAdvance = 13;
inline constexpr long kHudColonAdvance = 8;
// The 8x13 colon sprite is vertically centred in the 19-px digit row; the
// original valid-start frames place it three pixels below the digit top.
inline constexpr long kHudTimerColonYOffset = 3;
inline constexpr std::size_t kHudStatusTop = 460;
inline constexpr std::size_t kHudStatusRows = 20;

[[nodiscard]] constexpr std::uint16_t hud_rgb565(std::uint8_t r, std::uint8_t g,
                                                 std::uint8_t b) noexcept {
    return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// Expands an RGB565 value back to 8-bit channels with bit replication.
[[nodiscard]] constexpr std::array<std::uint8_t, 3U> hud_expand_rgb565(
    std::uint16_t value) noexcept {
    const std::uint8_t r = static_cast<std::uint8_t>((value >> 11) & 31U);
    const std::uint8_t g = static_cast<std::uint8_t>((value >> 5) & 63U);
    const std::uint8_t b = static_cast<std::uint8_t>(value & 31U);
    return {static_cast<std::uint8_t>((r << 3) | (r >> 2)),
            static_cast<std::uint8_t>((g << 2) | (g >> 4)),
            static_cast<std::uint8_t>((b << 3) | (b >> 2))};
}

inline void hud_put(std::vector<std::uint16_t>& pixels, std::size_t width,
                    std::size_t height, long x, long y, std::uint16_t color) {
    if (x < 0 || y < 0 || static_cast<std::size_t>(x) >= width ||
        static_cast<std::size_t>(y) >= height) {
        return;
    }
    pixels[static_cast<std::size_t>(y) * width + static_cast<std::size_t>(x)] = color;
}

// Blends a decoded run-coded sprite into an RGB565 raster: coverage / 8 of the
// requested colour over the existing pixel (FUN_0043f760's blend table).
inline void hud_draw_sprite(std::vector<std::uint16_t>& pixels, std::size_t width,
                            std::size_t height, long x, long y,
                            const formats::HudSprite& sprite, std::uint8_t r,
                            std::uint8_t g, std::uint8_t b) {
    for (std::uint32_t row = 0; row < sprite.height; ++row) {
        for (std::uint32_t col = 0; col < sprite.width; ++col) {
            const unsigned cov =
                sprite.coverage[static_cast<std::size_t>(row) * sprite.width + col];
            if (cov == 0U) continue;
            const long px = x + static_cast<long>(col);
            const long py = y + static_cast<long>(row);
            if (px < 0 || py < 0 || static_cast<std::size_t>(px) >= width ||
                static_cast<std::size_t>(py) >= height) {
                continue;
            }
            auto& dst = pixels[static_cast<std::size_t>(py) * width +
                               static_cast<std::size_t>(px)];
            const unsigned dr = (dst >> 11) & 31U;
            const unsigned dg = (dst >> 5) & 63U;
            const unsigned db = dst & 31U;
            // Measured on the valid-start HUD digits: coverage 8 is a solid
            // source fill, while coverage 1..7 blend with source weight
            // (8 - coverage)/8 (the inverse of the earlier formula). Fitting
            // the original timer pixels against the pre-HUD background gives
            // effective weights 0.80/0.71/0.59/0.45/0.33/0.23/0.10 for
            // coverage 1..7, matching that mapping.
            const unsigned source_weight = cov == 8U ? 8U : (8U - cov);
            const unsigned dest_weight = 8U - source_weight;
            const unsigned nr =
                (dr * dest_weight + (r >> 3) * source_weight) / 8U;
            const unsigned ng =
                (dg * dest_weight + (g >> 2) * source_weight) / 8U;
            const unsigned nb =
                (db * dest_weight + (b >> 3) * source_weight) / 8U;
            dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
        }
    }
}

// FUN_0043bc50, table at 0x43c27c. The fourth argument is the total
// participant count, including CPUs. Places are zero-based.
[[nodiscard]] constexpr std::uint16_t versus_rank_color565(
    std::size_t place, std::size_t participants) noexcept {
    if (place == 0U || (participants >= 6U && place == 1U)) return 0x67ecU;
    const auto last_yellow = participants >= 6U ? 3U : participants >= 4U ? 2U : 1U;
    return place <= last_yellow ? 0xffecU : 0xf904U;
}

// FUN_0043c390 uses a zero-based place to select the large digit, ordinal
// suffix and RGB565 text colour. The place is limited to the eight-row race
// roster; suffixes after 4th all reuse DAT 222 (`TH`).
inline void hud_draw_ordinal_rank(
    std::vector<std::uint16_t>& pixels, std::size_t width, std::size_t height,
    const std::array<std::optional<formats::HudSprite>, 10U>& digits,
    const std::array<std::optional<formats::HudSprite>, 4U>& suffixes,
    std::size_t place, std::uint16_t color565, const RaceHudLayout& layout = {}) {
    if (place >= 8U) return;
    const auto& digit = digits[place + 1U];
    const auto& suffix = suffixes[std::min(place, suffixes.size() - 1U)];
    if (!digit || !suffix) return;
    const auto color = hud_expand_rgb565(color565);
    hud_draw_sprite(pixels, width, height,
                    layout.rank_x - static_cast<long>(digit->width), layout.counter_y, *digit,
                    color[0], color[1], color[2]);
    hud_draw_sprite(pixels, width, height, layout.rank_x, layout.counter_y + layout.suffix_offset, *suffix,
                    color[0], color[1], color[2]);
}

// One-participant Fun modes retain their captured first-place presentation.
inline void hud_draw_fun_solo_rank(std::vector<std::uint16_t>& pixels,
                                   std::size_t width, std::size_t height,
                                   const formats::HudSprite& digit,
                                   const formats::HudSprite& suffix) {
    constexpr auto color = hud_expand_rgb565(0x67ecU);
    hud_draw_sprite(pixels, width, height, 160L - static_cast<long>(digit.width), 0,
                    digit, color[0], color[1], color[2]);
    hud_draw_sprite(pixels, width, height, 160L, 9L, suffix,
                    color[0], color[1], color[2]);
}

// Blits the original minimap coverage mask at 1:1 (the original draws it at
// the frame origin; the visible outline spans roughly x 36..118, y 55..98).
inline void hud_draw_minimap(std::vector<std::uint16_t>& pixels, std::size_t width,
                             std::size_t height, long x, long y,
                             const formats::CourseMinimapMask& mask) {
    for (std::uint32_t row = 0; row < mask.height; ++row) {
        for (std::uint32_t col = 0; col < mask.width; ++col) {
            const unsigned cov =
                mask.pixels[static_cast<std::size_t>(row) * mask.width + col];
            if (cov == 0U) continue;
            const long px = x + static_cast<long>(col);
            const long py = y + static_cast<long>(row);
            if (px < 0 || py < 0 || static_cast<std::size_t>(px) >= width ||
                static_cast<std::size_t>(py) >= height) {
                continue;
            }
            auto& dst = pixels[static_cast<std::size_t>(py) * width +
                               static_cast<std::size_t>(px)];
            const unsigned dr = (dst >> 11) & 31U;
            const unsigned dg = (dst >> 5) & 63U;
            const unsigned db = dst & 31U;
            // Same measured coverage blend as the HUD sprite blitter: 8 is a
            // solid source fill; 1..7 use source weight (8 - coverage)/8.
            const unsigned source_weight = cov == 8U ? 8U : (8U - cov);
            const unsigned dest_weight = 8U - source_weight;
            const unsigned nr =
                (dr * dest_weight + 31U * source_weight) / 8U;
            const unsigned ng =
                (dg * dest_weight + 63U * source_weight) / 8U;
            const unsigned nb =
                (db * dest_weight + 31U * source_weight) / 8U;
            dst = static_cast<std::uint16_t>((nr << 11) | (ng << 5) | nb);
        }
    }
}

// FUN_0043bc50 shades each driver's renderer color in eighths. The HUD
// at 0x43d25b..0x43d31b skips only the four corners, even for black paint.
inline void hud_draw_minimap_marker(std::vector<std::uint16_t>& pixels,
                                    std::size_t width, std::size_t height,
                                    long x, long y,
                                    std::array<std::uint8_t, 3> rgb = {255, 255, 33}) {
    static constexpr std::array<std::array<std::uint8_t, 5>, 5> weights{{
        {0, 7, 6, 5, 0},
        {7, 7, 6, 5, 4},
        {6, 6, 6, 4, 3},
        {5, 5, 4, 3, 1},
        {0, 4, 3, 2, 0},
    }};
    for (std::size_t row = 0; row < weights.size(); ++row) {
        for (std::size_t col = 0; col < weights[row].size(); ++col) {
            const auto weight = weights[row][col];
            if (!weight) continue;
            const auto shade = [weight](std::uint8_t v) {
                return static_cast<std::uint8_t>(v * weight / 8);
            };
            hud_put(pixels, width, height, x + static_cast<long>(col),
                    y + static_cast<long>(row), hud_rgb565(shade(rgb[0]), shade(rgb[1]), shade(rgb[2])));
        }
    }
}

// Flag minimap marker: FUN_0043c390 (0x43d340..0x43d447) draws a 5x5 blue 'x'
// from hud+0x1e8..0x218 when hud+0x54 is enabled (Capture/Keep modes).
inline void hud_draw_minimap_flag_marker(std::vector<std::uint16_t>& pixels,
                                         std::size_t width, std::size_t height,
                                         long x, long y) {
    struct Pixel {
        long dx;
        long dy;
        std::uint16_t color;
    };
    static constexpr std::array<Pixel, 9U> kFlagX{{
        {0L, 0L, 0x001bU}, {4L, 0L, 0x001bU},
        {1L, 1L, 0x001fU}, {3L, 1L, 0x001bU},
        {2L, 2L, 0x001bU},
        {1L, 3L, 0x001bU}, {3L, 3L, 0x001fU},
        {0L, 4L, 0x001bU}, {4L, 4L, 0x001bU},
    }};
    for (const auto& p : kFlagX) {
        hud_put(pixels, width, height, x + p.dx, y + p.dy, p.color);
    }
}

// Fun score display: FUN_0043e4c0 draws PTS: (DAT 241), optional hundreds digit,
// then either Keep the Flag's X.Y decimal format (0x43e5e3..0x43e6a2 with DAT 225
// dot at +14y from 0x43e641..0x43e656) or integer digits for Deathmatch / Capture.
inline void
hud_draw_fun_score(std::vector<std::uint16_t> &pixels, std::size_t width, std::size_t height,
                   const std::optional<formats::HudSprite> &pts_label,
                   const std::optional<formats::HudSprite> &dot_sprite,
                   const std::array<std::optional<formats::HudSprite>, 10U> &small_digits,
                   int score, bool keep_flag_mode, long base_x = 500L, long base_y = 20L) {
    if (pts_label) {
        hud_draw_sprite(pixels, width, height, base_x, base_y - 1L, *pts_label, 255, 255, 255);
    }
    long pen_x = base_x + (pts_label ? static_cast<long>(pts_label->width) + 2L : 29L);
    if (score < 0 && !keep_flag_mode) {
        for (long dx = 0; dx < 7L; ++dx) {
            hud_put(pixels, width, height, pen_x + dx, base_y + 9L, 0xffffU);
        }
        pen_x += kHudDigitAdvance;
        score = -score;
    } else if (score < 0) {
        score = 0;
    }
    const auto draw_digit = [&](int d, long x, long y) -> long {
        const auto& sprite = small_digits[static_cast<std::size_t>(std::clamp(d, 0, 9))];
        if (!sprite) return kHudDigitAdvance;
        hud_draw_sprite(pixels, width, height, x, y, *sprite, 255, 255, 255);
        return static_cast<long>(sprite->width);
    };
    if (score >= 100) {
        pen_x += draw_digit((score / 100) % 10, pen_x, base_y);
    }
    if (keep_flag_mode) {
        pen_x += draw_digit((score % 100) / 10, pen_x, base_y) - 6L;
        if (dot_sprite) {
            hud_draw_sprite(pixels, width, height, pen_x, base_y + 14L, *dot_sprite, 255, 255, 255);
        }
        draw_digit(score % 10, pen_x + 7L, base_y);
        return;
    }
    if (score >= 10) {
        pen_x += draw_digit((score % 100) / 10, pen_x, base_y);
    }
    draw_digit(score % 10, pen_x, base_y);
}

struct HudBannerRgb {
    std::uint8_t r{};
    std::uint8_t g{};
    std::uint8_t b{};
};

// FUN_0043fdd0(0xffb000, 0xffffff, alpha): interpolates from white (alpha=0)
// to amber-orange (255, 176, 0) as timer_ticks approaches max_ticks (180).
[[nodiscard]] constexpr HudBannerRgb hud_lerp_banner_color(
    int timer_ticks, int max_ticks = 180) noexcept {
    if (max_ticks <= 0) return {255U, 255U, 255U};
    const int alpha = std::clamp((timer_ticks * 255) / max_ticks, 0, 255);
    const int inv = 255 - alpha;
    return {
        static_cast<std::uint8_t>((255 * alpha + 255 * inv) >> 8),
        static_cast<std::uint8_t>((176 * alpha + 255 * inv) >> 8),
        static_cast<std::uint8_t>((0 * alpha + 255 * inv) >> 8),
    };
}

struct FunBannerSprites {
    std::optional<formats::HudSprite> attack_bonus;  // DAT 236
    std::optional<formats::HudSprite> combo_x;       // DAT 224 (`x`)
    std::optional<formats::HudSprite> armor_up;      // DAT 239
    std::optional<formats::HudSprite> ammo_up;       // DAT 234
    std::array<std::optional<formats::HudSprite>, 10U> small_digits;
    std::optional<formats::HudSprite> wrong_way{};   // DAT 235
    std::optional<formats::HudSprite> last_lap{};    // DAT 233
    std::optional<formats::HudSprite> false_start{}; // DAT 240
    std::optional<formats::HudSprite> cash{};        // DAT 238
};

struct FunBannerState {
    int attack_bonus_ticks{};
    int attack_bonus_combo{};
    int armor_up_ticks{};
    int ammo_up_ticks{};
    int max_ticks{180};
    int race_tick{};
    bool wrong_way{};
    int last_lap_ticks{};
    bool false_start{};
    int cash_ticks{};
};

// FUN_0043d5a0 draws the single-view Fun and Versus event banners centered
// at x=320 starting at y=40, advancing y_offset by (sprite_height + 2) up to
// the 219px (0xdb) vertical cap.
inline void hud_draw_fun_banners(std::vector<std::uint16_t>& pixels,
                                 std::size_t width, std::size_t height,
                                 const FunBannerSprites& sprites,
                                 const FunBannerState& state,
                                 const RaceHudLayout& layout = {}) {
    constexpr long kMaxYOffset = 219L;  // 0xdb
    long y_offset = 0L;

    const auto draw_centered = [&](const formats::HudSprite& sprite,
                                   int timer_ticks) -> bool {
        const long sprite_h = static_cast<long>(sprite.height);
        if (y_offset + sprite_h + 2L > kMaxYOffset) return false;
        const auto color = hud_lerp_banner_color(timer_ticks, state.max_ticks);
        const long x = layout.center_x - static_cast<long>(sprite.width / 2);
        hud_draw_sprite(pixels, width, height, x, layout.banner_y + y_offset, sprite,
                        color.r, color.g, color.b);
        y_offset += sprite_h + 2L;
        return true;
    };

    if (state.attack_bonus_ticks > 0 && sprites.attack_bonus &&
        draw_centered(*sprites.attack_bonus, state.attack_bonus_ticks)) {
        if (state.attack_bonus_combo > 1) {
            const int combo = std::clamp(state.attack_bonus_combo, 2, 9);
            const auto& digit = sprites.small_digits[static_cast<std::size_t>(combo)];
            const auto color = hud_lerp_banner_color(
                state.attack_bonus_ticks, state.max_ticks);
            if (digit) {
                hud_draw_sprite(pixels, width, height, layout.center_x, layout.banner_y + y_offset,
                                *digit, color.r, color.g, color.b);
            }
            if (sprites.combo_x) {
                const long x_pos = layout.center_x - static_cast<long>(sprites.combo_x->width);
                hud_draw_sprite(pixels, width, height, x_pos,
                                layout.banner_y + y_offset + 4L, *sprites.combo_x,
                                color.r, color.g, color.b);
            }
            if (digit) {
                y_offset += static_cast<long>(digit->height) + 2L;
            }
        }
    }
    // 0x43d722..0x43d957 reserves space even on the off half of a
    // blink. Half-width truncates before subtraction (DAT 233 is odd).
    const auto blink = [&](const formats::HudSprite& sprite) {
        const auto step = static_cast<long>(sprite.height) + 2;
        if (y_offset + step > kMaxYOffset) return false;
        if (false_start_banner_visible_for(state.race_tick)) {
            const long x = layout.center_x - static_cast<long>(sprite.width / 2);
            hud_draw_sprite(pixels, width, height, x, layout.banner_y + y_offset, sprite, 255, 0, 0);
        }
        y_offset += step;
        return true;
    };
    if (state.wrong_way && sprites.wrong_way && !blink(*sprites.wrong_way)) return;
    if (state.last_lap_ticks > 0 && sprites.last_lap && !blink(*sprites.last_lap)) return;
    if (state.false_start && sprites.false_start && !blink(*sprites.false_start)) return;
    if (state.cash_ticks > 0 && sprites.cash &&
        !draw_centered(*sprites.cash, state.cash_ticks)) return;
    if (state.armor_up_ticks > 0 && sprites.armor_up &&
        !draw_centered(*sprites.armor_up, state.armor_up_ticks)) return;
    if (state.ammo_up_ticks > 0 && sprites.ammo_up) {
        draw_centered(*sprites.ammo_up, state.ammo_up_ticks);
    }
}

// DAT 226/227 strips skip black. The health and equipment tiles are opaque.
inline void hud_copy_tile(std::vector<std::uint16_t>& pixels,
                          std::size_t width, std::size_t height, const auto& image,
                          std::size_t left, std::size_t top, bool keyed = false) {
    if (pixels.size() < width * height || left >= width || top >= height ||
        image.pixels.size() != static_cast<std::size_t>(image.width) * image.height) return;
    for (std::size_t y = 0; y < image.height && y < height - top; ++y) {
        for (std::size_t x = 0; x < image.width && x < width - left; ++x) {
            const auto color = image.pixels[y * image.width + x];
            if (!keyed || color) pixels[(top + y) * width + left + x] = color;
        }
    }
}

inline void hud_draw_status_strip(std::vector<std::uint16_t>& pixels,
                                  std::size_t width, std::size_t height,
                                  const formats::HudImage& strip,
                                  const RaceHudLayout& layout = {}) {
    hud_copy_tile(pixels, width, height, strip, layout.status_x, layout.status_y, true);
}

[[nodiscard]] inline int hud_health_level(int health, int max_health) noexcept {
    if (max_health <= 0 || health <= 0) return 0;
    const long long frame =
        (static_cast<long long>(health) - 1) * 11 / max_health;
    return static_cast<int>(std::clamp<long long>(frame, 0, 10));
}

// Copies the level's frame of DAT 228 over the health slot, black included
// (FUN_0043dc50 draws it opaque).
inline void hud_draw_status_health(std::vector<std::uint16_t>& pixels,
                                   std::size_t width, std::size_t height,
                                   std::span<const formats::HudImage> frames,
                                   int health, int max_health,
                                   const RaceHudLayout& layout = {}) {
    const auto level = static_cast<std::size_t>(hud_health_level(health, max_health));
    if (level >= frames.size()) return;
    hud_copy_tile(pixels, width, height, frames[level],
                  layout.status_x + (layout.compact ? 162U : 161U),
                  layout.status_y + (layout.compact ? 3U : 2U));
}

// FUN_0043dc50 on the single-player 640x480 status strip. The original
// uses DAT 230 by weapon ID and DAT 229 by displayed count, with machine-gun
// rounds shown in groups of ten and the frame selector wrapping by bank size.
inline void hud_draw_fun_front_equipment(
    std::vector<std::uint16_t>& pixels, std::size_t width, std::size_t height,
    const formats::TextureBank& icons, std::span<const formats::HudImage> amounts,
    const std::array<std::int32_t, 3U>& ids,
    const std::array<std::uint32_t, 3U>& remaining, const RaceHudLayout& layout = {}) {
    if (pixels.size() < width * height || amounts.empty() || icons.frames.empty()) return;
    for (std::size_t slot = 0; slot < ids.size(); ++slot) {
        if (ids[slot] < 0) continue;
        const auto& icon = icons.frames[static_cast<std::size_t>(ids[slot]) % icons.frames.size()];
        const std::uint32_t count = ids[slot] == 0
            ? remaining[slot] / 10U + (remaining[slot] % 10U != 0U ? 1U : 0U)
            : remaining[slot];
        const auto& amount = amounts[count % amounts.size()];
        const auto x = layout.status_x + 2U + slot * 26U;
        hud_copy_tile(pixels, width, height, icon, x, layout.status_y + 2U);
        hud_copy_tile(pixels, width, height, amount, x + 16U, layout.status_y + 2U);
    }
}

// FUN_0043dc50: DAT 231 rear ID frame and DAT 229 remaining-count
// frame on the 640x480 one-player strip; ID -1 suppresses both.
inline void hud_draw_fun_rear_equipment(
    std::vector<std::uint16_t>& pixels, std::size_t width, std::size_t height,
    const formats::TextureBank& icons, std::span<const formats::HudImage> amounts,
    std::int32_t id, std::uint32_t remaining, std::size_t x_origin = 90U,
    const RaceHudLayout& layout = {}) {
    if (id < 0 || pixels.size() < width * height || amounts.empty() || icons.frames.empty()) return;
    const auto& icon = icons.frames[static_cast<std::size_t>(id) % icons.frames.size()];
    const auto& amount = amounts[remaining % amounts.size()];
    const auto x = layout.status_x + x_origin;
    hud_copy_tile(pixels, width, height, icon, x, layout.status_y + 2U);
    hud_copy_tile(pixels, width, height, amount, x + 16U, layout.status_y + 2U);
}

// FUN_0043dc50 selects DAT 232 frame extra ID + 2 at x=120.
inline void hud_draw_fun_extra_equipment(
    std::vector<std::uint16_t>& pixels, std::size_t width, std::size_t height,
    const formats::TextureBank& icons, std::span<const formats::HudImage> amounts,
    std::int32_t id, std::uint32_t remaining, const RaceHudLayout& layout = {}) {
    if (id < 0) return;
    hud_draw_fun_rear_equipment(pixels, width, height, icons, amounts, id + 2, remaining, 120U, layout);
}

// Draws a `mm:ss:cc` timer using the original small digits and colon sprites.
// `centis` is the value converted with the original `ticks * 100 / 120`.
inline void hud_draw_timer(std::vector<std::uint16_t>& pixels, std::size_t width,
                           std::size_t height, long x, long y, int centis,
                           const std::array<std::optional<formats::HudSprite>, 10>& digits,
                           const std::optional<formats::HudSprite>& colon) {
    if (centis < 0) centis = 0;
    const int cc = centis % 100;
    const int ss = (centis / 100) % 60;
    const int mm = centis / 6000;
    const std::array<int, 6U> values{mm / 10, mm % 10, ss / 10, ss % 10, cc / 10, cc % 10};
    long pen = x;
    for (std::size_t i = 0; i < values.size(); ++i) {
        const auto& sprite = digits[static_cast<std::size_t>(values[i])];
        if (sprite) {
            hud_draw_sprite(pixels, width, height, pen, y, *sprite, 255, 255, 255);
        }
        pen += kHudDigitAdvance;
        if (i == 1U || i == 3U) {
            if (colon) {
                hud_draw_sprite(pixels, width, height, pen,
                                y + kHudTimerColonYOffset, *colon, 255, 255, 255);
            }
            pen += kHudColonAdvance;
        }
    }
}

struct TimeTrialHudSprites {
    std::optional<formats::HudSprite> lap_label;      // DAT 218
    std::optional<formats::HudSprite> best_label;     // DAT 242 (BT:)
    std::array<std::optional<formats::HudSprite>, 4U> ordinal_suffixes{}; // DAT 219..222
    std::optional<formats::HudSprite> colon;          // DAT 223
    std::optional<formats::HudSprite> false_start_banner;  // DAT 240 (English)
    std::optional<formats::HudSprite> wrong_way_banner;    // DAT 235 (English)
    std::array<std::optional<formats::HudSprite>, 10U> big_digits{};   // 198..207
    std::array<std::optional<formats::HudSprite>, 10U> small_digits{}; // 208..217
    std::optional<formats::HudImage> status_strip;    // DAT 227
    std::vector<formats::HudImage> health_frames;     // DAT 228
};

struct TimeTrialHudState {
    int lap{};             // displayed lap (laps_started + 1, 0 pre-start)
    int time_centis{};     // running time, ticks * 100 / 120
    int best_centis{};     // best time, 0 when the profile has no record
    int health{};
    int max_health{80};
    long marker_x{};  // course_minimap_marker_pixel
    long marker_y{};
    bool marker_visible{};
    std::array<std::uint8_t, 3> marker_rgb{255, 255, 33};
    bool time_trial_details_visible{true};
    std::optional<std::size_t> ordinal_place;
    std::uint16_t ordinal_color565{};
    bool false_start_banner_visible{};
    bool wrong_way_banner_visible{};
    bool lap_visible{true};
};

inline void draw_time_trial_hud(std::vector<std::uint16_t>& pixels,
                                std::size_t width, std::size_t height,
                                const TimeTrialHudSprites& sprites,
                                const TimeTrialHudState& state,
                                const formats::CourseMinimapMask* minimap,
                                const RaceHudLayout& layout = {}) {
    const auto& digits = layout.compact ? sprites.small_digits : sprites.big_digits;
    if (state.lap_visible && sprites.lap_label) {
        hud_draw_sprite(pixels, width, height, layout.lap_x + kHudLapLabelX, layout.counter_y,
                        *sprites.lap_label, 255, 255, 255);
    }
    const int lap = ((state.lap % 10) + 10) % 10;
    if (state.lap_visible && digits[static_cast<std::size_t>(lap)]) {
        hud_draw_sprite(pixels, width, height, layout.lap_x + kHudLapDigitX, layout.counter_y,
                        *digits[static_cast<std::size_t>(lap)],
                        255, 255, 255);
    }
    if (minimap) {
        // The original minimap mask is drawn with its first row one pixel
        // above the frame origin (the mask's ink starts at row 55; the
        // original outline at row 54). The top row is transparent, so the
        // clipped row loses no ink.
        hud_draw_minimap(pixels, width, height, 0, -1, *minimap);
        if (state.marker_visible) {
            hud_draw_minimap_marker(pixels, width, height, state.marker_x,
                                    state.marker_y, state.marker_rgb);
        }
    }
    if (state.time_trial_details_visible) {
        if (sprites.best_label) {
            hud_draw_sprite(pixels, width, height, kHudBestLabelX, kHudBestLabelY,
                            *sprites.best_label, 255, 255, 255);
        }
        hud_draw_timer(pixels, width, height, kHudTimerX, kHudBestTimeY,
                       state.best_centis, sprites.small_digits, sprites.colon);
        hud_draw_timer(pixels, width, height, kHudTimerX, kHudRunningTimeY,
                       state.time_centis, sprites.small_digits, sprites.colon);
    }
    if (state.false_start_banner_visible && sprites.false_start_banner) {
        // Measured on the dense false-start capture: resource 240 at (256,40),
        // pure red, visible from tick 64 to the end of the 180-tick HUD event.
        hud_draw_sprite(pixels, width, height, 256, 40,
                        *sprites.false_start_banner, 255, 0, 0);
    }
    if (!state.false_start_banner_visible && state.wrong_way_banner_visible &&
        sprites.wrong_way_banner) {
        // Position and colour follow the existing race-message presentation.
        const long x = (static_cast<long>(width) -
                        static_cast<long>(sprites.wrong_way_banner->width)) / 2;
        hud_draw_sprite(pixels, width, height, x, 40,
                        *sprites.wrong_way_banner, 255, 0, 0);
    }
    if (sprites.status_strip) {
        hud_draw_status_strip(pixels, width, height, *sprites.status_strip, layout);
    }
    hud_draw_status_health(pixels, width, height, sprites.health_frames,
                           state.health, state.max_health, layout);
    if (state.ordinal_place) {
        hud_draw_ordinal_rank(pixels, width, height, digits,
                              sprites.ordinal_suffixes, *state.ordinal_place,
                              state.ordinal_color565, layout);
    }
}

} // namespace mcr::render

namespace mcr::render {

// The hidden-vehicle marker is drawn after the vehicle body pass. These two
// local polygons are measured from the original scene dump at course-0 tick
// 1595 and stored in that frame's projected heading.
inline constexpr double hidden_vehicle_arrow_reference_heading = -2.81232344;

// A six-pose course-10 screen-space fit gives this effective correction from
// the native projected-body anchor. It is not a recovered internal 3D pivot;
// applying it leaves the course-0 reference pose unchanged.
inline constexpr double hidden_vehicle_arrow_pivot_x = 0.0;
inline constexpr double hidden_vehicle_arrow_pivot_y = -7.0;

struct HiddenVehicleArrowPoint {
    double x{};
    double y{};
};

// Local vertices reconstructed from the canonical course-0 scene dump at
// tick 1595. Coordinates are relative to the native projected-body anchor
// (312,220); x retains the original 16.16 fraction and y is integer screen
// space. The original submits one four-point quad and one three-point tip.
inline constexpr std::array<HiddenVehicleArrowPoint, 4U>
    kHiddenVehicleArrowBody{{
        {31.33251953125, 15.0},
        {23.553741455078125, 17.0},
        {-1.333465576171875, 9.0},
        {6.4453125, 6.0},
    }};
inline constexpr std::array<HiddenVehicleArrowPoint, 3U>
    kHiddenVehicleArrowTip{{
        {-9.11224365234375, 12.0},
        {-21.553619384765625, -1.0},
        {14.224090576171875, 4.0},
    }};

[[nodiscard]] inline std::array<double, 2U>
hidden_vehicle_arrow_rotation_offset(double projected_heading) noexcept {
    const double angle = projected_heading -
                         hidden_vehicle_arrow_reference_heading;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    return {
        (c - 1.0) * hidden_vehicle_arrow_pivot_x -
            s * hidden_vehicle_arrow_pivot_y,
        s * hidden_vehicle_arrow_pivot_x +
            (c - 1.0) * hidden_vehicle_arrow_pivot_y,
    };
}

[[nodiscard]] inline std::array<double, 2U>
hidden_vehicle_arrow_transform_point(double center_x, double center_y,
                                     double projected_heading,
                                     double local_x, double local_y) noexcept {
    const double angle = projected_heading -
                         hidden_vehicle_arrow_reference_heading;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    const auto offset =
        hidden_vehicle_arrow_rotation_offset(projected_heading);
    return {center_x + offset[0] + local_x * c - local_y * s,
            center_y + offset[1] + local_x * s + local_y * c};
}

[[nodiscard]] constexpr bool hidden_vehicle_arrow_should_draw(
    std::size_t visible_vehicle_spans,
    bool indicator_bounds_visible,
    bool vehicle_destroyed = false) noexcept {
    return !vehicle_destroyed && visible_vehicle_spans == 0U &&
           indicator_bounds_visible;
}

// FUN_004201b0 advances the original compositor opacity once per simulation
// update using the previous render's scene-view flag. The signed sentinel is
// retained because the hidden branch stops decrementing below -1.
[[nodiscard]] constexpr int hidden_vehicle_arrow_next_alpha(
    int alpha, bool previous_view_flag) noexcept {
    if (previous_view_flag) return std::min(alpha + 4, 255);
    return alpha > -1 ? alpha - 8 : alpha;
}

struct HiddenVehicleArrowPose {
    double center_x{};
    double center_y{};
    double heading{};
    bool valid{};
};

inline void hidden_vehicle_arrow_update_pose_cache(
    HiddenVehicleArrowPose& cached_pose, double center_x, double center_y,
    double heading, bool view_flag, int alpha) noexcept {
    if (view_flag) {
        cached_pose = {center_x, center_y, heading, true};
    } else if (alpha <= 0) {
        cached_pose.valid = false;
    }
}

inline constexpr std::uint16_t kHiddenVehicleArrowSourceColor = 0xffe3U;

[[nodiscard]] constexpr bool hidden_vehicle_arrow_anchor_visible(
    int x, int y, int viewport_width, int viewport_height) noexcept {
    return x >= 0 && y >= 0 && x < viewport_width && y < viewport_height;
}

template <std::size_t N, class Put>
inline void rasterize_hidden_vehicle_polygon(
    std::size_t width, std::size_t height, const std::array<std::int32_t, N>& point_x_16,
    const std::array<std::int32_t, N>& point_y, Put put) {
    // FUN_004215c0 calls FUN_00438970 at VA 0x004218b3; that routine calls
    // FUN_00438b40 (RVA 0x38b40) at VA 0x00438994. In the pinned build,
    // FUN_00438b40 computes edge dx/dy with signed IDIV at 0x00438bdd,
    // takes signed 16.16 x integers with SAR at 0x00438e20/0x00438e26, and
    // fills [x_min, x_max) on rows [y_min, y_max). Reproduce that half-open
    // span rule; inclusive right edges add one pixel to each scanline.
    struct Edge {
        std::int32_t first_y{};
        std::int32_t last_y{};
        std::int32_t first_x_16{};
        std::int32_t step_x_16{};
    };
    std::array<Edge, N> edges{};
    std::size_t edge_count = 0U;
    std::int32_t minimum_y = std::numeric_limits<std::int32_t>::max();
    std::int32_t maximum_y = std::numeric_limits<std::int32_t>::min();
    for (std::size_t i = 0U; i < N; ++i) {
        const auto next = (i + 1U) % N;
        const auto first_x = point_x_16[i];
        const auto first_y = point_y[i];
        const auto next_x = point_x_16[next];
        const auto next_y = point_y[next];
        if (first_y == next_y) continue;

        const bool ascending = first_y < next_y;
        const auto edge_first_y = ascending ? first_y : next_y;
        const auto edge_last_y = ascending ? next_y : first_y;
        const auto edge_first_x = ascending ? first_x : next_x;
        const auto edge_last_x = ascending ? next_x : first_x;
        const auto delta_y = edge_last_y - edge_first_y;
        const auto delta_x = edge_last_x - edge_first_x;
        edges[edge_count++] = {
            edge_first_y, edge_last_y, edge_first_x,
            delta_x / delta_y};
        minimum_y = std::min(minimum_y, edge_first_y);
        maximum_y = std::max(maximum_y, edge_last_y);
    }

    const auto fixed_to_floor = [](std::int32_t value) {
        const std::int64_t wide = value;
        if (wide >= 0) return wide / 65536;
        return -((-wide + 65535) / 65536);
    };
    for (std::int32_t y = std::max<std::int32_t>(minimum_y, 0);
         y < maximum_y && static_cast<std::size_t>(y) < height; ++y) {
        std::array<std::int32_t, N> intersections{};
        std::size_t intersection_count = 0U;
        for (std::size_t edge_index = 0U; edge_index < edge_count;
             ++edge_index) {
            const auto& edge = edges[edge_index];
            if (y < edge.first_y || y >= edge.last_y) continue;
            intersections[intersection_count++] =
                edge.first_x_16 + edge.step_x_16 *
                    (y - edge.first_y);
        }
        if (intersection_count < 2U) continue;
        // The arrow polygons have at most four intersections.
        for (std::size_t i = 1U; i < intersection_count; ++i)
            for (std::size_t j = i; j && intersections[j] < intersections[j-1]; --j)
                std::swap(intersections[j], intersections[j-1]);
        for (std::size_t i = 0U; i + 1U < intersection_count; i += 2U) {
            const auto first_x = std::max<std::int64_t>(
                0, fixed_to_floor(intersections[i]));
            const auto last_x = std::min<std::int64_t>(
                static_cast<std::int64_t>(width),
                fixed_to_floor(intersections[i + 1U]));
            for (std::int64_t x = first_x; x < last_x; ++x) {
                put(x, y);
            }
        }
    }
}

inline void hud_draw_hidden_vehicle_arrow(std::vector<std::uint16_t>& pixels,
                                          std::size_t width, std::size_t height,
                                          double cx, double cy,
                                          double projected_heading) {
    const auto draw_polygon = [&](const auto& local_points) {
        using Points = std::remove_cvref_t<decltype(local_points)>;
        std::array<std::int32_t, std::tuple_size_v<Points>> point_x_16{};
        std::array<std::int32_t, std::tuple_size_v<Points>> point_y{};
        for (std::size_t i = 0U; i < local_points.size(); ++i) {
            const auto transformed = hidden_vehicle_arrow_transform_point(
                cx, cy, projected_heading, local_points[i].x,
                local_points[i].y);
            const auto x_fixed = [&](double value) {
                return static_cast<std::int32_t>(
                    std::trunc(value * 65536.0));
            };
            const auto y_integer = [](double value) {
                return static_cast<std::int32_t>(std::trunc(value));
            };
            point_x_16[i] = x_fixed(transformed[0]);
            point_y[i] = y_integer(transformed[1]);
        }
        rasterize_hidden_vehicle_polygon(width, height, point_x_16, point_y,
            [&](auto x, auto y) {
                hud_put(pixels, width, height, x, y, kHiddenVehicleArrowSourceColor);
            });
    };
    draw_polygon(kHiddenVehicleArrowBody);
    draw_polygon(kHiddenVehicleArrowTip);
}

} // namespace mcr::render
