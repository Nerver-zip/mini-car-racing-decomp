// Compare native mode-1 mesh projection with isolated r135 Original draws.
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_projection.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

static std::vector<char> read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}
template <typename T> static T at(const std::vector<char>& data, std::size_t off) {
    if (off + sizeof(T) > data.size()) throw std::runtime_error("truncated capture");
    T v; std::memcpy(&v, data.data() + off, sizeof v); return v;
}
int main(int argc, char** argv) try {
    if (argc != 2) throw std::runtime_error("usage: verifier <r135 qa-io>");
    const std::filesystem::path root(argv[1]);
    const auto draws = read(root / "fun_swarmer_mesh_pixels.bin");
    constexpr std::size_t stride = 20 + 0x2e8 + 640 * 220 * 4;
    if (draws.size() != 24 * stride) throw std::runtime_error("invalid draw data");
    unsigned compared = 0;
    for (std::size_t draw = 0; draw < 24; ++draw) {
        const auto offset = draw * stride;
        const auto tick = at<std::uint32_t>(draws, offset);
        const auto object = offset + 20;
        const auto name = std::string("destruction_geometry_000") + std::to_string(tick) +
            "_5_" + std::to_string(draw % 12) + ".bin";
        const auto geo = read(root / name);
        if ((tick != 504 && tick != 510) || at<std::uint32_t>(geo, 0) != 0x3147444d ||
            at<std::uint32_t>(geo, 20) != 33) throw std::runtime_error("invalid geometry");
        std::array<std::int32_t, 12> matrix{};
        for (std::size_t row = 0; row < 3; ++row)
            for (std::size_t col = 0; col < 4; ++col)
                matrix[row * 4 + col] = mcr::render::native_projection_coefficient_to_8_8(
                    at<float>(draws, object + 0x204 + 4 * (row * 4 + col)));
        std::array<std::array<std::int32_t, 3>, 33> points{};
        for (std::size_t i = 0; i < points.size(); ++i)
            for (std::size_t j = 0; j < 3; ++j)
                points[i][j] = at<std::int32_t>(geo, 36 + i * 28 + j * 4);
        const auto projected = mcr::render::project_original_weapon_mesh_mode1(points, matrix);
        if (!projected) throw std::runtime_error("projection rejected");
        const auto screen_x = at<std::int32_t>(draws, object + 0xc);
        const auto screen_y = at<std::int32_t>(draws, object + 0x10);
        if (screen_x + projected->bounds_origin[0] / 2 != at<std::int32_t>(draws, object + 0x144) ||
            screen_y + projected->bounds_origin[1] != at<std::int32_t>(draws, object + 0x148))
            throw std::runtime_error("bounds mismatch draw " + std::to_string(draw));
        for (std::size_t i = 0; i < points.size(); ++i)
            for (std::size_t j = 0; j < 3; ++j) {
                if (projected->vertices[i][j] != at<std::int32_t>(geo, 36 + i * 28 + 12 + j * 4))
                    throw std::runtime_error("vertex mismatch draw " + std::to_string(draw) + " vertex " + std::to_string(i));
                ++compared;
            }
    }
    std::cout << "draws=24 vertices=792 coordinate_words=" << compared << " mismatches=0\n";
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
