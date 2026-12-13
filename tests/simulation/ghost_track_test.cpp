#include "mcr/render/native_ghost_blend.hpp"
#include "mcr/simulation/ghost_track.hpp"

#include <cmath>
#include <iostream>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAILED: " << what << '\n';
        ++failures;
    }
}

[[nodiscard]] bool near(float a, float b) { return std::abs(a - b) < 1.0e-5F; }

[[nodiscard]] mcr::simulation::GhostRecord at(std::int16_t x) {
    mcr::simulation::GhostRecord record;
    record.position = {x, 0, 0};
    record.layer = 0U;
    return record;
}

void run(mcr::simulation::GhostTrack& track, std::uint64_t ticks, std::int16_t base) {
    track.begin_race();
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        // The last tick of each group of four must win.
        track.record(tick, at(static_cast<std::int16_t>(base + 100 * (tick / 4) +
                                                        (tick % 4 == 3 ? 0 : 7))));
    }
}

}  // namespace

int main() {
    using namespace mcr::simulation;
    {
        OriginalVehicleState car;
        car.pos_x = 1.5;
        car.pos_y = -2.25;
        car.forward_x = 1.0;
        car.yaw = 1.5707963705062866;
        car.surface_material = 1;
        auto record = encode_ghost_record(car, 0.25F);
        check(record.position[0] == 1250 && record.position[1] == -2250, "anchor thousandths");
        check(record.yaw == 0U && record.layer == 1U, "heading and layer");
        car.yaw = 0.0;  // a quarter turn below the reference wraps
        check(encode_ghost_record(car, 0.0F).yaw == 0xc1U, "negative heading byte");
        car.car_active = false;
        check(encode_ghost_record(car, 0.0F).layer == 0xffU, "destroyed marker");
    }
    {
        GhostTrack track;
        run(track, 40U, 0);
        check(!track.has_ghost() && !track.sample(0U), "no ghost before race again");
        check(track.promote_on_race_again(5000), "first finished run is kept");
        // Last tick 39, saved end index 9: records 0..8 are played.
        check(near(track.sample(4U)->position[0], 0.1F), "last tick of a group wins");
        check(near(track.sample(6U)->position[0], 0.15F), "position interpolation");
        check(near(track.sample(32U)->position[0], 0.8F), "last played record");
        check(near(track.sample(35U)->position[0], 0.8F), "no interpolation at the end");
        check(near(track.sample(100'000U)->position[0], 0.8F), "ghost stays at the end");

        run(track, 40U, 5000);
        check(!track.promote_on_race_again(5000), "equal time does not replace");
        check(!track.promote_on_race_again(5001), "slower time does not replace");
        check(near(track.sample(0U)->position[0], 0.0F), "best kept");
        check(track.promote_on_race_again(4999), "faster time replaces");
        check(near(track.sample(0U)->position[0], 5.0F), "replaced");

        run(track, 8U, 0);  // restart without finishing
        check(near(track.sample(32U)->position[0], 5.8F), "restart keeps the ghost");
    }
    {
        GhostTrack track;
        track.begin_race();
        for (std::uint64_t tick = 0; tick < 16U; ++tick)
            track.record(tick, tick / 4 == 1 ? GhostRecord{} : at(1000));
        track.promote_on_race_again(100);
        check(!track.sample(4U), "destroyed record draws nothing");
        check(near(track.sample(2U)->position[0], 1.0F), "no interpolation into a marker");
        check(track.sample(8U).has_value(), "reappears with the respawned car");
        track.record(kGhostCapacity * 4U + 40U, at(1));  // beyond the buffer
        check(track.promote_on_race_again(99), "over-long run accepted");
        check(!track.sample(1'000'000U), "over-long run is bounded");
    }
    {
        using mcr::render::native_opaque_car_2x2_rgb565;
        check(native_opaque_car_2x2_rgb565({0U, 0U, 0U, 0U}, 0x1234U) == 0x1234U,
              "opaque controlled car preserves uncovered background");
        check(native_opaque_car_2x2_rgb565({0xffffU, 0xffffU, 0xffffU, 0xffffU}, 0U) == 0xffffU,
              "controlled car remains opaque");
        check(native_opaque_car_2x2_rgb565({0xf800U, 0U, 0U, 0U}, 0U) == 0x3800U,
              "controlled car resolves edge coverage");
        using mcr::render::native_ghost_rgb565;
        check(native_ghost_rgb565(0U, 0U, 0x1234U) == 0x1234U, "uncovered pair");
        check(native_ghost_rgb565(0xffffU, 0xffffU, 0x0000U) == 0x7befU, "half white");
        // One covered sample: three quarters background.
        check(native_ghost_rgb565(0xf800U, 0U, 0x0000U) == 0x3800U, "single sample");
        static_assert(native_ghost_rgb565(0x001fU, 0x001fU, 0x001fU) == 0x001fU);

        using mcr::render::native_ghost_2x2_rgb565;
        check(native_ghost_2x2_rgb565({0U, 0U, 0U, 0U}, 0x1234U) == 0x1234U,
              "uncovered quad");
        check(native_ghost_2x2_rgb565(
                  {0xffffU, 0xffffU, 0xffffU, 0xffffU}, 0x0000U) == 0x7befU,
              "half white quad");
        // One covered sample of four: seven eighths background.
        check(native_ghost_2x2_rgb565({0xf800U, 0U, 0U, 0U}, 0x0000U) == 0x1800U,
              "single sample of four");
    }
    return failures == 0 ? 0 : 1;
}
