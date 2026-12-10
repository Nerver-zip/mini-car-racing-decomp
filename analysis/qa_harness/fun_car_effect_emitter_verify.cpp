// Compare native pre-contact emitter source with original movement snapshots.
#include "mcr/simulation/original_physics.hpp"
#include <bit>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: verifier fun_car_effect_movement_state.bin\n"; return 2; }
    std::ifstream input(argv[1], std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
    constexpr std::size_t size = 4U + 0xbb8U;
    if (!input || data.empty() || data.size() % size) return 2;
    const auto u32 = [&](std::size_t p) {
        const auto* b = reinterpret_cast<const unsigned char*>(data.data() + p);
        return std::uint32_t(b[0]) | std::uint32_t(b[1]) << 8U | std::uint32_t(b[2]) << 16U | std::uint32_t(b[3]) << 24U;
    };
    const auto f32 = [&](std::size_t p) { return std::bit_cast<float>(u32(p)); };
    const auto f64 = [&](std::size_t p) { return std::bit_cast<double>(std::uint64_t(u32(p)) | std::uint64_t(u32(p+4U)) << 32U); };
    std::size_t samples = 0, mismatches = 0, shifts = 0, shift_mismatches = 0;
    std::array<std::uint32_t, 72U> previous{};
    std::uint32_t previous_tick = 0U;
    for (std::size_t p = 0; p < data.size(); p += size) {
        const auto car = p + 4U;
        const auto tick = u32(p);
        if (samples && tick == previous_tick + 1U) {
            for (std::size_t i=1; i<24; ++i) {
                bool same = true;
                for (std::size_t j=0; j<3; ++j)
                    same &= u32(car+0x448U+i*12U+j*4U) == previous[(i-1U)*3U+j];
                ++shifts; shift_mismatches += !same;
            }
        }
        for (std::size_t i=0; i<72; ++i) previous[i] = u32(car+0x448U+i*4U);
        previous_tick = tick;
        mcr::simulation::OriginalVehicleState state;
        state.pos_x=f64(car+0x6f8U); state.pos_y=f64(car+0x700U); state.pos_z=f64(car+0x708U);
        state.yaw=f64(car+0x770U); state.pitch=f64(car+0x780U); state.roll=f64(car+0x788U);
        const auto point = mcr::simulation::original_low_health_emitter_source(state,
            {f32(car+0x5ecU), f32(car+0x5f0U), f32(car+0x5f4U)});
        for (std::size_t j=0; j<3; ++j)
            if (std::bit_cast<std::uint32_t>(point[j]) != u32(car+0x448U+j*4U)) ++mismatches;
        ++samples;
    }
    std::cout << "snapshots=" << samples << " coordinate_mismatches=" << mismatches
              << " shifted_entries=" << shifts << " shift_mismatches=" << shift_mismatches << '\n';
    return samples && shifts && !mismatches && !shift_mismatches ? 0 : 1;
}
