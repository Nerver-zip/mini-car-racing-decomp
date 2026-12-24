#include "mcr/hd/art_store.hpp"
#include "mcr/hd/tape.hpp"
#include "mcr/hd/tape_player.hpp"
#include "mcr/render/native_gl_config.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Art files keep black as clear. Menus draw the same pictures opaque or keyed,
// and only the keyed ones may show what is below their black pixels. The frame
// of a held 57x31 button (DAT 121) is black, and its resting picture is below.
namespace {

namespace hd = mcr::hd;
using mcr::render::FrontendCanvas;

constexpr int width = 57, height = 31;
constexpr std::size_t held = 121; // in the catalogue a picture with clear black
constexpr std::uint16_t red = 0xf800;

void check(bool condition, const std::string &what) {
    if (!condition) throw std::runtime_error(what);
}

// No red, so that any red inside it comes from below. The black frame is as
// wide as the one of the held button, and black pixels are inside as well.
std::vector<std::uint16_t> button() {
    std::vector<std::uint16_t> result(static_cast<std::size_t>(width * height));
    for (int y = 4; y < height - 4; ++y)
        for (int x = 5; x < width - 5; ++x)
            if ((x + y) % 7) result[static_cast<std::size_t>(y * width + x)] = 0x03ef;
    return result;
}

std::vector<std::byte> archive_entry(const std::vector<std::uint16_t> &pixels) {
    std::vector<std::byte> result(20);
    result[4] = std::byte{width}, result[8] = std::byte{height};
    for (const unsigned pixel : pixels)
        result.push_back(static_cast<std::byte>(pixel & 255U)),
            result.push_back(static_cast<std::byte>(pixel >> 8U));
    return result;
}

// Twice the size, clear where the original is black, as the art maker writes it.
void write_enhanced(const std::filesystem::path &cache, const std::vector<std::byte> &entry,
                    const std::vector<std::uint16_t> &pixels) {
    hd::ArtPicture picture{hd::PixelFormat::rgba8, 2U * width, 2U * height, 1U, {}};
    for (int y = 0; y < 2 * height; ++y)
        for (int x = 0; x < 2 * width; ++x) {
            const auto pixel = pixels[static_cast<std::size_t>(y / 2 * width + x / 2)];
            const auto argb = mcr::render::frontend_argb8888(pixel);
            for (const auto shift : {16U, 8U, 0U})
                picture.bytes.push_back(static_cast<std::byte>(argb >> shift & 255U));
            picture.bytes.push_back(pixel ? std::byte{255} : std::byte{0});
        }
    const hd::ArtStamp stamp{held, 2U, mcr::sha256(entry), "test"};
    hd::write_art_file(hd::art_file_path(cache, stamp), stamp, std::span(&picture, 1U));
}

struct Shot {
    int width{}, height{};
    std::vector<std::uint8_t> rgba;
    [[nodiscard]] const std::uint8_t *at(int x, int y) const { // from the left top corner
        return &rgba[static_cast<std::size_t>(((height - 1 - y) * width + x) * 4)];
    }
};

Shot draw(hd::Painter &painter, hd::TapePlayer &player, const hd::Tape &tape, double scale,
          bool hard, bool filtered) {
    Shot shot{static_cast<int>(std::lround(80 * scale)), static_cast<int>(std::lround(60 * scale)), {}};
    hd::Painter::Surface surface;
    painter.resize(surface, shot.width, shot.height, 1);
    painter.begin();
    painter.view({painter.target(surface), 0, 0, shot.width, shot.height, {0, 0, 80, 60}, hard,
                  filtered});
    painter.clear({0, 0, 0, 1});
    player.play(tape);
    painter.finish(surface);
    shot.rgba.resize(static_cast<std::size_t>(shot.width * shot.height * 4));
    glBindFramebuffer(GL_FRAMEBUFFER, surface.framebuffer);
    glReadPixels(0, 0, shot.width, shot.height, GL_RGBA, GL_UNSIGNED_BYTE, shot.rgba.data());
    painter.end();
    hd::Painter::release(surface);
    return shot;
}

void run() {
    const auto pixels = button();
    const auto entry = archive_entry(pixels);
    const auto cache = std::filesystem::temp_directory_path() /
                       ("mcr-tape-player-" + std::to_string(SDL_GetPerformanceCounter()));
    struct Remove {
        std::filesystem::path path;
        ~Remove() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    } const remove{cache};
    write_enhanced(cache, entry, pixels);

    hd::MenuArt known;
    known.add(pixels, width, height, {held, 0});
    hd::Painter painter;
    for (const bool enhanced : {false, true}) {
        hd::ArtStore store(
            painter, [&](std::size_t) { return entry; },
            enhanced ? hd::ArtChoice{cache, "test", 2U} : hd::ArtChoice{}, std::nullopt);
        hd::TapePlayer player(painter, store);
        for (const bool keyed : {false, true}) {
            FrontendCanvas canvas;
            canvas.record(true);
            canvas.fill({0, 0, 80, 60}, red);
            keyed ? canvas.blit_keyed(pixels, width, height, 9, 11)
                  : canvas.blit(pixels, width, height, 9, 11);
            const auto tape = known.tape(canvas.steps());
            check(tape.steps.size() == 2U && tape.steps[1].art.resource == held, "the art is known");
            const auto what = std::string(enhanced ? "enhanced" : "original") +
                              (keyed ? " keyed" : " opaque") + " art";

            // On whole pixels it is the picture that Classic shows.
            const int whole = enhanced ? 2 : 1;
            const auto same = draw(painter, player, tape, whole, !enhanced, false);
            for (int y = 0; y < same.height; ++y)
                for (int x = 0; x < same.width; ++x) {
                    const auto wanted =
                        mcr::render::frontend_argb8888(canvas.at(x / whole, y / whole));
                    const auto *got = same.at(x, y);
                    for (unsigned c = 0; c < 3U; ++c)
                        check(std::abs(static_cast<int>(wanted >> (16U - 8U * c) & 255U) - got[c]) <= 1,
                              what + ": another picture than Classic at " + std::to_string(x) + ',' +
                                  std::to_string(y));
                }
            check(store.report().enhanced == (enhanced ? 1U : 0U), "the wanted art was used");

            // At any size the picture below shows through keyed art only.
            for (const double scale : {1.5, 2.25, 4.5})
                for (const bool filtered : {false, true}) {
                    const auto shot = draw(painter, player, tape, scale, false, filtered);
                    int below = 0;
                    for (int y = static_cast<int>(std::ceil(12 * scale)); y < 41 * scale; ++y)
                        for (int x = static_cast<int>(std::ceil(10 * scale)); x < 65 * scale; ++x)
                            below += shot.at(x, y)[0] > 8;
                    check(keyed ? below > 100 : below == 0,
                          what + " at " + std::to_string(scale) + ": " + std::to_string(below) +
                              " pixels show what is below");
                }
        }

        // A slice of leaning letters: five pixels further left at its lower
        // edge, of the art as well, and moved by 20 and 6 pixels.
        hd::Tape tape;
        hd::Tape::Step slice{.kind = hd::Tape::Kind::picture};
        slice.x = 30, slice.y = 14, slice.width = 12, slice.height = 15, slice.lean = 5;
        slice.source = {10, 8, 12, 15};
        slice.art = {held, 0};
        tape.steps.push_back(slice);
        const int whole = enhanced ? 2 : 1;
        const auto shot = draw(painter, player, tape, whole, !enhanced, false);
        for (int y = 0; y < shot.height; ++y)
            for (int x = 0; x < shot.width; ++x) {
                const double at_x = (x + 0.5) / whole, at_y = (y + 0.5) / whole;
                const double edge = 30 - 5 * (at_y - 14) / 15;
                const double inside = std::min({at_x - edge, edge + 12 - at_x, at_y - 14, 29 - at_y});
                if (std::abs(inside) < 0.6) continue; // on the edge itself
                const auto source = static_cast<std::size_t>((y / whole - 6) * width + x / whole - 20);
                const auto wanted = inside > 0 ? mcr::render::frontend_argb8888(pixels[source]) : 0U;
                for (unsigned c = 0; c < 3U; ++c)
                    check(std::abs(static_cast<int>(wanted >> (16U - 8U * c) & 255U) - shot.at(x, y)[c]) <= 1,
                          "a leaning slice at " + std::to_string(x) + ',' + std::to_string(y));
            }
    }
}

} // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO) || !mcr::render::configure_native_gl()) {
        std::cerr << "SDL: " << SDL_GetError() << '\n';
        return 1;
    }
    auto *window = SDL_CreateWindow("tape player test", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    const auto context = window ? SDL_GL_CreateContext(window) : nullptr;
    int result = 1;
    std::string missing;
    if (!context) {
        std::cerr << "OpenGL: " << SDL_GetError() << '\n';
    } else if (!mcr::render::gl::load(&missing)) {
        std::cerr << "the driver has no " << missing << '\n';
    } else {
        try {
            run();
            result = 0;
        } catch (const std::exception &error) {
            std::cerr << "FAIL: " << error.what() << '\n';
        }
    }
    if (context) SDL_GL_DestroyContext(context);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}
