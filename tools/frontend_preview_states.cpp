// Writes native menu, garage and pointer animation states for frontend QA.
// Output holds game art and belongs under analysis/raw/. The car preview
// needs an OpenGL display (use xvfb-run).
#include "mcr/app/native_vehicle_preview.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_pointer.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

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

using PointerTile = std::array<std::uint16_t, 32 * 32>;

struct PointerBackground {
    std::uint16_t x{}, y{};
    std::array<std::uint16_t, 32> row_origins{};
    PointerTile tile{};
};
static_assert(sizeof(PointerBackground) == (2 + 32 + 32 * 32) * 2);

void write_frame(std::ostream& output, const mcr::render::FrontendPointer& pointer,
                 unsigned frame, const PointerBackground& under) {
    mcr::render::FrontendCanvas canvas;
    for (int y = 0; y < 32; ++y) {
        canvas.put(0, under.y + y, under.row_origins[y]);
        for (int x = 0; x < 32; ++x)
            canvas.put(under.x + x, under.y + y, under.tile[y * 32 + x]);
    }
    mcr::render::draw_frontend_pointer(canvas, pointer, under.x + pointer.hot_x,
                                       under.y + pointer.hot_y, frame);
    PointerTile result{};
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) result[y * 32 + x] = canvas.at(under.x + x, under.y + y);
    output.write(reinterpret_cast<const char*>(result.data()), sizeof(result));
}

void write_pointer(std::ostream& output, std::span<const std::byte> data,
                   const char* backgrounds) {
    const auto pointer = mcr::render::decode_frontend_pointer(data);
    if (!pointer) throw std::runtime_error("invalid pointer sprite");
    PointerBackground under;
    if (backgrounds) {
        // Draw every phase on each supplied 32x32 RGB565 panel tile.
        std::ifstream input(backgrounds, std::ios::binary);
        if (!input || input.peek() == std::char_traits<char>::eof())
            throw std::runtime_error("missing pointer backgrounds");
        while (input.read(reinterpret_cast<char*>(&under), sizeof(under))) {
            if (under.x >= mcr::render::frontend_width || under.y >= mcr::render::frontend_height)
                throw std::runtime_error("pointer outside panel");
            for (unsigned frame = 0U; frame < pointer->frames.size(); ++frame)
                write_frame(output, *pointer, frame, under);
        }
        if (!input.eof() || input.gcount())
            throw std::runtime_error("incomplete pointer background");
        return;
    }
    // Original sequence format: each phase over black then over white.
    for (unsigned frame = 0U; frame < pointer->frames.size(); ++frame) {
        for (const std::uint16_t color : {0x0000U, 0xffffU}) {
            under.tile.fill(color);
            write_frame(output, *pointer, frame, under);
        }
    }
}

}  // namespace

int main(int argc, char** argv) try {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (!((mode == "course" && argc == 4) ||
          (mode == "championship" && argc == 5) ||
          (mode == "pointer" && (argc == 4 || argc == 5)) ||
          (mode == "item" && argc == 5) ||
          (mode == "car" && (argc == 5 || argc == 6)))) {
        std::cerr << "usage: " << argv[0]
                  << " course DAT OUTPUT | championship DAT OUTPUT RACE |"
                     " car DAT OUTPUT MODEL [PAINT] |"
                     " item DAT OUTPUT RESOURCE | pointer DAT OUTPUT [TILES]\n";
        return 2;
    }
    const std::filesystem::path path{argv[2]};
    std::ofstream output(argv[3], std::ios::binary);
    if (mode == "car") {
        mcr::app::NativeVehiclePreview preview(
            path, "original/asphalt-duell/AsphaltDuell.exe");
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
                                   mcr::render::frontend_pointer_resource_id),
                          argc == 5 ? argv[4] : nullptr);
            return output ? 0 : 1;
        }
        // A one-based season race uses the production preview selector,
        // including repeated courses and the Championship-only Moon entries.
        std::size_t first = 0;
        std::size_t end = mcr::render::frontend_course_preview_count;
        if (mode == "championship") {
            constexpr auto length = mcr::simulation::championship_races_per_league;
            const std::string_view arg(argv[4]);
            std::size_t race{};
            const auto result = std::from_chars(arg.data(), arg.data() + arg.size(), race);
            if (result.ec != std::errc{} || result.ptr != arg.data() + arg.size() ||
                !race || race > length * mcr::simulation::championship_leagues)
                throw std::runtime_error("invalid Championship race");
            first = mcr::render::frontend_championship_preview((race - 1) / length,
                                                                (race - 1) % length);
            end = first + 1U;
        }
        for (std::size_t course = first; course < end; ++course) {
            const auto image = std::get<mcr::formats::FrontendImage>(
                mcr::formats::decode_asphalt_duell_frontend_image(
                    resource(dat, index,
                             mcr::render::frontend_course_background_id(course))));
            const auto sprite = mcr::render::decode_frontend_course_sprite(
                resource(dat, index,
                         mcr::render::frontend_course_sprite_id(course)));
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
