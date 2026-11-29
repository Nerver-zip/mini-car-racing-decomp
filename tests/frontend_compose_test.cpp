// Headless regressions for the composed frontend: placement and widget rules
// recovered from the pinned executable and its English captures. Uses no game
// data; the font has empty glyphs with fixed advances.
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"

#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
int failures = 0;
#define CHECK(condition)                                               \
    do {                                                               \
        if (!(condition)) {                                            \
            std::cerr << "line " << __LINE__ << ": " #condition "\n"; \
            ++failures;                                                \
        }                                                              \
    } while (false)
}  // namespace

int main() {
    using namespace mcr;

    // Pointer sprite: one frame, 2x1, an opaque pixel then a 4/7 blend.
    {
        std::vector<std::byte> blob;
        const auto word = [&](std::uint32_t value) {
            for (int i = 0; i < 4; ++i)
                blob.push_back(static_cast<std::byte>(value >> (8 * i)));
        };
        for (const std::uint32_t value : {1U, 2U, 1U, 0U, 0U, 10U, 0U})
            word(value);
        for (const int value : {2, 0xe0, 0x00, 0xf8, 0x81, 0x1f, 0x00})
            blob.push_back(static_cast<std::byte>(value));
        const auto pointer = render::decode_frontend_pointer(blob);
        CHECK(pointer && pointer->frames.size() == 1U);
        render::FrontendCanvas canvas;
        render::draw_frontend_pointer(canvas, *pointer, 5, 5, 3U);
        CHECK(canvas.at(5, 5) == 0xf800U && canvas.at(6, 5) == (31U * 4U / 7U));
        blob.pop_back();
        CHECK(!render::decode_frontend_pointer(blob));
    }

    // Panel slide-in: nothing at step 0, half the strip and half-offset
    // controls at step 5, the finished controls at step 10.
    {
        const std::vector<std::uint16_t> back(640U * 480U, 0xffffU);
        render::FrontendCanvas done;
        done.blit(back, 640, 480, 0, 0);
        done.tint({0, 86, 186, 347});
        done.put(150, 200, 0x1111U);
        render::FrontendCanvas frame;
        app::compose_frontend_slide_frame(frame, done, back, 200, 0);
        CHECK(frame.at(0, 200) == 0xffffU && frame.at(150, 200) == 0xffffU);
        app::compose_frontend_slide_frame(frame, done, back, 200, 5);
        CHECK(frame.at(50, 200) == 0x1111U);
        // A 200-pixel window travels 199: step 5 stops at column 99.
        CHECK(frame.at(98, 200) == render::frontend_panel_tint_rgb565(0xffffU));
        CHECK(frame.at(99, 200) == 0xffffU);
        app::compose_frontend_slide_frame(frame, done, back, 200, 10);
        CHECK(frame.at(150, 200) == 0x1111U);
        CHECK(app::frontend_panel_width(app::FrontendScreen::main_menu) == 185);
        CHECK(app::frontend_panel_width(app::FrontendScreen::about) == 0);
    }

    // A held button shows its pressed art with the caption one pixel
    // down-right, over the focused art; otherwise focus art is used.
    {
        const std::vector<std::uint16_t> normal(112U * 23U, 1U);
        const std::vector<std::uint16_t> focused(112U * 23U, 2U);
        const std::vector<std::uint16_t> pressed(112U * 23U, 3U);
        const render::FrontendWidgetArt art{normal, focused, {}, pressed};
        const formats::SystemFont glyphless;
        render::FrontendCanvas canvas;
        canvas.button(art, glyphless, "", 10, 10, 112, false);
        CHECK(canvas.at(20, 20) == 1U);
        canvas.button(art, glyphless, "", 10, 10, 112, true);
        CHECK(canvas.at(20, 20) == 2U);
        canvas.button(art, glyphless, "", 10, 10, 112, true, true);
        CHECK(canvas.at(20, 20) == 3U);
    }

    // The 308x250 panel repeats sample 114 where 138 / 240 * 200 rounds down.
    CHECK(render::frontend_list_frame_source_index(0, 143, 308, 250) ==
          10 * 200 + 114);

    // Vehicle gauges (FUN_00440080) for the Micro, as captured: filled widths
    // 50, 52, 66 and 84 of 84 pixels.
    const std::vector<std::uint16_t> scene(640U * 480U, 0x1234U);
    formats::SystemFont font;
    app::FrontendComposeAssets assets;
    assets.scene = scene;
    assets.font = &font;
    app::FrontendNavigationState state;
    state.screen = app::FrontendScreen::vehicle_selector;
    render::FrontendCanvas canvas;
    app::compose_frontend_screen(canvas, assets, state, {});
    const auto filled = [&](int y) {
        int width = 0;
        while (width < 84 && canvas.at(140 + width, y) != 0U) ++width;
        return width;
    };
    CHECK(filled(332) == 50);
    CHECK(filled(356) == 52);
    CHECK(filled(380) == 66);
    CHECK(filled(404) == 84);
    CHECK(canvas.at(140, 332) == 0xf800U);  // minimum armor is pure red
    CHECK(canvas.at(140, 404) == 0x07e0U);  // maximum is pure green

    // Over-long captions move two further pixels left, rounding down.
    font.glyphs['a'].width = 1U;
    font.glyphs['a'].height = 1U;
    font.pixels = {15U};
    render::FrontendCanvas text;
    text.centered_text(font, "aaaa", {100, 10, 1, 0}, 0xffffU);
    CHECK(text.at(94, 10) == 0xffffU && text.at(93, 10) == 0U);
    text.centered_text(font, "aa", {200, 20, 7, 0}, 0xffffU);
    CHECK(text.at(200, 20) == 0xffffU && text.at(199, 20) == 0U);

    CHECK(app::frontend_vehicle_prices[1] == 10000);
    CHECK(app::frontend_vehicle_front_mounts[2] == 2U);
    for (const auto& vehicle : app::frontend_vehicle_equipment)
        for (const auto category : vehicle) CHECK(category.size() == 9U);

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
