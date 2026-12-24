// A recorded canvas must say everything that its pixels show, so that the
// same screen can be drawn at another size.
#include "mcr/hd/screen.hpp"
#include "mcr/hd/tape.hpp"

#include "mcr/render/frontend_pointer.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace mcr;
using render::FrontendCanvas;
using render::FrontendRect;
using render::FrontendStep;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

std::vector<std::uint16_t> plain(int width, int height, std::uint16_t color) {
    return std::vector<std::uint16_t>(static_cast<std::size_t>(width * height), color);
}

formats::SystemFont test_font() {
    formats::SystemFont font;
    font.line_height = 8;
    font.pixels.assign(15, 15);
    for (auto &glyph : font.glyphs) glyph = {3, 1, 5, 2, 0};
    return font;
}

// Draws the steps in game pixels, as every renderer does at its own size.
void replay(FrontendCanvas &canvas, std::span<const FrontendStep> steps) {
    using Kind = FrontendStep::Kind;
    for (const auto &step : steps) {
        const auto &to = step.to;
        switch (step.kind) {
        case Kind::fill: canvas.fill(to, step.color); break;
        case Kind::shade:
            canvas.darken(to, step.shifts[0], step.shifts[1], step.shifts[2]);
            break;
        case Kind::text: canvas.text(*step.font, step.text, to.x, to.y, step.color); break;
        case Kind::letters:
            canvas.letters({step.coverage, static_cast<std::size_t>(to.width * to.height)},
                           to.width, to.height, to.x, to.y, step.color);
            break;
        case Kind::picture:
            for (int y = 0; y < to.height; ++y)
                for (int x = 0; x < to.width; ++x) {
                    const int u = step.turned ? y * step.from.width / to.height
                                              : x * step.from.width / to.width;
                    const int v = step.turned ? x * step.from.height / to.width
                                              : y * step.from.height / to.height;
                    const auto color =
                        step.pixels[(step.from.y + v) * step.source_width + step.from.x + u];
                    if (!step.keyed || color) canvas.put(to.x + x, to.y + y, color);
                }
            break;
        case Kind::cutout:
        case Kind::pointer: break;
        }
    }
}

struct Art {
    std::vector<std::uint16_t> scene = plain(640, 480, 0x5aa5), button = plain(112, 23, 0x1234),
                               focused = plain(112, 23, 0x2345), pressed = plain(112, 23, 0x3456),
                               frame = plain(200, 20, 0x4567), window = plain(604, 42, 0x5678),
                               track = plain(189, 25, 0x6789), keyed = plain(6, 4, 0);
    formats::SystemFont font = test_font();
    [[nodiscard]] render::FrontendWidgetArt widgets() const {
        return {button, focused, frame, pressed};
    }
};

void draw_all(FrontendCanvas &canvas, const Art &art) {
    canvas.blit(art.scene, 640, 480, 0, 0);
    canvas.window(art.window, 412);
    canvas.fill({20, 100, 30, 9}, 0xf800);
    canvas.strip(art.track, {40, 130, 97, 25});
    canvas.blit_keyed(art.keyed, 6, 4, 90, 200);
    canvas.blit_doubled(art.keyed, 6, 4, 300, 200);
    render::draw_pause_box(canvas, art.widgets(), art.font, 1, 2);
    render::draw_yes_no_box(canvas, art.widgets(), art.font, "Really?", 0);
    canvas.blit(art.button, 112, 23, 600, -7); // cut off by two edges
}

void recording() {
    Art art;
    for (std::size_t i = 0; i < art.keyed.size(); i += 3) art.keyed[i] = 0x07ff;
    FrontendCanvas quiet, noted, again;
    draw_all(quiet, art);
    check(quiet.steps().empty(), "recorded without being asked");
    noted.record(true);
    draw_all(noted, art);
    check(std::ranges::equal(quiet.pixels(), noted.pixels()), "recording changed the pixels");
    replay(again, noted.steps());
    check(std::ranges::equal(quiet.pixels(), std::as_const(again).pixels()),
          "the steps do not show what the pixels show");

    const auto copy = noted;
    check(copy.steps().size() == noted.steps().size() && copy.recording(), "a copy lost its steps");
    noted.blit(art.scene, 640, 480, 0, 0);
    check(noted.steps().size() == 1U, "kept steps below a full picture");
    noted.blit_keyed(art.scene, 640, 480, 0, 0);
    check(noted.steps().size() == 2U, "dropped the steps below a picture with holes");
    noted.record(true);
    check(noted.steps().empty(), "a new recording starts empty");
}

void sources() {
    Art art;
    auto items = plain(64, 3 * 48, 0x1111);
    const auto unknown = plain(4, 2, 0x0ff0);
    const std::vector<std::uint8_t> letters(6, 8);
    hd::MenuArt known;
    known.add(art.scene, 640, 480, {140, 0});
    known.add(items, 64, 48, {158, 0});
    known.add(letters, {155, 0});
    known.preview = {art.frame.data(), {103, 0}, {52, 0}, 0.5F, true};
    known.backdrop = art.button.data();

    FrontendCanvas canvas;
    canvas.record(true);
    canvas.blit(art.scene, 640, 480, 0, 0);
    canvas.blit(std::span(items).subspan(2 * 64 * 48), 64, 48, 10, 20);
    canvas.blit(std::span(items).subspan(64 * 48 + 64 * 24), 64, 12, 5, 6);
    canvas.blit(unknown, 4, 2, 1, 1);
    canvas.letters(letters, 3, 2, 7, 8, 0xffff);
    canvas.blit(art.frame, 200, 20, 30, 40);
    canvas.cutout({}, 0, 0, {412, 248, 171, 93});
    canvas.blit(art.button, 112, 23, 0, 0);
    canvas.tint({1, 2, 3, 4});
    const auto steps = known.tape(canvas.steps()).steps;
    using Kind = hd::Tape::Kind;
    using Tag = hd::MenuArt::Tag;
    check(steps.size() == 10U, "a step for every picture, two for a preview");
    check(steps[0].art == formats::ArtId{140, 0} && !steps[0].part, "a whole scene");
    check(steps[0].opaque && steps[1].opaque && steps[2].opaque && steps[3].opaque &&
              !steps[4].opaque,
          "copied pictures cover what is below, letters do not");
    check(steps[1].art == formats::ArtId{158, 2} && !steps[1].part && steps[1].x == 10,
          "the third frame of a bank");
    check(steps[2].art == formats::ArtId{158, 1} && steps[2].part && steps[2].source[1] == 0.5 &&
              steps[2].source[3] == 0.25,
          "a part of the second frame");
    check(!steps[3].art && steps[3].pixels && steps[3].pixels->data == unknown,
          "unknown pixels are kept");
    check(steps[4].art == formats::ArtId{155, 0} && steps[4].color[0] == 1.0F, "letters");
    check(steps[5].art == formats::ArtId{103, 0} && steps[6].kind == Kind::route &&
              steps[6].art == formats::ArtId{52, 0} && steps[6].color[0] == 0.5F &&
              steps[6].color[1] == 1.0F && steps[5].scale == 1 && steps[6].scale == 1,
          "a course preview");
    check(steps[7].kind == Kind::custom && steps[7].tag == Tag::rendered_object &&
              steps[7].width == 171,
          "a rendered car");
    check(steps[8].kind == Kind::custom && steps[8].tag == Tag::behind, "the race behind a panel");
    check(steps[9].kind == Kind::modulate && steps[9].color[0] == 0.25F &&
              steps[9].color[1] == 0.125F && steps[9].color[2] == 0.5F,
          "a tinted panel");

    // A smaller map on a ground that is not from the archive.
    const auto ground = std::make_shared<const hd::Tape::Pixels>(hd::Tape::Pixels{128, 1, {}});
    known.preview = {art.frame.data(), {}, {52, 0}, 0.5F, true, ground, {0.5F, 0.25F}};
    FrontendCanvas small;
    small.record(true);
    small.blit(art.frame, 128, 1, 30, 40);
    const auto own = known.tape(small.steps()).steps;
    check(own.size() == 2U && !own[0].art && own[0].pixels == ground && own[0].opaque &&
              own[1].kind == Kind::route && !own[1].pixels && own[1].scale == 0.5 &&
              own[1].add[0] == 0.5F && own[1].add[1] == 0.25F,
          "a smaller course map on its own ground");
}

void places() {
    using render::Extent;
    using render::ScalePolicy;
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
    for (const Extent output : {Extent{640, 480}, Extent{1920, 1080}, Extent{1920, 1200},
                                Extent{2560, 1080}, Extent{3840, 1080}, Extent{1080, 1920},
                                Extent{1366, 768}, Extent{3, 2}})
        for (const bool wide : {false, true})
            for (const bool whole : {false, true}) {
                const auto screen = hd::place_screen(output, wide, whole, ScalePolicy::fit);
                const auto &at = screen.at;
                check(screen.width >= 640 && screen.width <= hd::widest_screen &&
                          (wide || screen.width == 640),
                      "the width of a picture");
                check(at.x >= 0 && at.y >= 0 && at.x + at.width <= output.width &&
                          at.y + at.height <= output.height,
                      "a picture outside its window");
                // Equal scale in both directions, but for rounding.
                check(std::abs(at.width - screen.width * at.height / 480.0) <=
                          1.0 + screen.width / 480.0,
                      "a stretched picture");
            }
    const auto full = hd::place_screen({1920, 1080}, true, false, ScalePolicy::fit);
    check(near(full.width, 480.0 * 16 / 9) && full.at.x == 0 && full.at.width == 1920 &&
              full.at.height == 1080,
          "16:9 is filled");
    const auto middle = hd::middle_of(full);
    check(middle.x == 240 && middle.width == 1440 && middle.height == 1080, "the original part");
    const auto classic = hd::place_screen({1920, 1080}, false, false, ScalePolicy::fit);
    check(classic.at.x == 240 && classic.at.width == 1440, "4:3 without widescreen");
    const auto original = hd::place_screen({640, 480}, true, true, ScalePolicy::fit);
    check(original.width == 640 && original.at.width == 640 && original.at.height == 480,
          "nothing to add at 640x480");
}

void hud() {
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-5; };
    hd::HudTape tape;
    tape.width = 840;
    using render::HudPlace;
    const auto shift = [&](HudPlace place) {
        hud_place(tape, place);
        return tape.shift();
    };
    check(shift(HudPlace::left) == 0 && shift(HudPlace::right) == 200 &&
              shift(HudPlace::center) == 100 && shift(HudPlace::map) == 0,
          "one player's HUD");
    tape.view = {320, 240, 320, 220, 0, 220, 3, 4};
    check(shift(HudPlace::center) == 150 && shift(HudPlace::strip) == 100 &&
              shift(HudPlace::map) == 100,
          "the HUD of the last of four players");
    tape.steps.clear();
    formats::HudImage tile;
    tile.width = 50, tile.height = 7;
    tile.art = {228, 3};
    hd::hud_copy_tile(tape, 640, 480, tile, 161, 462);
    check(tape.steps.size() == 1U && tape.steps[0].opaque && tape.steps[0].art == tile.art,
          "black pixels of an opaque tile cover what is below");
    hd::hud_copy_tile(tape, 640, 480, tile, 161, 462, true);
    check(tape.steps.size() == 2U && !tape.steps[1].opaque, "black pixels of a keyed tile are clear");

    // A sprite put together from slices of others draws those.
    tape.steps.clear();
    tape.view = {0, 0, 640, 460, 20, 460, 0, 1};
    hud_place(tape, HudPlace::center);
    formats::HudSprite line;
    line.width = 60, line.height = 24;
    line.slices = {{{240, 0}, 31, 3, 7, 21, 5, -1, 1.0F / 3}, {{247, 0}, 47, 0, 27, 24, 9, 0, 1.0F / 3}};
    hd::hud_draw_sprite(tape, 640, 480, 200, 40, line, 255, 0, 0);
    check(tape.steps.size() == 2U && tape.steps[1].art == formats::ArtId{247, 0}, "a step for every slice");
    const auto &slice = tape.steps[0];
    check(near(slice.x, 100 + 200 + 31 - 1 + 5) && slice.y == 42 && slice.width == 7 && slice.height == 21 &&
              near(slice.lean, 7) && near(slice.source[0], 30) && slice.source[1] == 3 &&
              slice.color[0] == 1.0F && slice.color[1] == 0.0F,
          "the place of a slice");
}

} // namespace

int main() {
    try {
        recording();
        sources();
        places();
        hud();
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
