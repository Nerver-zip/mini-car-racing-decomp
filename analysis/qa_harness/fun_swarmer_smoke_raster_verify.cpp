// Compare the first five captured Original Swarmer smoke trails with native
// geometry and RGB565 compositing, using the Original before-draw background.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

static std::vector<std::byte> read(const char* path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) throw std::runtime_error("cannot open input");
    const auto size = input.tellg();
    if (size < 0) throw std::runtime_error("cannot size input");
    std::vector<std::byte> data(static_cast<std::size_t>(size));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(data.data()), size)) throw std::runtime_error("short input");
    return data;
}
template<class T> static T at(const std::vector<std::byte>& data, std::size_t offset) {
    if (offset + sizeof(T) > data.size()) throw std::runtime_error("truncated input");
    T result; std::memcpy(&result, data.data() + offset, sizeof(result)); return result;
}
static float unquantize(std::int8_t value) {
    auto result = static_cast<float>(value) / 127.0F;
    while (static_cast<int>(std::trunc(result * 127.0F)) != value)
        result = std::nextafter(result, value < 0 ? -2.0F : 2.0F);
    return result;
}
int main(int argc, char** argv) try {
    if (argc != 5) throw std::runtime_error("usage: verifier pool.bin smoke-pixels.bin dat41.bin pinned-exe");
    const auto pool = read(argv[1]), pixels = read(argv[2]), course_data = read(argv[3]);
    constexpr std::size_t pool_stride = 4 + 0x62d8, crop_area = 80 * 50;
    constexpr std::size_t pixel_stride = 16 + 0x50 + crop_area * 4;
    if (pool.size() % pool_stride || pixels.size() != 24 * pixel_stride)
        throw std::runtime_error("invalid capture sizes");
    const auto parsed = mcr::formats::decode_asphalt_duell_course_payload(course_data);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&parsed);
    const auto visibility = mcr::render::decode_native_visibility_map(course_data);
    const auto loaded_noise = mcr::render::load_pinned_smoke_noise_table(argv[4]);
    const auto* noise = std::get_if<mcr::render::PinnedSmokeNoiseTable>(&loaded_noise);
    if (!course || !visibility || !noise) throw std::runtime_error("invalid canonical course or executable");
    const auto grid = visibility->grid();
    const auto camera = mcr::render::original_race_camera_matrix();
    const std::array<float, 2> offsets{std::bit_cast<float>(course->metadata_words[0]),
                                       std::bit_cast<float>(course->metadata_words[1])};
    std::size_t row = 0;
    while (row < pool.size() && at<std::uint32_t>(pool, row) != 510U) row += pool_stride;
    if (row == pool.size()) throw std::runtime_error("missing Original tick 510");
    row += 4;
    std::vector<mcr::render::NativeSmokeRibbonQuad> quads;
    // Captured calls 0..9 are two segments each for emitters 13..9.
    for (int emitter = 13; emitter >= 9; --emitter) {
        const auto base = row + static_cast<std::size_t>(emitter) * 0x13c;
        const auto cursor = at<std::uint32_t>(pool, base + 0x120);
        if (cursor >= 12 || at<std::uint8_t>(pool, base + 0x134) != 1U)
            throw std::runtime_error("invalid emitter");
        std::vector<mcr::render::NativeSmokeTrailPuffInput> puffs;
        for (std::size_t j = 0; j < 12; ++j) {
            const auto pos = base + ((cursor + 12 - j) % 12) * 24;
            const auto life = at<std::int16_t>(pool, pos + 12);
            if (life < 0) break;
            puffs.push_back({at<float>(pool, pos), at<float>(pool, pos + 4), at<float>(pool, pos + 8),
                life, at<std::uint16_t>(pool, pos + 14), at<std::uint8_t>(pool, pos + 22),
                at<std::uint8_t>(pool, pos + 16), unquantize(at<std::int8_t>(pool, pos + 17)),
                unquantize(at<std::int8_t>(pool, pos + 18))});
        }
        const auto generated = mcr::render::build_native_smoke_ribbon_quads(
            puffs, camera, offsets, 6272, 2491, 640, 220, &grid);
        quads.insert(quads.end(), generated.begin(), generated.end());
    }
    if (quads.size() != 10) throw std::runtime_error("unexpected quad count");
    for (std::size_t i = 0; i < 10; ++i) {
        if (at<std::uint32_t>(pixels, i * pixel_stride) != 510U)
            throw std::runtime_error("wrong captured tick");
        if (i > 0 && std::memcmp(pixels.data() + (i - 1) * pixel_stride + 96 + crop_area * 2,
                                 pixels.data() + i * pixel_stride + 96, crop_area * 2) != 0)
            throw std::runtime_error("captured smoke calls are not consecutive");
    }
    std::vector<std::uint16_t> framebuffer(640 * 220);
    for (std::size_t y = 0; y < 50; ++y)
        for (std::size_t x = 0; x < 80; ++x)
            framebuffer[(60 + y) * 640 + 235 + x] = at<std::uint16_t>(pixels, 96 + (y * 80 + x) * 2);
    if (!mcr::render::composite_native_smoke_ribbons_rgb565(framebuffer, 640, 220, quads, *noise))
        throw std::runtime_error("native smoke compositor rejected frame");
    std::size_t changed = 0, differences = 0;
    for (std::size_t y = 0; y < 50; ++y) for (std::size_t x = 0; x < 80; ++x) {
        const auto index = y * 80 + x;
        const auto before = at<std::uint16_t>(pixels, 96 + index * 2);
        const auto after = at<std::uint16_t>(pixels, 9 * pixel_stride + 96 + crop_area * 2 + index * 2);
        changed += before != after;
        differences += framebuffer[(60 + y) * 640 + 235 + x] != after;
    }
    std::cout << "original_calls=10 native_quads=" << quads.size() << " changed_pixels=" << changed
              << " crop_mismatches=" << differences << '\n';
    return changed == 23 && differences == 0 ? 0 : 1;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n'; return 2;
}
