// What the viewer can see of a finished course.
#pragma once

#include "scene.hpp"

#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>

namespace studio {

// Where the course hides cars from the viewer, read from the finished file.
class Screen {
  public:
    explicit Screen(std::span<const std::byte> course) {
        auto map = mcr::render::decode_native_visibility_map(course);
        if (!map) throw std::runtime_error("the game cannot read the hidden places");
        map_ = std::move(*map);
        const auto word = [&](std::size_t at) {
            std::uint32_t v{};
            std::memcpy(&v, course.subspan(at, 4).data(), 4);
            return v;
        };
        const std::size_t tables = word(20) + std::size_t{4} * word(24);
        const std::size_t geometry = tables - 0xf8 + word(tables + 4);
        const std::size_t heights = geometry + 0x104 + std::size_t{28} * word(geometry + 0x100);
        const std::size_t end = heights + 4 + std::size_t{4} * word(heights) * word(heights);
        camera_.origin = {-std::bit_cast<float>(word(end)), std::bit_cast<float>(word(end + 4))};
    }
    // Little or nothing of a car can be seen.
    [[nodiscard]] bool hides(const mcr::simulation::OriginalVehicleState &car) const {
        const Frame f = place({static_cast<float>(car.pos_x), static_cast<float>(car.pos_y),
                               static_cast<float>(car.pos_z)},
                              static_cast<float>(car.yaw));
        const int mask = car.current_layer > 0 ? 4 : 6;
        int covered = 0;
        for (const float along : {-.18F, -.09F, 0.F, .09F, .18F})
            for (const float up : {.02F, .06F, .1F})
                covered += (code(camera_.pixel(f.at({along, 0, up}))) & mask) != 0;
        return covered >= 10; // of 15
    }

    [[nodiscard]] bool hides(V p, int layer) const {
        return (code(camera_.pixel(p)) & (layer > 0 ? 4 : 6)) != 0;
    }
    // What the course says about one pixel of its picture.
    [[nodiscard]] int code(P2 pixel) const {
        const int x = static_cast<int>(pixel.x), y = static_cast<int>(pixel.y);
        const int column = x / 32 - map_.min_x, row = y / 32 - map_.origin_y;
        if (column < 0 || row < 0 || static_cast<std::size_t>(column) >= map_.stride) return 0;
        const auto i =
            static_cast<std::size_t>(row) * map_.stride + static_cast<std::size_t>(column);
        if (i >= map_.cells.size()) return 0;
        const auto &cell = map_.cells[i];
        if (cell.code != -1) return cell.code;
        for (const auto &span : cell.spans)
            if (span.row == y % 32 && (span.start_and_code & 31) <= x % 32 &&
                x % 32 < (span.end_and_final & 127))
                return span.start_and_code >> 5;
        return 0;
    }

  private:
    mcr::render::NativeVisibilityMap map_;
    Camera camera_;
};

} // namespace studio
