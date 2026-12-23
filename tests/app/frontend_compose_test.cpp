// Headless regressions for the composed frontend: placement and widget rules
// recovered from the pinned executable and its English captures. Uses no game
// data; the font has empty glyphs with fixed advances.
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"

#include <cstdlib>
#include <iostream>
#include <span>
#include <string_view>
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

    // Key names of the original's table, by SDL scancode.
    CHECK(app::frontend_binding_key_name(0x52U) == "UP");
    CHECK(app::frontend_binding_key_name(0x39U) == "CAPS");
    CHECK(app::frontend_binding_key_name(0x04U) == "A");
    CHECK(app::frontend_binding_key_name(0x1eU) == "1");
    CHECK(app::frontend_binding_key_name(0x59U) == "Pad 1");
    CHECK(app::frontend_binding_key_name(0x28U) == "Enter");
    CHECK(app::frontend_binding_key_name(0x3aU) == "???");  // F1: no entry.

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
        CHECK(pointer->width == 2);
        // The visible rectangle excludes the last row and column. The
        // ordinary path samples the destination, the clipped one column 0.
        canvas.put(0, 478, 0xf800U);
        canvas.put(638, 478, 0x07e0U);
        render::draw_frontend_pointer(canvas, *pointer, 637, 478, 0);
        CHECK(canvas.at(638, 478) == ((63U * 3U / 7U) << 5U | (31U * 4U / 7U)));
        canvas.put(639, 478, 0x1234U);
        render::draw_frontend_pointer(canvas, *pointer, 638, 478, 0);
        CHECK(canvas.at(638, 478) == 0xf800U && canvas.at(639, 478) == 0x1234U);
        render::draw_frontend_pointer(canvas, *pointer, 5, 479, 0);
        CHECK(canvas.at(5, 479) == 0U && canvas.at(6, 479) == 0U);
        // A three-column sprite ending exactly at 640 still blends the
        // translucent pixel at x=638 against the first pixel of the row.
        auto wider = *pointer;
        wider.width = 3;
        canvas.put(638, 478, 0x07e0U);
        render::draw_frontend_pointer(canvas, wider, 637, 478, 0);
        CHECK(canvas.at(638, 478) == ((31U * 3U / 7U) << 11U | (31U * 4U / 7U)));
        blob.pop_back();
        CHECK(!render::decode_frontend_pointer(blob));
    }

    // Held buttons of every kind (FRONTEND-BUTTON-PRESS): ordinary buttons,
    // arrows and special buttons recess, radio buttons and tabs do not.
    {
        const auto plain = [](std::size_t size, std::uint16_t color) {
            return std::vector<std::uint16_t>(size, color);
        };
        const auto scene = plain(640U * 480U, 0xf800U);
        const auto resting = plain(112U * 23U, 1U), held = plain(112U * 23U, 2U),
                   focused = plain(112U * 23U, 3U), tab = plain(112U * 23U, 4U),
                   chosen_tab = plain(112U * 23U, 5U), special = plain(57U * 31U, 6U),
                   special_held = plain(57U * 31U, 7U);
        const formats::SystemFont font;
        app::FrontendComposeAssets assets;
        assets.scene = scene;
        assets.font = &font;
        assets.widgets = {resting, focused, {}, held};
        assets.special = special;
        assets.special_selected = special_held;
        assets.tab = tab;
        assets.tab_selected = chosen_tab;
        using Kind = app::FrontendWidgetKind;
        struct Case {
            Kind kind;
            std::uint16_t normal, under_pointer, pressed;
        };
        for (const auto &one : {Case{Kind::button, 1U, 3U, 2U}, Case{Kind::radio, 1U, 3U, 3U},
                                Case{Kind::arrow, 6U, 6U, 7U}, Case{Kind::special, 6U, 6U, 7U},
                                Case{Kind::special_small, 6U, 6U, 7U}, Case{Kind::tab, 4U, 4U, 4U}}) {
            const auto shown = [&](bool under_pointer, bool pressed) {
                app::FrontendNavigationState state;
                app::FrontendWidget widget;
                widget.kind = one.kind;
                widget.rect = {200, 300, 112, 23};
                widget.focused = under_pointer;
                widget.pressed = pressed;
                render::FrontendCanvas canvas;
                app::compose_frontend_screen(canvas, assets, state, std::span(&widget, 1U));
                return canvas.at(202, 302);
            };
            CHECK(shown(false, false) == one.normal);
            CHECK(shown(true, false) == one.under_pointer);
            CHECK(shown(true, true) == one.pressed);
        }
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

    // A sliding panel leaves out static-class labels (instructions
    // 0x4294b0: they are not drawn into the travelling span list).
    {
        formats::SystemFont solid;
        for (const char c : std::string_view(
                 "LocalPlayersNetworkConnectionDriversChoosedriver:'s name"))
        {
            auto& glyph = solid.glyphs[static_cast<unsigned char>(c)];
            glyph.width = 1U;
            glyph.height = 1U;
        }
        solid.pixels = {15U};
        app::FrontendComposeAssets assets;
        const std::vector<std::uint16_t> black(640U * 480U, 0U);
        assets.scene = black;
        assets.font = &solid;
        const auto lit = [](const render::FrontendCanvas& canvas, int top,
                            int bottom) {
            int count = 0;
            for (int y = top; y < bottom; ++y)
                for (int x = 7; x < 157; ++x)
                    if (canvas.at(x, y) != 0U) ++count;
            return count;
        };
        struct Label {
            app::FrontendScreen screen;
            int top, bottom;
        };
        for (const auto label :
             {Label{app::FrontendScreen::multiplayer_entry, 86, 104},
              Label{app::FrontendScreen::drivers, 89, 108},
              Label{app::FrontendScreen::driver_picker, 97, 116},
              Label{app::FrontendScreen::driver_name_editor, 96, 121}}) {
            app::FrontendNavigationState state;
            state.screen = label.screen;
            render::FrontendCanvas shown;
            render::FrontendCanvas arriving;
            app::compose_frontend_screen(shown, assets, state, {});
            app::compose_frontend_slide_panel(arriving, assets, state, {});
            CHECK(lit(shown, label.top, label.bottom) > 0);
            CHECK(lit(arriving, label.top, label.bottom) == 0);
        }
        // Observed: neither combo values nor driver rows travel.
        app::FrontendNavigationState state;
        state.driver_names[0] = "I";
        for (const auto screen : {app::FrontendScreen::drivers,
                                  app::FrontendScreen::driver_picker,
                                  app::FrontendScreen::multiplayer_entry}) {
            state.screen = screen;
            render::FrontendCanvas arriving;
            app::compose_frontend_slide_panel(arriving, assets, state, {});
            CHECK(lit(arriving, 112, 142) == 0);
        }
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

    // Moon keeps the participant-zero rank in each local driver's menu.
    {
        formats::SystemFont rank_font;
        rank_font.line_height = 1U;
        for (const char digit : std::string_view("123")) {
            auto& glyph = rank_font.glyphs[static_cast<unsigned char>(digit)];
            glyph.width = 2U;
            glyph.height = 1U;
            glyph.data_offset = static_cast<unsigned>(digit - '1');
        }
        rank_font.pixels = {15U, 0U, 15U, 15U};
        app::FrontendComposeAssets menu_assets;
        menu_assets.font = &rank_font;
        app::FrontendNavigationState menu;
        menu.screen = app::FrontendScreen::championship_menu;
        menu.split_championship = true;
        menu.championship_league = 7;
        menu.championship_race = 1;
        menu.championship_menu_rank = 3;
        menu.championship_rank = {1, 2, 3, 4};
        render::FrontendCanvas expected;
        expected.label(rank_font, "3/2. race", {168, 154, 96, 18});
        for (std::uint8_t seat = 0U; seat < 2U; ++seat) {
            menu.local_turn = seat;
            render::FrontendCanvas actual;
            app::compose_frontend_screen(actual, menu_assets, menu, {});
            bool matches = true;
            for (int y = 154; y < 174; ++y)
                for (int x = 168; x < 264; ++x)
                    matches &= actual.at(x, y) == expected.at(x, y);
            CHECK(matches);
        }
    }

    // Deathmatch results draw one row per participant (rank, name, kills, total).
    // A solo result must draw only the first row band; the header and the
    // second band stay identical to an empty result.
    {
        formats::SystemFont glyphs;
        for (const char c : std::string_view(
                 "0123456789.-ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")) {
            auto& glyph = glyphs.glyphs[static_cast<unsigned char>(c)];
            glyph.width = 1U;
            glyph.height = 1U;
        }
        glyphs.pixels = {15U};
        app::FrontendComposeAssets results_assets;
        const std::vector<std::uint16_t> black(640U * 480U, 0U);
        results_assets.scene = black;
        results_assets.font = &glyphs;
        const auto band_differs = [](const render::FrontendCanvas& a,
                                     const render::FrontendCanvas& b, int top) {
            for (int y = top; y < top + 12; ++y)
                for (int x = 27; x < 620; ++x)
                    if (a.at(x, y) != b.at(x, y)) return true;
            return false;
        };
        const auto compose = [&](const std::vector<app::PostRaceRow> &rows,
                                 bool deathmatch = true) {
            app::FrontendNavigationState results;
            results.screen = app::FrontendScreen::race_results;
            results.post_race.fun_result = true;
            results.post_race.fun_deathmatch_result = deathmatch;
            results.post_race.rows = rows;
            render::FrontendCanvas canvas;
            app::compose_frontend_screen(canvas, results_assets, results, {});
            return canvas;
        };
        app::PostRaceRow self_row;
        self_row.name = "PLAYER";
        self_row.rank = 1;
        self_row.kills = 0;
        self_row.total = 0;
        app::PostRaceRow cpu_row;
        cpu_row.name = "CPU";
        cpu_row.rank = 2;
        cpu_row.kills = 0;
        cpu_row.total = 0;
        // Rating uses the small bank in participant paint order. The
        // setup screen swaps frames 1 and 3 in a different image set.
        std::array<std::uint16_t, 256> icon{};
        icon.fill(0x58ddU);
        icon.back() = 0x3286U;
        results_assets.rating_emblems[1] = icon;
        cpu_row.emblem = 1;
        cpu_row.points = 600;
        glyphs.glyphs[' '].spacing = 1U;
        app::FrontendNavigationState rating;
        rating.screen = app::FrontendScreen::overall_rating;
        rating.post_race.versus_result = true;
        rating.post_race.rows = {self_row, cpu_row};
        render::FrontendCanvas rating_canvas;
        app::compose_frontend_screen(rating_canvas, results_assets, rating, {});
        CHECK(rating_canvas.at(162, 169) == icon.front());
        CHECK(rating_canvas.at(177, 184) == icon.back());
        CHECK(rating_canvas.at(162, 144) != icon.front());
        // Four leading spaces move "600" two pixels right of direct centering.
        CHECK(rating_canvas.at(495, 177) == 0U);
        CHECK(rating_canvas.at(499, 177) != 0U);
        const auto empty = compose({});
        const auto solo = compose({self_row});
        CHECK(band_differs(solo, empty, 178));
        CHECK(!band_differs(solo, empty, 198));
        const auto duel = compose({self_row, cpu_row});
        CHECK(band_differs(duel, empty, 198));
        CHECK(band_differs(duel, solo, 198));
        CHECK(band_differs(duel, solo, 178)); // Additional victim column.
        CHECK(band_differs(duel, solo, 148));
        // Two flag-mode rows. The player and points centers are 338 and 438.
        const auto flag = compose({self_row, cpu_row}, false);
        CHECK(flag.at(332, 184) == 0U);
        CHECK(flag.at(333, 184) != 0U);
        CHECK(flag.at(435, 184) != 0U);
        CHECK(flag.at(434, 204) != 0U);

        // "Accidents" is measured with 8-pixel advances, then drawn
        // in the small font. It overlaps its neighbors at both edges.
        auto large = glyphs;
        for (auto& glyph : large.glyphs) glyph.spacing = 7;
        const std::vector<std::uint16_t> background(640U * 480U, 0xffffU);
        results_assets.scene = background;
        results_assets.font = &large;
        results_assets.small_font = &glyphs;
        rating.screen = app::FrontendScreen::race_results;
        app::compose_frontend_screen(rating_canvas, results_assets, rating, {});
        CHECK(rating_canvas.at(247, 148) < rating_canvas.at(246, 148));
        CHECK(rating_canvas.at(323, 148) < rating_canvas.at(324, 148));
        CHECK(rating_canvas.at(530, 148) == rating_canvas.at(500, 148));
        const auto headers = compose({self_row, cpu_row});
        CHECK(headers.at(400, 148) == headers.at(170, 148));
        CHECK(headers.at(400, 148) < headers.at(620, 148));
    }

    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
