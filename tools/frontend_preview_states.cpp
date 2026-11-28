// Writes every native animation state of the menu previews, garage items and
// pointer for
// analysis/scripts/mcr_frontend_sequence.py. The output holds game art and
// belongs under analysis/raw/. Needs an OpenGL display (use xvfb-run).
#include "mcr/app/native_vehicle_preview.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_pointer.hpp"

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

// Every frame of one `AR` item bank, in order, as raw RGB565.
void write_bank(std::ostream& output, std::span<const std::byte> bank) {
    const auto word = [&](std::size_t at) {
        std::uint32_t value = 0U;
        for (std::size_t i = 0U; i < 4U; ++i)
            value |= std::to_integer<std::uint32_t>(bank[at + i]) << (8U * i);
        return value;
    };
    std::size_t at = 8U + 4U * std::size_t{word(4U)};
    for (std::uint32_t i = 0U; i < word(4U); ++i) {
        const auto size = std::size_t{word(at + 12U)};
        const auto image = std::get<mcr::formats::FrontendImage>(
            mcr::formats::decode_asphalt_duell_frontend_image(
                bank.subspan(at, size)));
        output.write(reinterpret_cast<const char*>(image.rgb565.data()),
                     static_cast<std::streamsize>(image.rgb565.size() * 2U));
        at += size;
    }
}

// Each pointer frame over black then over white, 32x32 RGB565.
void write_pointer(std::ostream& output, std::span<const std::byte> data) {
    const auto pointer = mcr::render::decode_frontend_pointer(data);
    if (!pointer) throw std::runtime_error("invalid pointer sprite");
    for (unsigned frame = 0U; frame < pointer->frames.size(); ++frame) {
        for (const std::uint16_t under : {0x0000U, 0xffffU}) {
            mcr::render::FrontendCanvas canvas;
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) canvas.put(x, y, under);
            mcr::render::draw_frontend_pointer(canvas, *pointer, pointer->hot_x,
                                               pointer->hot_y, frame);
            for (int y = 0; y < 32; ++y)
                for (int x = 0; x < 32; ++x) {
                    const std::uint16_t value = canvas.at(x, y);
                    output.write(reinterpret_cast<const char*>(&value), 2);
                }
        }
    }
}

}  // namespace

int main(int argc, char** argv) try {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (argc < 4 || (mode != "course" && mode != "pointer" &&
                     !((mode == "car" || mode == "item") && argc == 5) &&
                     !(mode == "car" && argc == 6))) {
        std::cerr << "usage: " << argv[0]
                  << " course DAT OUTPUT | car DAT OUTPUT MODEL [PAINT] |"
                     " item DAT OUTPUT RESOURCE | pointer DAT OUTPUT\n";
        return 2;
    }
    const std::filesystem::path path{argv[2]};
    std::ofstream output(argv[3], std::ios::binary);
    if (mode == "car") {
        mcr::app::NativeVehiclePreview preview(path);
        const auto model = static_cast<std::size_t>(std::strtoul(argv[4], nullptr, 10));
        const int paint = argc == 6 ? std::atoi(argv[5]) : 8;
        for (int angle = 0; angle < 360; ++angle) {
            const auto pixels = preview.frame(model, paint, angle);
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
        if (mode == "item") {
            write_bank(output, resource(dat, index,
                                        std::strtoul(argv[4], nullptr, 10)));
            return output ? 0 : 1;
        }
        if (mode == "pointer") {
            write_pointer(output,
                          resource(dat, index,
                                   mcr::render::frontend_pointer_resource_id));
            return output ? 0 : 1;
        }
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
