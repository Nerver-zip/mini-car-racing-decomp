#include "mcr/hd/tape_player.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace mcr::hd {
namespace {

constexpr int pad = 2; // empty texels around each letter, for smooth edges

Image upload_coverage(Painter &painter, int width, int height,
                      const std::vector<std::uint8_t> &pixels) {
    return painter.upload({PixelFormat::r8, width, height, 1, std::as_bytes(std::span(pixels)),
                           false});
}

} // namespace

TapePlayer::~TapePlayer() {
    for (auto &[key, item] : coverage_) Painter::release(item.image);
    for (auto &[key, item] : loose_) Painter::release(item.image);
}

void TapePlayer::play(const Tape &tape) {
    ++plays_;
    for (const auto &step : tape.steps) {
        const Box box{step.x, step.y, step.width, step.height};
        switch (step.kind) {
        case Tape::Kind::picture: picture(step); break;
        case Tape::Kind::fill: {
            const auto &c = step.color;
            painter_.rectangle(Paint::plain, nullptr, box,
                               {c[0] * c[3], c[1] * c[3], c[2] * c[3], c[3]});
            break;
        }
        case Tape::Kind::modulate:
            painter_.modulate(box, {step.color[0], step.color[1], step.color[2]}, step.add);
            break;
        case Tape::Kind::text: text(step); break;
        case Tape::Kind::minimap:
            painter_.rectangle(Paint::letters, &minimap(*step.mask), box);
            break;
        case Tape::Kind::disc:
        case Tape::Kind::cross: marker(step); break;
        case Tape::Kind::route:
            if (const auto *image = art_.find(step.art.resource, step.art.frame)) {
                // Placed in the middle of the preview picture.
                const double x = step.x + step.scale * image->x, y = step.y + step.scale * image->y;
                const double width = step.scale * image->w, height = step.scale * image->h;
                const auto at = [&](double u, double v) {
                    auto corner = painter_.corner({x + u * width, y + v * height},
                                                  static_cast<float>(u), static_cast<float>(v),
                                                  {1, 1, 1, 1}, step.color[0], step.color[1]);
                    corner.map[0] = step.add[0], corner.map[1] = step.add[1];
                    return corner;
                };
                painter_.quad(Paint::route, image, {at(0, 0), at(1, 0), at(1, 1), at(0, 1)});
            }
            break;
        case Tape::Kind::custom:
            if (custom) custom(step);
            break;
        }
    }
    painter_.flush();
    std::erase_if(loose_, [&](auto &item) {
        if (item.second.used + 4U > plays_) return false;
        Painter::release(item.second.image);
        return true;
    });
}

void TapePlayer::draw_pointer(const Tape::Step &step, double x, double y) {
    const auto *image = art_.find(step.art.resource, step.art.frame);
    if (!image) return;
    painter_.rectangle(Paint::sprite, image, {x + image->x, y + image->y, image->w, image->h});
}

void TapePlayer::picture(const Tape::Step &step) {
    const Image *image = step.art ? art_.find(step.art.resource, step.art.frame) : nullptr;
    const Color color{step.color[0], step.color[1], step.color[2], step.color[3]};
    const Box source{step.source[0], step.source[1], step.source[2], step.source[3]};
    if (!image && step.pixels) image = &loose(step);
    if (!image) return;
    if (step.lean != 0) {
        const auto at = [&](bool right, bool bottom) {
            const double x = (right ? step.width : 0) - (bottom ? step.lean : 0), y = bottom ? step.height : 0;
            return painter_.corner({step.x + x, step.y + y}, static_cast<float>((source.x + x) / image->w),
                                   static_cast<float>((source.y + y) / image->h), color);
        };
        painter_.quad(Paint::sprite, image, {at(false, false), at(true, false), at(true, true), at(false, true)});
        return;
    }
    const bool whole = step.source == std::array<double, 4>{0, 0, 1, 1};
    Box to{step.x + image->x, step.y + image->y, step.width, step.height};
    if (whole && step.art) to.width = image->w, to.height = image->h;
    // Art files keep black as clear, for keyed drawing. The same picture may be
    // drawn opaque, such as the frame of a held button (DAT 121).
    if (step.opaque) painter_.rectangle(Paint::plain, nullptr, to, {0, 0, 0, 1});
    if (!step.part && !step.turned) {
        painter_.rectangle(Paint::sprite, image, to, color, Layer::open, source);
        return;
    }
    const std::array<float, 4> b{
        static_cast<float>(source.x), static_cast<float>(source.y),
        static_cast<float>(source.x + source.width), static_cast<float>(source.y + source.height)};
    const auto corner = [&](bool right, bool bottom) {
        const bool u = step.turned ? bottom : right, v = step.turned ? right : bottom;
        return Vertex{{static_cast<float>(right ? to.x + to.width : to.x),
                       static_cast<float>(bottom ? to.y + to.height : to.y)},
                      {u ? b[2] : b[0], v ? b[3] : b[1]},
                      {color[0], color[1], color[2], color[3]},
                      {b[0], b[1]},
                      {b[2], b[3]}};
    };
    painter_.quad(Paint::part, image,
                  {corner(false, false), corner(true, false), corner(true, true),
                   corner(false, true)});
}

void TapePlayer::text(const Tape::Step &step) {
    if (!step.font) return;
    const auto &letters = atlas(*step.font);
    const double w = letters.image.width, h = letters.image.height;
    double x = step.x;
    for (const unsigned char c : step.text) {
        const auto &glyph = step.font->glyphs[c];
        if (glyph.width && glyph.height) {
            const double u = c % 16 * letters.cell_width + pad, v = c / 16 * letters.cell_height + pad;
            constexpr double room = 1.0;
            painter_.rectangle(
                Paint::letters, &letters.image,
                {x - room, step.y + glyph.y_offset - room, glyph.width + 2 * room,
                 glyph.height + 2 * room},
                {step.color[0], step.color[1], step.color[2], 1}, Layer::open,
                {(u - room) / w, (v - room) / h, (glyph.width + 2 * room) / w,
                 (glyph.height + 2 * room) / h});
        }
        x += glyph.width + glyph.spacing;
    }
}

void TapePlayer::marker(const Tape::Step &step) {
    const bool round = step.kind == Tape::Kind::disc;
    const auto &c = step.color;
    if (painter_.view().hard) {
        // The original's own 5x5 pixels.
        HudTape dots;
        const auto x = std::lround(step.x), y = std::lround(step.y);
        const auto byte = [](float v) { return static_cast<std::uint8_t>(std::lround(v * 255.0F)); };
        if (round)
            render::hud_draw_minimap_marker(dots, 0, 0, x, y, {byte(c[0]), byte(c[1]), byte(c[2])});
        else
            render::hud_draw_minimap_flag_marker(dots, 0, 0, x, y);
        for (const auto &dot : dots.steps)
            painter_.rectangle(Paint::plain, nullptr, {dot.x, dot.y, 1, 1},
                               {dot.color[0], dot.color[1], dot.color[2], 1});
        return;
    }
    if (round) {
        painter_.rectangle(Paint::disc, nullptr, {step.x, step.y, step.width, step.height},
                           {c[0], c[1], c[2], 1}, Layer::open, {-1, -1, 2, 2});
        return;
    }
    const double middle_x = step.x + step.width / 2, middle_y = step.y + step.height / 2;
    for (const double turn : {1.0, -1.0}) {
        constexpr double reach = 2.9 * 0.7071, thick = 0.8 * 0.7071;
        const auto at = [&](double along, double across, float u, float v) {
            return painter_.corner({middle_x + along - across * turn,
                                    middle_y + along * turn + across}, u, v,
                                   {c[0], c[1], c[2], 1});
        };
        painter_.quad(Paint::solid, nullptr,
                      {at(-reach, -thick, 0, 0), at(reach, -thick, 1, 0), at(reach, thick, 1, 1),
                       at(-reach, thick, 0, 1)});
    }
}

const TapePlayer::Coverage &TapePlayer::atlas(const formats::SystemFont &font) {
    auto &item = coverage_[&font];
    if (item.image.id && item.source == font.pixels) return item;
    Painter::release(item.image);
    item.source = font.pixels;
    item.cell_width = item.cell_height = 1;
    for (const auto &glyph : font.glyphs) {
        item.cell_width = std::max(item.cell_width, static_cast<int>(glyph.width) + 2 * pad);
        item.cell_height = std::max(item.cell_height, static_cast<int>(glyph.height) + 2 * pad);
    }
    const int width = 16 * item.cell_width, height = 16 * item.cell_height;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height));
    for (int c = 0; c < 256; ++c) {
        const auto &glyph = font.glyphs[static_cast<std::size_t>(c)];
        for (std::uint32_t y = 0; y < glyph.height; ++y)
            for (std::uint32_t x = 0; x < glyph.width; ++x) {
                const int px = c % 16 * item.cell_width + pad + static_cast<int>(x);
                const int py = c / 16 * item.cell_height + pad + static_cast<int>(y);
                pixels[static_cast<std::size_t>(py * width + px)] = static_cast<std::uint8_t>(
                    font.coverage(static_cast<unsigned char>(c), x, y) * 17U);
            }
    }
    item.image = upload_coverage(painter_, width, height, pixels);
    return item;
}

const Image &TapePlayer::minimap(const formats::CourseMinimapMask &mask) {
    auto &item = coverage_[&mask];
    if (item.image.id && item.source == mask.pixels) return item.image;
    Painter::release(item.image);
    item.source = mask.pixels;
    std::vector<std::uint8_t> pixels;
    pixels.reserve(mask.pixels.size());
    // Eighths count the background: 8 is solid, 1 almost solid, 7 almost clear.
    for (const unsigned c : mask.pixels)
        pixels.push_back(static_cast<std::uint8_t>(c == 0U ? 0U : c >= 8U ? 255U
                                                                          : (8U - c) * 255U / 8U));
    item.image = upload_coverage(painter_, static_cast<int>(mask.width),
                                 static_cast<int>(mask.height), pixels);
    return item.image;
}

const Image &TapePlayer::loose(const Tape::Step &step) {
    auto &item = loose_[step.pixels.get()];
    item.used = plays_;
    if (item.image.id) return item.image;
    item.source = step.pixels;
    std::vector<std::uint8_t> rgba;
    rgba.reserve(step.pixels->data.size() * 4U);
    for (const unsigned c : step.pixels->data) {
        const unsigned r = c >> 11U, g = c >> 5U & 63U, b = c & 31U;
        rgba.push_back(static_cast<std::uint8_t>(r << 3U | r >> 2U));
        rgba.push_back(static_cast<std::uint8_t>(g << 2U | g >> 4U));
        rgba.push_back(static_cast<std::uint8_t>(b << 3U | b >> 2U));
        rgba.push_back(step.keyed && !c ? std::uint8_t{0} : std::uint8_t{255});
    }
    item.image = painter_.upload({PixelFormat::rgba8, step.pixels->width, step.pixels->height, 1,
                                  std::as_bytes(std::span(rgba)), false});
    return item.image;
}

} // namespace mcr::hd
