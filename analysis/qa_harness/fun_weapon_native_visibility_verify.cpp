// Bounded comparison of native course runs against captured original Laser
// visibility rows 7 and 8 in the prepared r94 encounter. Inputs stay local.
#include "mcr/render/native_visibility_runs.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::vector<std::byte> read_file(const char* path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 0) throw std::runtime_error("cannot open input");
    const auto size = static_cast<std::size_t>(in.tellg());
    std::vector<std::byte> data(size);
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size)))
        throw std::runtime_error("cannot read input");
    return data;
}
std::int32_t i32(const std::vector<std::byte>& b, std::size_t offset) {
    if (offset + 4U > b.size()) throw std::runtime_error("truncated input");
    std::uint32_t v{}; std::memcpy(&v, b.data() + offset, 4U);
    return std::bit_cast<std::int32_t>(v);
}
std::int16_t i16(const std::vector<std::byte>& b, std::size_t offset) {
    if (offset + 2U > b.size()) throw std::runtime_error("truncated input");
    std::uint16_t v{}; std::memcpy(&v, b.data() + offset, 2U);
    return std::bit_cast<std::int16_t>(v);
}
}
int main(int argc, char** argv) {
    if (argc != 6) {
        std::cerr << "usage: verifier course.bin context.bin visibility.bin camera_x camera_y\n";
        return 2;
    }
    try {
        const auto course = read_file(argv[1]);
        const auto contexts = read_file(argv[2]);
        const auto visibility = read_file(argv[3]);
        const auto map = mcr::render::decode_native_visibility_map(course);
        if (!map) throw std::runtime_error("course visibility decode failed");
        constexpr std::size_t context_size = 0x656U;
        constexpr std::size_t record_size = 32U + 0x304U + 0x1000U + 193U * 132U;
        if (contexts.size() % context_size || visibility.size() % record_size ||
            contexts.size() / context_size != visibility.size() / record_size ||
            contexts.size() / context_size < 9U)
            throw std::runtime_error("capture size mismatch");
        const int camera_x = std::stoi(argv[4]), camera_y = std::stoi(argv[5]);
        std::size_t mismatches = 0;
        for (const int record : {7, 8}) {
            const auto base = static_cast<std::size_t>(record) * context_size + 16U;
            const auto vbase = static_cast<std::size_t>(record) * record_size;
            if (i32(contexts, base - 16U) != 514 || i32(visibility, vbase) != 514)
                throw std::runtime_error("not the expected tick");
            const int x = i32(contexts, base + 0xacU), y = i32(contexts, base + 0xb0U);
            const int height = i32(contexts, base + 0xbcU);
            if (height <= 0 || height > 193) throw std::runtime_error("invalid row count");
            int right = x;
            for (int i = 0; i < 4; ++i) right = std::max(right, i32(contexts, base + 0x48U + i * 28U) >> 16);
            const int width = (right - x + 2) & ~1;
            if (width <= 0 || width > 1024) throw std::runtime_error("invalid bounds");
            const auto built = mcr::render::build_native_visibility_runs(
                map->grid(), {x, y, x + width, y + height}, camera_x, camera_y);
            const auto* runs = std::get_if<mcr::render::NativeVisibilityRuns>(&built);
            if (!runs) throw std::runtime_error("native visibility build failed");
            std::size_t tested = 0, different = 0;
            for (int row = 0; row < height; ++row) {
                const auto offset = vbase + 32U + 0x304U + 0x1000U + static_cast<std::size_t>(row) * 132U;
                if (i32(visibility, offset) != 128) throw std::runtime_error("incomplete captured row");
                for (int px = x; px < x + width; ++px) {
                    int code = -1;
                    for (int span = 0; span < 21; ++span) {
                        if (px <= i16(visibility, offset + 4U + span * 6U + 2U)) {
                            code = i16(visibility, offset + 4U + span * 6U + 4U); break;
                        }
                    }
                    if (code < 0) throw std::runtime_error("captured row ends before quad");
                    const bool original_visible = (code & 6) == 0;
                    const bool native_visible = mcr::render::native_weapon_pixel_visible(*runs, y, px, y + row, 6U);
                    ++tested; different += original_visible != native_visible;
                }
            }
            std::cout << "record=" << record << " tested=" << tested << " mismatches=" << different << '\n';
            mismatches += different;
        }
        return mismatches ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
