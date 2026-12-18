#include "mcr/app/original_resources.hpp"

#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/platform/files.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"

#include <stdexcept>

namespace mcr::app {
namespace {

void require(bool present, const char *what) {
    if (!present)
        throw std::runtime_error(std::string("the game data has no usable ") + what);
}

std::string quoted(const std::filesystem::path &path) {
    std::string text = "\"";
    for (const char c : platform::utf8(path)) {
        if (c == '"' || c == '\\')
            text += '\\';
        if (static_cast<unsigned char>(c) >= 0x20U)
            text += c;
    }
    return text + '"';
}

} // namespace

std::string check_original_resources(const GameFiles &files) {
    std::error_code error;
    const auto size = std::filesystem::file_size(files.dat, error);
    require(!error && size >= formats::datfile_index_size, "datfile.dat");
    const auto index = platform::read_range(files.dat, 0, formats::datfile_index_size);
    require(
        std::holds_alternative<formats::DatfileIndex>(formats::parse_datfile_index(index, size)),
        "resource index in datfile.dat");

    auto small = files.font8.filename().string();
    require(small.find('8') != std::string::npos, "system font");
    small.replace(small.find('8'), 1, "6");
    const auto font6 = files.font8.parent_path() / small;
    for (const auto &path : {files.font8, font6}) {
        const auto bytes = platform::read_file(path, 64U * 1024U);
        require(bytes && formats::decode_system_font(*bytes), "system fonts");
    }

    const auto &exe = files.executable;
    const auto image = platform::read_file(exe, 16U << 20U);
    require(image.has_value(), "AsphaltDuell.exe");
    require(
        std::holds_alternative<render::PinnedWheelTexture>(render::load_pinned_wheel_texture(exe)),
        "wheel texture");
    require(std::holds_alternative<render::PinnedSmokeNoiseTable>(
                render::load_pinned_smoke_noise_table(exe)),
            "smoke table");
    require(std::holds_alternative<render::OriginalWeaponVisualLookup>(
                render::load_pinned_weapon_visual_lookup(exe)),
            "weapon palettes");
    require(std::holds_alternative<render::PinnedCpuNames>(render::load_pinned_cpu_names(exe)),
            "computer driver names");
    require(formats::parse_asphalt_duell_destruction_meshes(*image).index() == 0 &&
                formats::parse_asphalt_duell_destruction_texture(*image).index() == 0 &&
                formats::parse_asphalt_duell_destruction_sphere_texture(*image).index() == 0,
            "debris meshes");
    return "{\"dat\":" + quoted(files.dat) + ",\"executable\":" + quoted(exe) +
           ",\"font8\":" + quoted(files.font8) + ",\"font6\":" + quoted(font6) +
           ",\"from_executable\":[\"wheel\",\"smoke\",\"weapons\",\"debris\",\"names\"]}";
}

} // namespace mcr::app
