// Compare captured original car-local plume positions with the portable helper.
#include "mcr/simulation/fun_low_health_particle_position.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: verifier fun_car_effect_render_state.bin\n"; return 2; }
    std::ifstream input(argv[1], std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
    constexpr std::size_t size = 8U + 0xbb8U;
    if (!input || data.empty() || data.size() % size) { std::cerr << "missing or truncated capture\n"; return 2; }
    const auto u32 = [&](std::size_t p) {
        const auto* b = reinterpret_cast<const unsigned char*>(data.data() + p);
        return std::uint32_t(b[0]) | std::uint32_t(b[1]) << 8U | std::uint32_t(b[2]) << 16U | std::uint32_t(b[3]) << 24U;
    };
    const auto f32 = [&](std::size_t p) { return std::bit_cast<float>(u32(p)); };
    std::size_t samples = 0, mismatches = 0;
    for (std::size_t p = 0; p < data.size(); p += size) {
        const auto car = p + 8U;
        std::array<std::array<float, 3>, 24> history{};
        for (std::size_t i = 0; i < 24; ++i)
            for (std::size_t j = 0; j < 3; ++j) history[i][j] = f32(car + 0x448U + i*12U + j*4U);
        for (std::size_t i = 0; i < 26; ++i) {
            const auto entry = car + i*28U;
            if (!data[entry + 0x1bU]) continue;
            const auto lo = static_cast<unsigned char>(data[entry + 0x18U]);
            const auto hi = static_cast<unsigned char>(data[entry + 0x19U]);
            const auto age = std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(lo | hi << 8U));
            std::array<float, 3> offset{}, velocity{};
            for (std::size_t j = 0; j < 3; ++j) {
                offset[j] = f32(entry + j*4U); velocity[j] = f32(entry + 0x0cU + j*4U);
            }
            const auto result = mcr::simulation::original_low_health_particle_position(
                age, static_cast<std::int32_t>(u32(car + 0x8b8U)),
                static_cast<std::int32_t>(u32(car + 0x2fcU)), offset, velocity, history);
            ++samples;
            if (!result) { ++mismatches; continue; }
            for (std::size_t j = 0; j < 3; ++j)
                if (std::bit_cast<std::uint32_t>(result->position[j]) != u32(car + 0x30cU + i*12U + j*4U)) ++mismatches;
        }
    }
    std::cout << "snapshots=" << data.size()/size << " particles=" << samples << " coordinate_mismatches=" << mismatches << '\n';
    return samples && !mismatches ? 0 : 1;
}
