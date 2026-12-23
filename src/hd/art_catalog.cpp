#include "mcr/hd/art_catalog.hpp"

#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/render/material_diagnostic.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>
#include <variant>

namespace mcr::hd {
namespace {

using Bytes = std::span<const std::byte>;

constexpr std::array ranges{
    ArtRange{0, 34, ArtClass::course, "league courses"},
    ArtRange{35, 39, ArtClass::course, "Moon courses"},
    ArtRange{40, 40, ArtClass::course, "course that no selector names"},
    ArtRange{41, 51, ArtClass::course, "Fun worlds"},
    ArtRange{52, 86, ArtClass::route, "league course previews"},
    ArtRange{87, 91, ArtClass::route, "Moon course previews"},
    ArtRange{92, 102, ArtClass::route, "Fun world previews"},
    ArtRange{103, 108, ArtClass::landscape, "preview backgrounds"},
    ArtRange{109, 109, ArtClass::data, "table of numbers"},
    ArtRange{110, 119, ArtClass::widget, "window, buttons, fields, slider, checkbox"},
    ArtRange{120, 124, ArtClass::widget, "special buttons, tabs, swap icon"},
    ArtRange{125, 137, ArtClass::emblem, "player emblems"},
    ArtRange{138, 138, ArtClass::emblem, "small emblems"},
    ArtRange{139, 139, ArtClass::pointer, "mouse pointer"},
    ArtRange{140, 152, ArtClass::scene, "menu screens"},
    ArtRange{153, 153, ArtClass::widget, "picture without a known use"},
    ArtRange{154, 154, ArtClass::scene, "new league screen"},
    ArtRange{155, 156, ArtClass::letters, "new league title, English and German"},
    ArtRange{157, 157, ArtClass::scene, "not qualified screen"},
    ArtRange{158, 178, ArtClass::item, "garage items"},
    ArtRange{179, 179, ArtClass::widget, "empty garage item"},
    ArtRange{180, 181, ArtClass::widget, "garage level bar and slot"},
    ArtRange{182, 189, ArtClass::scene, "garage blueprints"},
    ArtRange{190, 197, ArtClass::sound, "menu sounds"},
    ArtRange{198, 225, ArtClass::letters, "race digits and labels"},
    ArtRange{226, 227, ArtClass::icon, "status strips"},
    ArtRange{228, 232, ArtClass::icon, "health, ammunition and equipment icons"},
    ArtRange{233, 242, ArtClass::letters, "English race banners"},
    ArtRange{243, 252, ArtClass::letters, "German race banners"},
    ArtRange{253, 356, ArtClass::car, "eight car models in thirteen skins"},
    ArtRange{357, 357, ArtClass::effects, "race effects and projectiles"},
    ArtRange{358, 359, ArtClass::movie, "intro and ending"},
    ArtRange{360, 424, ArtClass::sound, "race sounds"},
};

[[noreturn]] void damaged(std::size_t resource, const char *what) {
    throw std::runtime_error("archive entry " + std::to_string(resource) + ": " + what);
}

std::uint32_t word(Bytes bytes, std::size_t at) {
    if (bytes.size() < 4U || at > bytes.size() - 4U)
        throw std::runtime_error("archive picture is truncated");
    std::uint32_t value = 0U;
    for (std::size_t i = 0U; i < 4U; ++i)
        value |= std::to_integer<std::uint32_t>(bytes[at + i]) << (8U * i);
    return value;
}

void push(Picture &picture, unsigned r, unsigned g, unsigned b, unsigned alpha) {
    for (const auto value : {r, g, b})
        picture.rgba.push_back(static_cast<std::uint8_t>((value * alpha + 127U) / 255U));
    picture.rgba.push_back(static_cast<std::uint8_t>(alpha));
    picture.translucent = picture.translucent || alpha != 255U;
}

void push_rgb565(Picture &picture, std::uint16_t pixel, unsigned alpha) {
    push(picture, ((pixel >> 11U) * 255U + 15U) / 31U, (((pixel >> 5U) & 63U) * 255U + 31U) / 63U,
         ((pixel & 31U) * 255U + 15U) / 31U, alpha);
}

Picture blank(std::string id, ArtClass kind, std::size_t width, std::size_t height, int x = 0,
              int y = 0) {
    Picture result{std::move(id), kind, static_cast<int>(width), static_cast<int>(height), x, y,
                   false,         false, {}};
    result.rgba.reserve(width * height * 4U);
    return result;
}

// Black is the transparent colour of keyed drawing. With premultiplied colour
// it looks the same when the picture is drawn opaque.
Picture from_rgb565(std::string id, ArtClass kind, std::size_t width, std::size_t height,
                    std::span<const std::uint16_t> pixels, bool keyed) {
    auto result = blank(std::move(id), kind, width, height);
    for (const auto pixel : pixels) push_rgb565(result, pixel, keyed && pixel == 0U ? 0U : 255U);
    return result;
}

// One image record: type 1 is the run-length codec, type 0 raw RGB565.
Picture image_record(std::size_t resource, std::string id, ArtClass kind, Bytes bytes, bool keyed) {
    const auto type = word(bytes, 0U);
    if (type == 1U) {
        const auto decoded = formats::decode_asphalt_duell_frontend_image(bytes);
        const auto *image = std::get_if<formats::FrontendImage>(&decoded);
        if (!image) damaged(resource, "run-length picture");
        return from_rgb565(std::move(id), kind, image->width, image->height, image->rgb565, keyed);
    }
    const std::size_t width = word(bytes, 4U), height = word(bytes, 8U);
    constexpr std::size_t header = 20U;
    if (type != 0U || width == 0U || height == 0U || width > 640U || height > 480U ||
        bytes.size() != header + width * height * 2U)
        damaged(resource, "raw picture");
    std::vector<std::uint16_t> pixels(width * height);
    for (std::size_t i = 0U; i < pixels.size(); ++i)
        pixels[i] = static_cast<std::uint16_t>(
            std::to_integer<unsigned>(bytes[header + 2U * i]) |
            std::to_integer<unsigned>(bytes[header + 2U * i + 1U]) << 8U);
    return from_rgb565(std::move(id), kind, width, height, pixels, keyed);
}

std::vector<Picture> image_bank(std::size_t resource, ArtClass kind, Bytes bytes, bool keyed) {
    const auto count = std::size_t{word(bytes, 4U)};
    if (bytes[0] != std::byte{'A'} || bytes[1] != std::byte{'R'} || count == 0U || count > 256U)
        damaged(resource, "picture bank header");
    std::vector<Picture> result;
    std::size_t at = 8U + 4U * count;
    for (std::size_t i = 0U; i < count; ++i) {
        const std::size_t size = word(bytes, at + 12U);
        if (size < 20U || size > bytes.size() - at) damaged(resource, "picture bank frame");
        result.push_back(image_record(resource, std::to_string(resource) + '/' + std::to_string(i),
                                      kind, bytes.subspan(at, size), keyed));
        at += size;
    }
    return result;
}

// Window, button and field art: plain RGB bytes without a header.
constexpr std::array<std::pair<int, int>, 10> plain_sizes{
    {{604, 42}, {112, 23}, {112, 23}, {112, 23}, {200, 20},
     {189, 25}, {189, 25}, {9, 25},   {12, 24},  {14, 28}}};

Picture plain_rgb(std::size_t resource, Bytes bytes) {
    const auto [width, height] = plain_sizes.at(resource - 110U);
    if (bytes.size() != static_cast<std::size_t>(width * height * 3))
        damaged(resource, "plain picture");
    auto result = blank(std::to_string(resource), ArtClass::widget, static_cast<std::size_t>(width),
                        static_cast<std::size_t>(height));
    for (std::size_t i = 0U; i < bytes.size(); i += 3U)
        push(result, std::to_integer<unsigned>(bytes[i]), std::to_integer<unsigned>(bytes[i + 1U]),
             std::to_integer<unsigned>(bytes[i + 2U]), 255U);
    return result;
}

Picture letters(std::size_t resource, Bytes bytes) {
    const auto sprite = formats::decode_hud_sprite(bytes);
    if (!sprite) damaged(resource, "coverage picture");
    auto result = blank(std::to_string(resource), ArtClass::letters, sprite->width, sprite->height);
    // Codes 1..7 count eighths of background and 8 is solid. White ink takes
    // its colour when it is drawn.
    for (const auto code : sprite->coverage)
        push(result, 255U, 255U, 255U,
             code == 0U ? 0U : code >= 8U ? 255U : (8U - code) * 255U / 8U);
    return result;
}

Picture route(std::size_t resource, Bytes bytes) {
    const auto sprite = render::decode_frontend_course_sprite(bytes);
    if (!sprite) damaged(resource, "route picture");
    auto result = blank(std::to_string(resource), ArtClass::route,
                        static_cast<std::size_t>(sprite->width),
                        static_cast<std::size_t>(sprite->height), (256 - sprite->width) / 2,
                        (128 - sprite->height) / 2);
    result.translucent = true;
    result.rgba.assign(static_cast<std::size_t>(sprite->width * sprite->height) * 4U, 0U);
    for (const auto &pixel : sprite->pixels) {
        const auto at = static_cast<std::size_t>(pixel.y * sprite->width + pixel.x) * 4U;
        const auto opacity = static_cast<std::uint8_t>(pixel.opacity * 255U / 128U);
        result.rgba[at] = result.rgba[at + 3U] = opacity;
        result.rgba[at + 1U] = pixel.threshold;
    }
    return result;
}

std::vector<Picture> pointer(std::size_t resource, Bytes bytes) {
    const auto decoded = render::decode_frontend_pointer(bytes);
    if (!decoded) damaged(resource, "pointer");
    const int height = static_cast<int>(word(bytes, 8U));
    std::vector<Picture> result;
    for (std::size_t i = 0U; i < decoded->frames.size(); ++i) {
        auto &frame = result.emplace_back(
            blank(std::to_string(resource) + '/' + std::to_string(i), ArtClass::pointer,
                  static_cast<std::size_t>(decoded->width), static_cast<std::size_t>(height),
                  -decoded->hot_x, -decoded->hot_y));
        frame.translucent = true;
        frame.rgba.assign(static_cast<std::size_t>(decoded->width * height) * 4U, 0U);
        for (const auto &pixel : decoded->frames[i]) {
            Picture one;
            push_rgb565(one, pixel.color, pixel.alpha * 255U / 7U);
            std::copy(one.rgba.begin(), one.rgba.end(),
                      frame.rgba.begin() + (pixel.y * decoded->width + pixel.x) * 4);
        }
    }
    return result;
}

std::vector<Picture> car(std::size_t resource, Bytes bytes,
                         const std::optional<render::PinnedWheelTexture> &wheel) {
    const auto parsed = formats::decode_asphalt_duell_mesh_payload(bytes);
    const auto *mesh = std::get_if<formats::AsphaltDuellMeshPayloadView>(&parsed);
    if (!mesh) damaged(resource, "car mesh");
    const auto prepared = render::prepare_material_diagnostic(*mesh);
    const auto *found = std::get_if<render::DiagnosticMaterial>(&prepared);
    if (!found) damaged(resource, "car material");
    auto material = *found;
    if (wheel && !render::append_pinned_wheel_texture(material, *wheel))
        damaged(resource, "wheel texture");
    std::vector<Picture> result;
    for (std::size_t i = 0U; i < material.textures.size(); ++i) {
        const auto &texture = material.textures[i];
        if (texture.sample_bytes.size() != std::size_t{texture.width} * texture.height)
            damaged(resource, "car texture");
        auto &picture = result.emplace_back(
            blank(std::to_string(resource) + '/' + std::to_string(i), ArtClass::car, texture.width,
                  texture.height));
        picture.repeats = true;
        for (const auto sample : texture.sample_bytes) {
            const auto entry = std::size_t{texture.palette_base} + sample;
            const auto color = entry < material.raw_palette_words.size()
                                   ? material.raw_palette_words[entry]
                                   : 0U;
            push(picture, color >> 16U & 255U, color >> 8U & 255U, color & 255U, 255U);
        }
    }
    return result;
}

std::vector<Picture> wreck_parts(Bytes program) {
    std::vector<Picture> result;
    for (const auto &parsed :
         {formats::parse_asphalt_duell_destruction_texture(program),
          formats::parse_asphalt_duell_destruction_sphere_texture(program)}) {
        const auto *texture = std::get_if<formats::AsphaltDuellDestructionTexture>(&parsed);
        if (!texture) damaged(program_art, "wreck texture");
        auto &picture = result.emplace_back(
            blank(std::to_string(program_art) + '/' + std::to_string(result.size()),
                  ArtClass::car, texture->width, texture->height));
        picture.repeats = true;
        for (const auto sample : texture->sample_bytes) {
            const auto color = sample < texture->palette_words.size()
                                   ? texture->palette_words[sample]
                                   : 0U;
            push(picture, color >> 16U & 255U, color >> 8U & 255U, color & 255U, 255U);
        }
    }
    return result;
}

std::vector<Picture> effects(std::size_t resource, Bytes bytes) {
    std::vector<Picture> result;
    for (std::size_t at = 0U; at + 4U <= bytes.size(); ++at) {
        if (bytes[at] != std::byte{'B'} || word(bytes, at) != formats::bm15_magic) continue;
        const auto parsed = formats::parse_bm15_sprite_bank(bytes.subspan(at));
        const auto *bank = std::get_if<formats::Bm15SpriteBank>(&parsed);
        if (!bank) damaged(resource, "sprite bank");
        for (std::size_t i = 0U; i < bank->frames.size(); ++i) {
            const auto &frame = bank->frames[i];
            auto &picture = result.emplace_back(
                blank(std::to_string(resource) + '/' + std::to_string(at) + '/' + std::to_string(i),
                      ArtClass::effects, frame.width, frame.height, frame.x_offset, frame.y_offset));
            const std::size_t count = std::size_t{frame.width} * frame.height;
            for (std::size_t p = 0U; p < count; ++p) {
                const auto index = std::to_integer<std::size_t>(frame.color_indices[p]);
                const auto packed = std::to_integer<unsigned>(frame.alpha_nibbles[p / 2U]);
                const auto eighths = std::min(p % 2U ? packed & 15U : packed >> 4U, 8U);
                push_rgb565(picture, index < bank->palette.size() ? bank->palette[index] : 0U,
                            eighths * 255U / 8U);
            }
        }
    }
    return result;
}

} // namespace

std::span<const ArtRange> art_ranges() noexcept { return ranges; }

const ArtRange *art_range(std::size_t resource) noexcept {
    const auto found = std::find_if(ranges.begin(), ranges.end(), [&](const ArtRange &range) {
        return resource >= range.first && resource <= range.last;
    });
    return found == ranges.end() ? nullptr : &*found;
}

std::string_view art_class_name(ArtClass kind) noexcept {
    switch (kind) {
    case ArtClass::course: return "course";
    case ArtClass::route: return "route";
    case ArtClass::landscape: return "landscape";
    case ArtClass::scene: return "scene";
    case ArtClass::widget: return "widget";
    case ArtClass::emblem: return "emblem";
    case ArtClass::item: return "item";
    case ArtClass::icon: return "icon";
    case ArtClass::letters: return "letters";
    case ArtClass::pointer: return "pointer";
    case ArtClass::car: return "car";
    case ArtClass::effects: return "effects";
    case ArtClass::movie: return "movie";
    case ArtClass::data: return "data";
    case ArtClass::sound: return "sound";
    }
    return "unknown";
}

bool is_picture(ArtClass kind) noexcept {
    return kind != ArtClass::data && kind != ArtClass::sound;
}

namespace {

// Some art has bright placeholders that the game always covers or never
// shows. Enlarging would spread them into the pixels next to them.
void clear_placeholders(std::size_t resource, Picture &picture) {
    const auto pixel = [&](int x, int y) {
        return picture.rgba.begin() + (static_cast<std::ptrdiff_t>(y) * picture.width + x) * 4;
    };
    const auto blacken = [&](int left, int top) {
        constexpr std::array<std::uint8_t, 4> black{0U, 0U, 0U, 255U};
        for (int y = top; y < top + 48; ++y)
            for (int x = left; x < left + 64; ++x) std::ranges::copy(black, pixel(x, y));
    };
    if (resource == 181U && picture.width == 68 && picture.height == 52) blacken(2, 2);
    if (resource >= 182U && resource <= 189U && picture.width == 640 && picture.height == 480)
        for (int cell = 0; cell < 9; ++cell) blacken(22 + 66 * cell, 378);
    // The last strip of the window art ends early: its last column goes on.
    if (resource == 110U)
        for (int y = 28; y < picture.height; ++y)
            for (int x = 425; x < picture.width; ++x) std::copy_n(pixel(424, y), 4, pixel(x, y));
}

} // namespace

std::vector<Picture> decode_pictures(std::size_t resource, Bytes bytes,
                                     const std::optional<render::PinnedWheelTexture> &wheel) {
    if (resource == program_art) return wreck_parts(bytes);
    const auto *range = art_range(resource);
    if (!range) throw std::out_of_range("no such archive entry");
    const auto name = std::to_string(resource);
    const auto single = [&](Picture picture) {
        clear_placeholders(resource, picture);
        return std::vector{std::move(picture)};
    };
    switch (range->kind) {
    case ArtClass::route: return {route(resource, bytes)};
    case ArtClass::letters: return {letters(resource, bytes)};
    case ArtClass::pointer: return pointer(resource, bytes);
    case ArtClass::car: return car(resource, bytes, wheel);
    case ArtClass::effects: return effects(resource, bytes);
    case ArtClass::landscape:
    case ArtClass::scene:
        return single(image_record(resource, name, range->kind, bytes, false));
    case ArtClass::widget:
    case ArtClass::emblem:
    case ArtClass::item:
    case ArtClass::icon:
        if (resource >= 110U && resource <= 119U) return single(plain_rgb(resource, bytes));
        if (bytes.size() > 8U && bytes[0] == std::byte{'A'})
            return image_bank(resource, range->kind, bytes, true);
        return single(image_record(resource, name, range->kind, bytes, true));
    case ArtClass::course:
    case ArtClass::movie:
    case ArtClass::data:
    case ArtClass::sound: break;
    }
    return {};
}

} // namespace mcr::hd
