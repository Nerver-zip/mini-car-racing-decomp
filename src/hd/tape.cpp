#include "mcr/hd/tape.hpp"

#include "mcr/render/frontend_pointer.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace mcr::hd {
namespace {

std::array<float, 4> color_of(std::uint16_t word) {
    return {static_cast<float>(word >> 11U) / 31.0F, static_cast<float>(word >> 5U & 63U) / 63.0F,
            static_cast<float>(word & 31U) / 31.0F, 1.0F};
}

template <class Image>
void tile(HudTape &tape, const Image &image, std::size_t left, std::size_t top, bool keyed) {
    Tape::Step step{.kind = Tape::Kind::picture};
    step.x = static_cast<double>(left) + tape.shift(), step.y = static_cast<double>(top);
    step.width = image.width, step.height = image.height;
    step.art = image.art;
    step.keyed = keyed, step.opaque = !keyed;
    if (!step.art)
        step.pixels = std::make_shared<Tape::Pixels>(Tape::Pixels{
            static_cast<int>(image.width), static_cast<int>(image.height), image.pixels});
    // The strip keeps its ends and stretches its plain right part.
    const double view_width = tape.view.width * tape.width / 640.0;
    const double wider = view_width - tape.view.width;
    if (keyed && wider > 0 && image.width == static_cast<unsigned>(tape.view.width)) {
        const double w = image.width, from = w > 320 ? 230 : 215, to = w - 10;
        const auto part = [&](double x0, double x1, double u0, double u1) {
            auto cut = step;
            cut.x = step.x + x0, cut.width = x1 - x0;
            cut.source = {u0 / w, 0, (u1 - u0) / w, 1};
            tape.steps.push_back(std::move(cut));
        };
        part(0, from, 0, from);
        part(from, to + wider, from, to);
        part(to + wider, w + wider, to, w);
        return;
    }
    tape.steps.push_back(std::move(step));
}

} // namespace

double HudTape::shift() const noexcept {
    const double wider = width - 640.0;
    switch (place) {
    case render::HudPlace::left: return 0;
    case render::HudPlace::right: return wider;
    case render::HudPlace::center: return wider * (view.x + view.width / 2.0) / 640.0;
    case render::HudPlace::strip: return wider * view.x / 640.0;
    case render::HudPlace::map: return view.count == 3 ? wider * 0.75 : view.count == 4 ? wider / 2 : 0;
    }
    return 0;
}

void hud_put(HudTape &tape, std::size_t, std::size_t, long x, long y, std::uint16_t color) {
    Tape::Step step{.kind = Tape::Kind::fill};
    step.x = static_cast<double>(x) + tape.shift(), step.y = static_cast<double>(y);
    step.width = step.height = 1;
    step.color = color_of(color);
    tape.steps.push_back(std::move(step));
}

void hud_draw_sprite(HudTape &tape, std::size_t, std::size_t, long x, long y,
                     const formats::HudSprite &sprite, std::uint8_t r, std::uint8_t g,
                     std::uint8_t b) {
    Tape::Step step{.kind = Tape::Kind::picture};
    step.x = static_cast<double>(x) + tape.shift(), step.y = static_cast<double>(y);
    step.color = {r / 255.0F, g / 255.0F, b / 255.0F, 1.0F};
    for (const auto &slice : sprite.slices) {
        auto part = step;
        const double left = slice.left - slice.lean * slice.top;
        part.x += left + slice.shift_x, part.y += slice.top + slice.shift_y;
        part.width = slice.width, part.height = slice.height;
        part.art = slice.art;
        // In game pixels: the art says how large it is when it is drawn.
        part.source = {left, slice.top, slice.width, slice.height};
        part.lean = slice.lean * slice.height;
        tape.steps.push_back(std::move(part));
    }
    if (!sprite.art) return;
    step.width = sprite.width, step.height = sprite.height;
    step.art = sprite.art;
    tape.steps.push_back(std::move(step));
}

void hud_draw_minimap(HudTape &tape, std::size_t, std::size_t, long x, long y,
                      const formats::CourseMinimapMask &mask) {
    Tape::Step step{.kind = Tape::Kind::minimap};
    step.x = static_cast<double>(x) + tape.shift(), step.y = static_cast<double>(y);
    step.width = mask.width, step.height = mask.height;
    step.mask = &mask;
    tape.steps.push_back(std::move(step));
}

void hud_draw_marker(HudTape &tape, std::size_t, std::size_t, long x, long y,
                     const formats::MinimapPixel &at, std::array<std::uint8_t, 3> rgb) {
    Tape::Step step{.kind = Tape::Kind::disc};
    step.x = static_cast<double>(x + at.x) + at.rest_x + tape.shift();
    step.y = static_cast<double>(y + at.y) + at.rest_y;
    step.width = step.height = 5;
    step.color = {rgb[0] / 255.0F, rgb[1] / 255.0F, rgb[2] / 255.0F, 1.0F};
    tape.steps.push_back(std::move(step));
}

void hud_draw_flag(HudTape &tape, std::size_t, std::size_t, long x, long y,
                   const formats::MinimapPixel &at) {
    Tape::Step step{.kind = Tape::Kind::cross};
    step.x = static_cast<double>(x + at.x) + at.rest_x + tape.shift();
    step.y = static_cast<double>(y + at.y) + at.rest_y;
    step.width = step.height = 5;
    step.color = color_of(0x001bU);
    tape.steps.push_back(std::move(step));
}

void hud_copy_tile(HudTape &tape, std::size_t, std::size_t, const formats::HudImage &image,
                   std::size_t left, std::size_t top, bool keyed) {
    tile(tape, image, left, top, keyed);
}

void hud_copy_tile(HudTape &tape, std::size_t, std::size_t, const formats::TextureBankFrame &image,
                   std::size_t left, std::size_t top, bool keyed) {
    tile(tape, image, left, top, keyed);
}

void hud_name(HudTape &tape, const formats::SystemFont &font, std::string_view name, int x, int y,
              int text_y, int width) {
    tape.place = render::HudPlace::center;
    Tape::Step plate{.kind = Tape::Kind::modulate};
    plate.x = x - 5 + tape.shift(), plate.y = y, plate.width = width + 10, plate.height = 20;
    plate.color = {0.25F, 0.25F, 0.25F, 1.0F};
    tape.steps.push_back(std::move(plate));
    Tape::Step text{.kind = Tape::Kind::text};
    text.x = x + tape.shift(), text.y = text_y;
    text.font = &font;
    text.text = name;
    tape.steps.push_back(std::move(text));
}

void hud_dividers(HudTape &tape, std::size_t count) {
    if (count < 2U) return;
    Tape::Step line{.kind = Tape::Kind::fill};
    line.color = {0, 0, 0, 1};
    line.y = 240, line.width = tape.width, line.height = 1;
    tape.steps.push_back(line);
    if (count < 3U) return;
    line.x = tape.width / 2, line.y = 0, line.width = 1, line.height = 480;
    tape.steps.push_back(line);
}

void MenuArt::add(std::span<const std::uint16_t> pixels, int width, int height,
                  formats::ArtId art) {
    if (pixels.empty() || width <= 0 || height <= 0) return;
    pixels_[pixels.data()] = {pixels.data() + pixels.size(), width, height, art};
}

void MenuArt::add(std::span<const std::uint8_t> letters, formats::ArtId art) {
    if (!letters.empty()) letters_[letters.data()] = art;
}

Tape MenuArt::tape(std::span<const render::FrontendStep> steps) const {
    using In = render::FrontendStep;
    Tape result;
    for (const auto &in : steps) {
        Tape::Step out;
        out.x = in.to.x, out.y = in.to.y, out.width = in.to.width, out.height = in.to.height;
        switch (in.kind) {
        case In::Kind::fill:
            out.kind = Tape::Kind::fill;
            out.color = color_of(in.color);
            break;
        case In::Kind::shade:
            out.kind = Tape::Kind::modulate;
            for (std::size_t i = 0; i < 3U; ++i)
                out.color[i] = 1.0F / static_cast<float>(1U << in.shifts[i]);
            break;
        case In::Kind::text:
            out.kind = Tape::Kind::text;
            out.font = in.font;
            out.text = in.text;
            out.color = color_of(in.color);
            break;
        case In::Kind::letters: {
            const auto found = letters_.find(in.coverage);
            if (found == letters_.end()) continue;
            out.kind = Tape::Kind::picture;
            out.art = found->second;
            out.color = color_of(in.color);
            break;
        }
        case In::Kind::cutout:
            out.kind = Tape::Kind::custom;
            out.tag = rendered_object;
            break;
        case In::Kind::pointer:
            out.kind = Tape::Kind::custom;
            out.tag = pointer;
            out.art = {render::frontend_pointer_resource_id, static_cast<std::uint16_t>(in.frame)};
            break;
        case In::Kind::picture: {
            if (in.pixels == backdrop && backdrop) {
                out.kind = Tape::Kind::custom;
                out.tag = behind;
                break;
            }
            out.kind = Tape::Kind::picture;
            if (in.pixels == preview.pixels && preview.pixels) {
                Tape::Step ground = out;
                if (preview.ground) {
                    ground.pixels = preview.ground, ground.opaque = true;
                    out.scale = in.to.width / 256.0;
                    out.add = {preview.light.ahead, preview.light.drawn, 0};
                } else {
                    ground.art = preview.landscape;
                }
                result.steps.push_back(std::move(ground));
                if (preview.route == formats::ArtId{}) continue; // the picture has it all
                out.kind = Tape::Kind::route;
                out.art = preview.route;
                out.color = {preview.phase, preview.reverse ? 1.0F : 0.0F, 0, 1};
                break;
            }
            out.keyed = in.keyed, out.opaque = !in.keyed, out.turned = in.turned;
            auto found = pixels_.upper_bound(in.pixels);
            if (found != pixels_.begin() && in.pixels < std::prev(found)->second.end) {
                const auto &[first, source] = *std::prev(found);
                const auto skipped = static_cast<int>((in.pixels - first) / source.width);
                const auto part = [](int at, int whole) { return static_cast<double>(at) / whole; };
                // Frames of one bank follow each other in memory.
                out.art = {source.art.resource,
                           static_cast<std::uint16_t>(source.art.frame + skipped / source.height)};
                out.source = {part(in.from.x, source.width),
                              part(skipped % source.height + in.from.y, source.height),
                              part(in.from.width, source.width),
                              part(in.from.height, source.height)};
                out.part = in.from.width != source.width || in.from.height != source.height;
            } else {
                Tape::Pixels copy{in.from.width, in.from.height, {}};
                for (int y = 0; y < in.from.height; ++y) {
                    const auto *row = in.pixels + static_cast<std::ptrdiff_t>(in.from.y + y) *
                                                      in.source_width + in.from.x;
                    copy.data.insert(copy.data.end(), row, row + in.from.width);
                }
                out.pixels = std::make_shared<const Tape::Pixels>(std::move(copy));
            }
            break;
        }
        }
        result.steps.push_back(std::move(out));
    }
    return result;
}

} // namespace mcr::hd
