// Compare captured Original projectile-shadow calls with native projection and rasterization.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

template<class T> T read_at(const std::vector<char>& data, std::size_t offset) {
    if (offset + sizeof(T) > data.size()) throw std::runtime_error("truncated capture");
    T value;
    std::memcpy(&value, data.data() + offset, sizeof(value));
    return value;
}

int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("usage: verifier <fun_swarmer_shadow_pixels.bin>");
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) throw std::runtime_error("missing capture");
    const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
    constexpr std::size_t area = 640 * 220;
    constexpr std::size_t stride = 16 + 0x2b0 + area * 4;
    if (data.size() != stride * 24) throw std::runtime_error("unexpected draw count");
    mcr::render::NativeVisibilityRuns runs;
    runs.left_x = 0; runs.right_x = 640; runs.rows.resize(220);
    for (auto& row : runs.rows) row.push_back({0, 640, 0});
    std::size_t changed = 0, differences = 0;
    for (std::size_t draw = 0; draw < 24; ++draw) {
        const std::size_t object = draw * stride + 16;
        const auto tick = read_at<std::uint32_t>(data, draw * stride);
        if (tick != (draw < 12 ? 504U : 510U)) throw std::runtime_error("unexpected tick");
        std::array<std::int32_t, 12> matrix{};
        for (std::size_t i = 0; i < matrix.size(); ++i)
            matrix[i] = mcr::render::native_projection_coefficient_to_8_8(
                read_at<float>(data, object + 0x204 + i * 4) * (i < 4 ? 0.5F : 1.0F));
        const auto corners = mcr::render::project_original_weapon_shadow_mode1(
            {-89, -23, 118, 24}, 0, matrix, read_at<std::int32_t>(data, object + 0x118),
            {read_at<std::int32_t>(data, object + 0xc), read_at<std::int32_t>(data, object + 0x10)});
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto offset = object + 0x5c + i * 28;
            if (corners[i].x_16_16 != read_at<std::int32_t>(data, offset + 12) ||
                corners[i].y != read_at<std::int16_t>(data, offset + 24))
                throw std::runtime_error("shadow corner mismatch");
        }
        std::vector<std::uint16_t> result(area);
        for (std::size_t i = 0; i < area; ++i)
            result[i] = read_at<std::uint16_t>(data, object + 0x2b0 + i * 2);
        if (!mcr::render::apply_native_ground_shadow_rgb565(result, 640, 220, corners, runs, 0, 7, 0x2924))
            throw std::runtime_error("native shadow raster rejected draw");
        for (std::size_t i = 0; i < area; ++i) {
            const auto before = read_at<std::uint16_t>(data, object + 0x2b0 + i * 2);
            const auto after = read_at<std::uint16_t>(data, object + 0x2b0 + area * 2 + i * 2);
            changed += before != after;
            differences += result[i] != after;
        }
    }
    std::cout << "draws=24 corners=96 changed_pixels=" << changed
              << " framebuffer_mismatches=" << differences << '\n';
    return changed == 54 && differences == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 2;
}
