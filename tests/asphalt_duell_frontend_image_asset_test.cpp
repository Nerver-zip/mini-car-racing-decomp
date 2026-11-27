#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/datfile_index.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <tuple>
#include <variant>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) return EXIT_FAILURE;
    std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
    if (!file) return EXIT_FAILURE;
    const auto length = file.tellg();
    if (length < 0) return EXIT_FAILURE;
    file.seekg(0);

    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) return EXIT_FAILURE;
    const auto parsed = mcr::formats::parse_datfile_index(
        index_bytes, static_cast<std::uint64_t>(length));
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (index == nullptr) return EXIT_FAILURE;

    for (const auto [id, expected_colors, expected_decoded_pixels] :
         {std::tuple{120U, 140U, 1'767U},
          std::tuple{121U, 135U, 1'767U},
          std::tuple{140U, 12'184U, 307'200U},
          std::tuple{141U, 1'189U, 307'200U},
          std::tuple{142U, 5'331U, 307'200U},
          std::tuple{143U, 5'434U, 307'200U},
          std::tuple{144U, 7'595U, 307'200U},
          std::tuple{145U, 8'383U, 307'200U},
          std::tuple{146U, 8'469U, 307'200U},
          std::tuple{148U, 4'184U, 307'200U},
          std::tuple{149U, 6'996U, 307'200U},
          std::tuple{151U, 2'515U, 307'200U},
          std::tuple{152U, 5'423U, 307'200U},
          std::tuple{153U, 467U, 9'954U},
          std::tuple{182U, 616U, 307'200U}}) {
        const auto extent = index->entry(id);
        if (!extent) return EXIT_FAILURE;
        std::vector<std::byte> bytes(extent->length);
        file.clear();
        file.seekg(extent->offset);
        file.read(reinterpret_cast<char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        if (!file) return EXIT_FAILURE;

        const auto result = mcr::formats::decode_asphalt_duell_frontend_image(bytes);
        const auto* image = std::get_if<mcr::formats::FrontendImage>(&result);
        if (image == nullptr || image->palette_entries != expected_colors ||
            image->encoded_pixel_count != expected_decoded_pixels ||
            image->rgb565.size() != static_cast<std::size_t>(image->width) * image->height) {
            std::cerr << "frontend image resource " << id << " failed decode checks\n";
            return EXIT_FAILURE;
        }
        std::cout << "resource " << id << ": " << image->width << 'x'
                  << image->height << ", " << image->palette_entries
                  << " entries, " << image->encoded_pixel_count << " encoded pixels\n";
    }
    return EXIT_SUCCESS;
}
