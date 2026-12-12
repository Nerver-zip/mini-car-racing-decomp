// Compare a prepared original target's plume ring against the live native latch.
#include "mcr/simulation/fun_low_health_latch.hpp"
#include <bit>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: verifier fun_car_effect_step_state.bin\n"; return 2; }
    std::ifstream input(argv[1], std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
    constexpr std::size_t size = 4U + 0xbb8U;
    if (!input || data.empty() || data.size() % size) return 2;
    const auto u32 = [&](std::size_t p) {
        const auto* b = reinterpret_cast<const unsigned char*>(data.data() + p);
        return std::uint32_t(b[0]) | std::uint32_t(b[1]) << 8U | std::uint32_t(b[2]) << 16U | std::uint32_t(b[3]) << 24U;
    };
    mcr::simulation::FunLowHealthLatch native;
    // r119 trace: impact calls at tick 518 precede the first plume draw.
    std::uint32_t rng = 0xa2974c77U;
    std::size_t samples = 0, mismatch = 0;
    for (std::size_t p = 0; p < data.size(); p += size) {
        const auto tick = u32(p); const auto car = p + 4U;
        if (tick != 510U + samples) { std::cerr << "nonconsecutive ticks\n"; return 2; }
        native.tick(std::bit_cast<std::int32_t>(u32(car + 0x908U)), data[car + 0x795U] != 0, &rng,
                    static_cast<std::uint8_t>(data[car + 0x7b8U]));
        if (static_cast<std::uint32_t>(native.particle_cursor()) != u32(car + 0x2ecU) ||
            static_cast<std::uint32_t>(native.presentation_countdown()) != u32(car + 0x2f0U) ||
            native.latched() != (data[car + 0xa14U] != 0)) ++mismatch;
        for (std::size_t i = 0; i < native.particles().size(); ++i) {
            const auto& particle = native.particles()[i]; const auto at = car + i*28U;
            const auto age = static_cast<std::uint16_t>(static_cast<unsigned char>(data[at + 24U]) |
                                                        static_cast<unsigned char>(data[at + 25U]) << 8U);
            if (particle.active != (data[at + 27U] != 0) ||
                static_cast<std::uint16_t>(particle.age) != age) ++mismatch;
            if (particle.active) {
                if (particle.layer != static_cast<std::uint8_t>(data[at + 26U])) ++mismatch;
                for (std::size_t axis = 0; axis < 3; ++axis)
                    if (!particle.velocity_known || std::bit_cast<std::uint32_t>(particle.velocity[axis]) != u32(at + 12U + axis*4U)) ++mismatch;
            }
        }
        ++samples;
    }
    std::cout << "ticks=" << samples << " ring_state_mismatches=" << mismatch << '\n';
    return samples && !mismatch ? 0 : 1;
}
