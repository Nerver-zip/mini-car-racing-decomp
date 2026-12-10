// Compare the portable contact output with the original call-through capture.
#include "mcr/simulation/fun_projectile.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<char> data{std::istreambuf_iterator<char>(f), {}};
    if (data.size() != 4U * 124U) return 2;
    auto u32 = [&](std::size_t p) { std::uint32_t v; std::memcpy(&v, data.data() + p, 4); return v; };
    auto f32 = [&](std::size_t p) { return std::bit_cast<float>(u32(p)); };
    auto f64 = [&](std::size_t p) { double v; std::memcpy(&v, data.data() + p, 8); return v; };
    std::size_t mismatch = 0;
    for (std::size_t o = 0; o < data.size(); o += 124U) {
        const auto tick = u32(o);
        if ((tick != 518U && tick != 596U) || u32(o + 8U) != 1U ||
            std::abs(f32(o + 80U)) > 0.1F || std::abs(f32(o + 84U)) > 0.1F || f32(o + 88U) < 0.99F)
            return 2; // The boolean uses an upright approximation; only the local point is compared.
        mcr::simulation::OriginalVehicleState car{};
        car.car_active = true;
        car.pos_x = f64(o + 40U); car.pos_y = f64(o + 48U); car.pos_z = f64(o + 56U);
        car.forward_x = f64(o + 64U); car.forward_y = f64(o + 72U);
        mcr::simulation::OriginalVehicleParameters params{};
        params.bounding_radius = f32(o + 92U); params.aspect_scale = f32(o + 96U);
        mcr::formats::AsphaltDuellCoursePoint prev{f32(o + 16U), f32(o + 20U), f32(o + 24U)};
        mcr::formats::AsphaltDuellCoursePoint cur{f32(o + 28U), f32(o + 32U), f32(o + 36U)}, out{};
        if (!mcr::simulation::original_projectile_vehicle_contact(car, params, prev, cur, &out)) return 1;
        const float coords[] = {out.x, out.y, out.z};
        for (std::size_t i = 0; i < 3U; ++i) mismatch += std::bit_cast<std::uint32_t>(coords[i]) != u32(o + 112U + i * 4U);
        std::cout << "tick=" << tick << " local=" << out.x << ',' << out.y << ',' << out.z << '\n';
    }
    std::cout << "points=4 coordinates=12 mismatched_bits=" << mismatch << '\n';
    return mismatch ? 1 : 0;
}
