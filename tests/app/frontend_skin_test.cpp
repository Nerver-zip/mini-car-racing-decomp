#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/frontend_skin.hpp"
#include "mcr/render/frontend_course_preview.hpp"

#include <array>

#include <cstdlib>
#include <iostream>

namespace {
constexpr bool championship_table() {
    using namespace mcr::render;
    using mcr::simulation::championship_course;
    // Independent landscape column of the 0x46cbb8 triples (one pass).
    constexpr std::array<unsigned, 40> landscape{
        103,106,106,103,106, 105,103,106,108,105, 106,108,106,104,103, 104,103,104,108,108,
        106,104,103,104,105, 104,104,105,103,103, 105,104,104,106,108, 107,107,107,107,107};
    for (std::size_t course = 0; course < landscape.size(); ++course) {
        for (const auto race : {course % 5, course % 5 + 5}) {
            const auto preview = frontend_championship_preview(course / 5, race);
            if (championship_course(course / 5, race) != course ||
                preview >= frontend_all_previews ||
                frontend_course_sprite_id(preview) != course + 52 ||
                frontend_course_background_id(preview) != landscape[course])
                return false;
        }
    }
    return !championship_course(8, 0) && !championship_course(0, 10) &&
           frontend_championship_preview(7, 10) == frontend_all_previews &&
           frontend_course_sprite_id(35) == 92 && frontend_course_sprite_id(45) == 102;
}
static_assert(championship_table());
} // namespace

int main() {
    using mcr::render::frontend_argb8888;
    // Paired Championship results. Replicating the top bits turns
    // 0xCECECE into 0xCECFCE, changing zeroes in the last two rows.
    static_assert(frontend_argb8888(0xce79) == 0xffcecece);
    static_assert(frontend_argb8888(0x38ef) == 0xff3a1c7b);
    for (unsigned word = 0; word <= 0xffffU; ++word) {
        const auto rgb = frontend_argb8888(static_cast<std::uint16_t>(word));
        if ((rgb >> 24U) != 255U ||
            (((rgb >> 8U) & 0xf800U) | ((rgb >> 5U) & 0x07e0U) |
             ((rgb >> 3U) & 0x001fU)) != word)
            return EXIT_FAILURE;
    }
    using mcr::render::frontend_button_source_x;
    using mcr::render::frontend_checkbox_tint_rgb565;
    using mcr::render::frontend_list_frame_source_index;
    using mcr::render::frontend_glyph_blend_rgb565;
    using mcr::render::frontend_slider_source_x;
    // Double-precision truncation skips i=31 and i=62 at width 112.
    if (frontend_button_source_x(36, 112) != 35 ||
        frontend_button_source_x(37, 112) != 37 ||
        frontend_button_source_x(67, 112) != 66) {
        std::cerr << "button stretch precision mismatch\n";
        return EXIT_FAILURE;
    }
    using mcr::render::frontend_panel_tint_rgb565;
    const std::array<std::byte, 10> sprite_bytes{std::byte{1}, std::byte{0},
        std::byte{1}, std::byte{0}, std::byte{1}, std::byte{0},
        std::byte{0}, std::byte{0}, std::byte{128}, std::byte{52}};
    auto sprite = mcr::render::decode_frontend_course_sprite(sprite_bytes);
    std::vector<std::uint16_t> frame(256U * 128U, 0U);
    if (sprite) mcr::render::overlay_frontend_course_sprite(frame, *sprite, 52U, true);
    const bool ok = sprite && frame[63U * 256U + 127U] == 0x423bU &&
        !mcr::render::decode_frontend_course_sprite(std::span(sprite_bytes).first(9)) &&
        mcr::render::frontend_course_pixel_rgb565(0x1234U, 0xffffU, 0) == 0x1234U &&
        mcr::render::frontend_course_pixel_rgb565(0x1234U, 0xffffU, 128) == 0xffffU &&
        frontend_list_frame_source_index(0, 0, 158, 187) == 0 &&
        frontend_list_frame_source_index(157, 0, 158, 187) == 199 &&
        frontend_list_frame_source_index(0, 186, 158, 187) == 1800 &&
        frontend_list_frame_source_index(5, 5, 158, 187) == -1 &&
        frontend_list_frame_source_index(0, 5, 158, 187) == 2000 &&
        frontend_list_frame_source_index(153, 5, 158, 187) == 3000 &&
        frontend_checkbox_tint_rgb565(0xffffU, false) == 0x39e7U &&
        frontend_checkbox_tint_rgb565(0xffffU, true) == 0x7fefU &&
        frontend_checkbox_tint_rgb565(0U, true) == 0U &&
        frontend_slider_source_x(0, 48) == -1 &&
        frontend_slider_source_x(23, 168) == 23 &&
        frontend_slider_source_x(24, 168) == 24 &&
        frontend_slider_source_x(143, 168) == 163 &&
        frontend_slider_source_x(144, 168) == 165 &&
        frontend_slider_source_x(167, 168) == 188 &&
        frontend_slider_source_x(168, 168) == -1 &&
        frontend_button_source_x(-1, 150) == -1 &&
        frontend_button_source_x(0, 9) == -1 &&
        frontend_button_source_x(0, 150) == 0 &&
        frontend_button_source_x(4, 150) == 4 &&
        frontend_button_source_x(5, 150) == 5 &&
        frontend_button_source_x(144, 150) == 106 &&
        frontend_button_source_x(145, 150) == 107 &&
        frontend_button_source_x(149, 150) == 111 &&
        frontend_button_source_x(150, 150) == -1 &&
        frontend_glyph_blend_rgb565(0x1234U, 0xffffU, 0) == 0x1234U &&
        frontend_glyph_blend_rgb565(0x1234U, 0xffffU, 15) == 0xffffU &&
        frontend_glyph_blend_rgb565(0x0000U, 0xffffU, 5) == 0x52aaU &&
        frontend_panel_tint_rgb565(0xffffU) == 0x38efU &&
        mcr::render::frontend_championship_preview(6U) == 30U &&
        mcr::render::frontend_course_sprite_id(
            mcr::render::frontend_championship_preview(7U)) == 87U &&
        mcr::render::frontend_course_background_id(
            mcr::render::frontend_championship_preview(7U)) == 107U &&
        mcr::render::frontend_course_background_id(45U) == 106U;
    if (!ok) std::cerr << "frontend skin regression failed\n";
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
