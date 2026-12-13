#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iostream>

namespace {

int failures = 0;

void expect(bool condition, const char* label, std::size_t model,
            int engine, int tire, int armor) {
    if (condition) return;
    ++failures;
    std::cerr << "FAIL " << label << " model=" << model
              << " engine=" << engine << " tire=" << tire
              << " armor=" << armor << '\n';
}

template <class T>
bool same_bits(T lhs, T rhs) {
    return std::bit_cast<std::array<std::byte, sizeof(T)>>(lhs) ==
           std::bit_cast<std::array<std::byte, sizeof(T)>>(rhs);
}

double expected_setup_speed(const mcr::simulation::OriginalVehicleParameters& p) {
    constexpr float slope_sine = std::bit_cast<float>(0x3eaf1d44U);
    const double accel_term =
        (static_cast<double>(slope_sine) * static_cast<double>(p.mass_scale) *
             static_cast<double>(p.gravity_scale) + p.top_speed) /
        120.0;
    double speed = 0.0;
    for (int i = 0; i < 400; ++i) {
        const double drag_term =
            (p.k_drag * speed * speed * speed + p.k_roll) / 120.0;
        speed = speed - drag_term + accel_term;
    }
    return speed;
}

bool same_public_model_fields(
    const mcr::simulation::OriginalVehicleParameters& lhs,
    const mcr::simulation::OriginalVehicleParameters& rhs) {
    return lhs.top_speed == rhs.top_speed && lhs.k_drag == rhs.k_drag &&
           lhs.k_roll == rhs.k_roll && lhs.max_lat_accel == rhs.max_lat_accel &&
           lhs.base_accel == rhs.base_accel &&
           lhs.steer_sensitivity == rhs.steer_sensitivity &&
           lhs.mass_scale == rhs.mass_scale &&
           lhs.gravity_scale == rhs.gravity_scale &&
           lhs.max_health == rhs.max_health &&
           lhs.setup_speed == rhs.setup_speed &&
           lhs.nominal_speed == rhs.nominal_speed;
}

} // namespace

int main() {
    using mcr::simulation::OriginalVehicleParameters;

    for (std::size_t model = 0; model < 8U; ++model) {
        for (int engine = 0; engine <= 5; ++engine) {
            for (int tire = 0; tire <= 5; ++tire) {
                for (int armor = 0; armor <= 5; ++armor) {
                    const auto ordinary = OriginalVehicleParameters::from_model_index(
                        model, engine, tire, armor);
                    const auto explicit_ordinary =
                        OriginalVehicleParameters::from_model_index(
                            model, engine, tire, armor, 0U);
                    const auto moon = OriginalVehicleParameters::from_model_index(
                        model, engine, tire, armor, 5U);

                    expect(same_public_model_fields(ordinary, explicit_ordinary),
                           "default theme is ordinary", model, engine, tire, armor);
                    expect(same_bits(moon.top_speed, ordinary.top_speed / 2.0),
                           "Moon top speed is halved", model, engine, tire, armor);
                    expect(same_bits(moon.k_drag, ordinary.k_drag / 3.0),
                           "Moon drag is divided by three", model, engine, tire, armor);
                    expect(same_bits(moon.k_roll, ordinary.k_roll / 4.0),
                           "Moon rolling resistance is divided by four",
                           model, engine, tire, armor);
                    expect(same_bits(moon.max_lat_accel,
                                     ordinary.max_lat_accel),
                           "Moon lateral limit is overwritten after upgrades",
                           model, engine, tire, armor);
                    expect(same_bits(moon.mass_scale, 0.2F),
                           "Moon mass scale is 0.2f", model, engine, tire, armor);
                    expect(same_bits(moon.gravity_scale, ordinary.gravity_scale),
                           "Moon gravity helper stays at 5.0f",
                           model, engine, tire, armor);
                    const double moon_gravity_product =
                        static_cast<double>(moon.mass_scale) * moon.gravity_scale;
                    const double ordinary_gravity_product =
                        static_cast<double>(ordinary.mass_scale) * ordinary.gravity_scale;
                    expect(std::abs(moon_gravity_product / ordinary_gravity_product -
                                    1.0 / 3.0) < 1e-7,
                           "Moon vertical gravity product is one-third of ordinary",
                           model, engine, tire, armor);
                    expect(same_bits(moon.base_accel, ordinary.base_accel),
                           "Moon leaves drive acceleration unchanged",
                           model, engine, tire, armor);
                    expect(moon.max_health == ordinary.max_health,
                           "Moon leaves armor health unchanged",
                           model, engine, tire, armor);
                    expect(same_bits(moon.setup_speed,
                                     expected_setup_speed(moon)),
                           "Moon setup solver uses adjusted fields",
                           model, engine, tire, armor);
                    expect(same_bits(moon.nominal_speed,
                                     static_cast<float>(moon.setup_speed) * 1.05F),
                           "Moon nominal speed follows setup solver",
                           model, engine, tire, armor);

                    for (const std::uint32_t theme : {1U, 9U}) {
                        const auto other = OriginalVehicleParameters::from_model_index(
                            model, engine, tire, armor, theme);
                        expect(same_public_model_fields(ordinary, other),
                               "non-Moon themes keep ordinary values",
                               model, engine, tire, armor);
                    }
                }
            }
        }
    }

    if (failures != 0) {
        std::cerr << "mcr_championship_moon_test: " << failures << " failures\n";
        return 1;
    }
    std::cout << "mcr_championship_moon_test passed (8 models x 6^3 upgrade rows)\n";
    return 0;
}
