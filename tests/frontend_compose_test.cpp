// Headless regressions for the composed frontend: placement and widget rules
// recovered from the pinned executable and its English captures. Uses no game
// data; the font has empty glyphs with fixed advances.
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
