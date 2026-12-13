#include "assets.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/frontend_skin.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <variant>

namespace mcr::app::frontend {

namespace {

// Index 10 and 12..18 are the garage blueprints, DAT 182..189 by vehicle model.
constexpr std::array<std::size_t, std::tuple_size_v<MenuAssets::Scenes>> scene_resource_ids{
    140U, 141U, 142U, 143U, 144U, 145U, 146U, 148U, 149U, 152U, 182U,
    151U, 183U, 184U, 185U, 186U, 187U, 188U, 189U, 157U, 154U, 147U};

[[nodiscard]] std::vector<std::byte> read_file(const std::filesystem::path &path,
                                               std::size_t maximum_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open " + path.string());
    const auto end = file.tellg();
    if (end < 0 || static_cast<std::uint64_t>(end) > maximum_size) {
        throw std::runtime_error("file exceeds bounded read size: " + path.string());
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    file.seekg(0);
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read " + path.string());
    return bytes;
}

[[nodiscard]] std::pair<formats::DatfileIndex, std::vector<std::byte>>
load_main_menu_image(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size DAT file: " + path.string());
    file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char *>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT index: " + path.string());
    const auto parsed = formats::parse_datfile_index(index_bytes, static_cast<std::uint64_t>(end));
    const auto *index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    const auto extent = index->entry(140U);
    if (!extent) throw std::runtime_error("main menu resource 140 is outside the DAT index");
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read main menu resource 140");
    return {*index, std::move(bytes)};
}

[[nodiscard]] std::vector<std::byte> load_dat_resource(const std::filesystem::path &path,
                                                       std::size_t resource_id,
                                                       std::size_t maximum_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size DAT file: " + path.string());
    file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char *>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT index: " + path.string());
    const auto parsed = formats::parse_datfile_index(index_bytes, static_cast<std::uint64_t>(end));
    const auto *index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    const auto extent = index->entry(resource_id);
    if (!extent) throw std::runtime_error("DAT resource is outside the index");
    if (extent->length > maximum_size) {
        throw std::runtime_error("DAT resource exceeds the bounded read size");
    }
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    file.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT resource");
    return bytes;
}

[[nodiscard]] formats::FrontendImage load_frontend_scene(const std::filesystem::path &path,
                                                         std::size_t resource_id) {
    const auto encoded = load_dat_resource(path, resource_id, 8U * 1024U * 1024U);
    const auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
    const auto *image = std::get_if<formats::FrontendImage>(&decoded);
    if (image == nullptr || image->width != render::frontend_width ||
        image->height != render::frontend_height) {
        throw std::runtime_error("DAT scene resource " + std::to_string(resource_id) +
                                 " is not a supported 640x480 image");
    }
    return *image;
}

[[nodiscard]] audio::AudioClip load_frontend_sound(const std::filesystem::path &dat_path,
                                                   std::size_t resource_id) {
    const auto encoded = load_dat_resource(dat_path, resource_id, 2U * 1024U * 1024U);
    auto clip = audio::decode_original_pcm_u8(encoded);
    if (clip.samples.empty()) {
        throw std::runtime_error("frontend sound resource is empty");
    }
    return clip;
}

[[nodiscard]] std::vector<std::uint16_t> load_rgb24_art(const std::filesystem::path &path,
                                                        std::size_t resource_id, std::size_t width,
                                                        std::size_t height) {
    const auto bytes = load_dat_resource(path, resource_id, 256U * 1024U);
    if (bytes.size() != width * height * 3U) {
        throw std::runtime_error("DAT widget image " + std::to_string(resource_id) +
                                 " has unexpected dimensions");
    }
    return render::frontend_rgb24_to_rgb565(bytes);
}

// One image blob: type 1 is the run-length codec, type 0 is raw RGB565 after
// a 20-byte header.
[[nodiscard]] std::vector<std::uint16_t> decode_art(std::span<const std::byte> bytes,
                                                    std::uint32_t width, std::uint32_t height) {
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    if (!bytes.empty() && bytes[0] == std::byte{0U}) {
        if (bytes.size() < pixels * 2U) {
            throw std::runtime_error("DAT raw image is truncated");
        }
        const auto raw = bytes.last(pixels * 2U);
        std::vector<std::uint16_t> result(pixels);
        for (std::size_t i = 0U; i < pixels; ++i) {
            result[i] =
                static_cast<std::uint16_t>(std::to_integer<unsigned>(raw[i * 2U]) |
                                           (std::to_integer<unsigned>(raw[i * 2U + 1U]) << 8U));
        }
        return result;
    }
    auto decoded = formats::decode_asphalt_duell_frontend_image(bytes);
    auto *image = std::get_if<formats::FrontendImage>(&decoded);
    if (image == nullptr || image->width != width || image->height != height) {
        throw std::runtime_error("DAT frontend image has unexpected format");
    }
    return std::move(image->rgb565);
}

[[nodiscard]] std::vector<std::uint16_t> load_art(const std::filesystem::path &path,
                                                  std::size_t resource_id, std::uint32_t width,
                                                  std::uint32_t height) {
    return decode_art(load_dat_resource(path, resource_id, 128U * 1024U), width, height);
}

// The first `count` frames, or all of them for zero, of an `AR` bank (see
// asphalt_duell_texture_bank.hpp for the layout).
[[nodiscard]] std::vector<std::vector<std::uint16_t>>
load_bank_art(const std::filesystem::path &path, std::size_t resource_id, std::size_t count,
              std::uint32_t width, std::uint32_t height) {
    const auto bytes = load_dat_resource(path, resource_id, 1024U * 1024U);
    const auto word = [&](std::size_t offset) {
        std::uint32_t value = 0U;
        for (std::size_t i = 0U; i < 4U; ++i) {
            value |= std::to_integer<std::uint32_t>(bytes.at(offset + i)) << (8U * i);
        }
        return value;
    };
    if (bytes.size() < 8U || bytes[0] != std::byte{'A'} || bytes[1] != std::byte{'R'} ||
        word(4U) < count) {
        throw std::runtime_error("DAT image bank has unexpected header");
    }
    if (count == 0U) count = word(4U);
    std::size_t offset = 8U + static_cast<std::size_t>(word(4U)) * 4U;
    std::vector<std::vector<std::uint16_t>> frames;
    for (std::size_t i = 0U; i < count; ++i) {
        const std::size_t size = word(offset + 12U);
        if (size < 16U || offset + size > bytes.size() || word(offset + 4U) != width ||
            word(offset + 8U) != height) {
            throw std::runtime_error("DAT image bank frame is invalid");
        }
        frames.push_back(
            decode_art(std::span<const std::byte>(bytes).subspan(offset, size), width, height));
        offset += size;
    }
    return frames;
}

MenuAssets::Scenes load_scenes(const std::filesystem::path &dat_path) {
    const auto [index, encoded_background] = load_main_menu_image(dat_path);
    (void)index;
    const auto decoded_background =
        formats::decode_asphalt_duell_frontend_image(encoded_background);
    const auto *background = std::get_if<formats::FrontendImage>(&decoded_background);
    if (background == nullptr || background->width != render::frontend_width ||
        background->height != render::frontend_height) {
        throw std::runtime_error("DAT resource 140 is not a supported 640x480 scene");
    }
    // Resource assignments are based on English capture pixel comparisons;
    // overlays, live previews, and unmatched states remain separate work.
    MenuAssets::Scenes scenes{};
    scenes[0] = *background;
    for (std::size_t i = 1; i < scenes.size(); ++i) {
        scenes[i] = load_frontend_scene(dat_path, scene_resource_ids[i]);
    }
    return scenes;
}

} // namespace

FrontendArt::FrontendArt(const std::filesystem::path &dat)
    : button(load_rgb24_art(dat, 111U, 112U, 23U)),
      button_pressed(load_rgb24_art(dat, 112U, 112U, 23U)),
      button_focused(load_rgb24_art(dat, 113U, 112U, 23U)),
      list_frame(load_rgb24_art(dat, 114U, 200U, 20U)),
      window(load_rgb24_art(dat, 110U, 604U, 42U)),
      text_field(load_rgb24_art(dat, 115U, 189U, 25U)),
      slider_track(load_rgb24_art(dat, 116U, 189U, 25U)),
      slider_thumb(load_rgb24_art(dat, 117U, 9U, 25U)),
      checkbox(load_rgb24_art(dat, 118U, 12U, 24U)),
      combo_arrow(load_rgb24_art(dat, 119U, 14U, 28U)), special(load_art(dat, 120U, 57U, 31U)),
      special_selected(load_art(dat, 121U, 57U, 31U)), tab(load_art(dat, 122U, 112U, 23U)),
      tab_selected(load_art(dat, 123U, 112U, 23U)), garage_slot(load_art(dat, 181U, 68U, 52U)),
      swap_icon(load_art(dat, 124U, 16U, 20U)),
      garage_levels(load_bank_art(dat, 180U, frontend_garage_level_count, 65U, 7U)) {
    for (const auto &[id, count] :
         {std::pair{230U, 9U}, std::pair{231U, 5U}, std::pair{232U, 4U}}) {
        for (auto &frame : load_bank_art(dat, id, count, 16U, 16U)) {
            equipment_icons.push_back(std::move(frame));
        }
    }
    for (std::size_t id = 125U; id <= 137U; ++id) emblems.push_back(load_art(dat, id, 62U, 44U));
    rating_emblems = load_bank_art(dat, 138U, 13U, 16U, 16U);
    // The English title; DAT 156 is the German one.
    auto title = formats::decode_hud_sprite(load_dat_resource(dat, 155U, 64U * 1024U));
    if (!title || title->width != 200U || title->height != 200U)
        throw std::runtime_error("DAT new league title is invalid");
    new_league_title = std::move(title->coverage);
    for (std::size_t i = 0U; i < frontend_garage_item_count; ++i) {
        auto &joined = garage_items.emplace_back();
        for (const auto &frame : load_bank_art(dat, frontend_first_garage_bank + i, 0U, 64U, 48U))
            joined.insert(joined.end(), frame.begin(), frame.end());
    }
}

FrontendComposeAssets FrontendArt::assets() const {
    FrontendComposeAssets result;
    result.widgets = {button, button_focused, list_frame, button_pressed};
    result.window = window;
    result.text_field = text_field;
    result.slider_track = slider_track;
    result.slider_thumb = slider_thumb;
    result.checkbox = checkbox;
    result.combo_arrow = combo_arrow;
    result.special = special;
    result.special_selected = special_selected;
    result.tab = tab;
    result.tab_selected = tab_selected;
    result.garage_slot = garage_slot;
    result.swap_icon = swap_icon;
    for (std::size_t i = 0U; i < emblems.size(); ++i) result.emblems.at(i) = emblems[i];
    for (std::size_t i = 0U; i < rating_emblems.size(); ++i)
        result.rating_emblems.at(i) = rating_emblems[i];
    result.new_league_title = new_league_title;
    for (std::size_t i = 0U; i < equipment_icons.size(); ++i) {
        result.equipment_icons.at(i) = equipment_icons[i];
    }
    for (std::size_t i = 0U; i < garage_items.size(); ++i) {
        result.garage_items.at(i) = garage_items[i];
    }
    for (std::size_t i = 0U; i < garage_levels.size(); ++i) {
        result.garage_levels.at(i) = garage_levels[i];
    }
    return result;
}

MenuAssets::MenuAssets(const std::filesystem::path &dat,
                       const std::filesystem::path &system_font8_path)
    : dat_path(dat), scenes(load_scenes(dat)), art(dat) {
    auto pointer_art = render::decode_frontend_pointer(
        load_dat_resource(dat_path, render::frontend_pointer_resource_id, 64U * 1024U));
    if (!pointer_art) throw std::runtime_error("DAT pointer sprite is invalid");
    pointer = std::move(*pointer_art);
    // DAT 103..108; 107 is the Moon landscape.
    for (std::size_t i = 0; i < course_backgrounds.size(); ++i) {
        const auto encoded = load_dat_resource(dat_path, 103U + i, 128U * 1024U);
        const auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
        const auto *image = std::get_if<formats::FrontendImage>(&decoded);
        if (image == nullptr || image->width != 256U || image->height != 128U) {
            throw std::runtime_error("DAT course background has unexpected dimensions");
        }
        course_backgrounds[i] = *image;
    }
    for (std::size_t i = 0; i < course_sprites.size(); ++i) {
        const auto encoded =
            load_dat_resource(dat_path, render::frontend_course_sprite_id(i), 128U * 1024U);
        auto sprite = render::decode_frontend_course_sprite(encoded);
        if (!sprite) throw std::runtime_error("DAT course preview sprite is invalid");
        course_sprites[i] = std::move(*sprite);
    }
    const auto font_bytes = read_file(system_font8_path, 64U * 1024U);
    auto decoded_font = formats::decode_system_font(font_bytes);
    if (!decoded_font) {
        throw std::runtime_error("could not decode native system font: " +
                                 system_font8_path.string());
    }
    font = std::move(*decoded_font);
    // FONT6 sits next to FONT8 in the extracted resources; without it the
    // small captions fall back to FONT8.
    auto small_name = system_font8_path.filename().string();
    if (const auto digit = small_name.rfind('8'); digit != std::string::npos) {
        small_name[digit] = '6';
    }
    const auto small_path = system_font8_path.parent_path() / small_name;
    if (std::filesystem::is_regular_file(small_path)) {
        small_font = formats::decode_system_font(read_file(small_path, 64U * 1024U));
    }
    // English-reference hooks identify raw PCM resources 192 (focus) and 193
    // (activate). Keep decoded clips alive for every voice using them.
    focus_sound = load_frontend_sound(dat_path, 192U);
    slide_sound = load_frontend_sound(dat_path, 193U);
    volume_sound = load_frontend_sound(dat_path, 194U);
    sale_sound = load_frontend_sound(dat_path, 195U);
    not_qualified_sound = load_frontend_sound(dat_path, 196U);
    new_league_sound = load_frontend_sound(dat_path, 197U);
    intro_media = load_dat_resource(dat_path, 358U, 128U * 1024U * 1024U);
    auto parsed_intro = formats::parse_msd_container(intro_media);
    auto *container = std::get_if<formats::MsdContainer>(&parsed_intro);
    if (container == nullptr || container->chunks.empty()) {
        throw std::runtime_error("English intro resource 358 has invalid MSD0 framing");
    }
    intro_container = std::move(*container);
}

} // namespace mcr::app::frontend
