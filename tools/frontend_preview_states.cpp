// Writes every native animation state of the menu previews for
// analysis/scripts/mcr_frontend_sequence.py. The output holds game art and
// belongs under analysis/raw/. Needs an OpenGL display (use xvfb-run).
#include "mcr/app/native_vehicle_preview.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/frontend_course_preview.hpp"

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <variant>
#include <vector>

namespace {

// DAT 103..108 landscape of each course (FUN_0044ed90 / FUN_0044edc0 table).
constexpr std::array<std::size_t, 35U> backgrounds{
    103, 106, 106, 103, 106, 105, 103, 106, 108, 105, 106, 108,
    106, 104, 103, 104, 103, 104, 108, 108, 106, 104, 103, 104,
    105, 104, 104, 105, 103, 103, 105, 104, 104, 106, 108};

std::vector<std::byte> resource(std::ifstream& dat,
                                const mcr::formats::DatfileIndex& index,
                                std::size_t id) {
    const auto extent = index.entry(id);
    if (!extent) throw std::runtime_error("missing DAT resource");
    std::vector<std::byte> bytes(extent->length);
    dat.seekg(extent->offset);
    dat.read(reinterpret_cast<char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
    if (!dat) throw std::runtime_error("could not read DAT resource");
    return bytes;
}

}  // namespace

int main(int argc, char** argv) try {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (argc < 4 || (mode != "course" && !(mode == "car" && argc == 5))) {
        std::cerr << "usage: " << argv[0]
                  << " course DAT OUTPUT | car DAT OUTPUT MODEL\n";
        return 2;
    }
    const std::filesystem::path path{argv[2]};
    std::ofstream output(argv[3], std::ios::binary);
    if (mode == "car") {
        mcr::app::NativeVehiclePreview preview(path);
        const auto model = static_cast<std::size_t>(std::strtoul(argv[4], nullptr, 10));
        for (int angle = 0; angle < 360; ++angle) {
            const auto pixels = preview.frame(model, angle);
            output.write(reinterpret_cast<const char*>(pixels.data()),
                         static_cast<std::streamsize>(pixels.size()));
        }
    } else {
        std::ifstream dat(path, std::ios::binary);
        std::array<std::byte, mcr::formats::datfile_index_size> raw{};
        dat.read(reinterpret_cast<char*>(raw.data()), raw.size());
        const auto parsed = mcr::formats::parse_datfile_index(
            raw, std::filesystem::file_size(path));
        const auto& index = std::get<mcr::formats::DatfileIndex>(parsed);
        for (std::size_t course = 0; course < backgrounds.size(); ++course) {
            const auto image = std::get<mcr::formats::FrontendImage>(
                mcr::formats::decode_asphalt_duell_frontend_image(
                    resource(dat, index, backgrounds[course])));
            const auto sprite = mcr::render::decode_frontend_course_sprite(
                resource(dat, index, 52U + course));
            if (!sprite) throw std::runtime_error("invalid course sprite");
            for (int reverse = 0; reverse < 2; ++reverse) {
                for (unsigned phase = 0; phase < 256U; phase += 2U) {
                    std::vector<std::uint16_t> pixels(image.rgb565.begin(),
                                                      image.rgb565.end());
                    mcr::render::overlay_frontend_course_sprite(pixels, *sprite,
                                                                phase, reverse != 0);
                    output.write(reinterpret_cast<const char*>(pixels.data()),
                                 static_cast<std::streamsize>(pixels.size() * 2U));
                }
            }
        }
    }
    return output ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
