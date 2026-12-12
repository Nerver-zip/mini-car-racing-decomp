// Asset-gated regression for the Fun pickup replacement (FUN_00422e00, MCR-13).
//
// Observed in two isolated Original runs on world 41 (QA shim, read-only traces):
//   mcr13-r38-ammo-pickup-a: Ammo Up collected at tick 650 (key 419), replacement
//     key 423 at tick 650 at (x, y) bits (0xc052ce91, 0x40884352). The post-update
//     fun_state RNG (state, call count) is 0xdfc5a7f0/156 at tick 649 and
//     0x139a43b4/160 at tick 650: exactly four draws for the replacement.
//   mcr13-r37-armor-pickup-a: Armor Up collected at tick 500 (key 420), replacement
//     key 423 at (0x40619785, 0xc0aee190); RNG 0x7c700ca6/104 at tick 499 and
//     0x5447014a/108 at tick 500.
// Runs mcr13-pickup-route-d and mcr13-pickup-route-f (natural drive-overs, analysis/qa_harness/fun_pickup_route_driver.py)
// add five more key-423 replacements (armor at 2098, 3858, 1777; ammo at 3178, 1011). Each
// replacement consumed exactly four RNG draws, so one placement attempt was accepted.
// The car poses are the post-update telemetry poses of the same ticks.
//
// The test starts from the captured pre-replacement RNG state, runs the native
// place_fun_refill on the canonical world-41 course and checks the float bit patterns
// of the placement, the RNG state and the number of draws. Z is not in the audio trace
// and is not compared. Skips with status 77 when the canonical DAT is absent.

#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/fun_refill_placement.hpp"
#include "mcr/simulation/original_object_contact.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <variant>
#include <vector>

namespace {

struct ReplacementCapture {
    const char* name;
    std::uint32_t rng_before;
    std::uint32_t rng_after;
    std::uint32_t calls_before;
    std::uint32_t calls_after;
    mcr::formats::AsphaltDuellCoursePoint car;
    std::uint32_t x_bits;
    std::uint32_t y_bits;
};

constexpr std::array<ReplacementCapture, 7> kCaptures{{
    {"r38-ammo-tick650", 0xdfc5a7f0U, 0x139a43b4U, 156U, 160U,
     {4.855694770812988F, -6.929471492767334F, 0.009791666434870826F},
     0xc052ce91U, 0x40884352U},
    {"r37-armor-tick500", 0x7c700ca6U, 0x5447014aU, 104U, 108U,
     {-1.3722845737303315F, -1.5019881551287062F, 0.0F},
     0x40619785U, 0xc0aee190U},
    {"pickup-d-armor-tick2098", 0x2e7a7453U, 0x884adf07U, 141U, 145U,
     {6.108387394070361F, -4.68309901786033F, 0.0F},
     0xc09fb8d1U, 0x4086372fU},
    {"pickup-d-ammo-tick3178", 0x884adf07U, 0xc1e0e1fbU, 145U, 149U,
     {3.1007852367305375F, -7.890594915886009F, 0.0F},
     0xbfbc849aU, 0x40ba1c64U},
    {"pickup-d-armor-tick3858", 0xc1e0e1fbU, 0x7050112fU, 149U, 153U,
     {-0.02107110462574662F, -6.81539870166865F, 0.0F},
     0x40a9a358U, 0xbeb51fcfU},
    {"pickup-f-ammo-tick1011", 0x219e13b8U, 0x8efaddfcU, 137U, 141U,
     {6.039859564938024F, -4.564101261167082F, 0.0F},
     0x3fc014f6U, 0xc0eab060U},
    {"pickup-f-armor-tick1777", 0x8efaddfcU, 0x56481d80U, 141U, 145U,
     {2.323919063086327F, -5.642268376339512F, 0.0F},
     0xc0a50f77U, 0x3dc4f2a3U},
}};

std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }

} // namespace

// Captured natural Armor Up contact (run mcr13-pickup-route-f, tick 1777; key 420 at the
// object's stored position). Model 0 parameters as in fun_flag_world_test.cpp. Tick 1776 is
// outside the contact ellipse by 0.0075 and tick 1777 inside by 0.0009, so float32 telemetry
// rounding cannot flip either result. The natural Ammo Up contact at tick 1011 lies within
// 5e-10 of the vertical window and is deliberately not pinned here.
bool check_captured_armor_contact() {
    mcr::simulation::OriginalVehicleParameters params{};
    params.bounding_radius = 0.0452568382F;
    params.aspect_scale = 0.5072847605F;
    mcr::simulation::OriginalVehicleState car{};
    car.car_active = true;
    car.forward_x = -2.0510342851735343e-10;
    car.forward_y = 1.0;
    car.yaw = 1.570796327;
    car.pitch = 0.0;
    car.roll = 0.0;
    constexpr float kObjectX = 2.338226318359375F;
    constexpr float kObjectY = -5.45842170715332F;
    constexpr float kObjectZ = 0.0F;
    car.pos_x = 2.323720182529445;
    car.pos_y = -5.658968529013203;
    car.pos_z = 0.0;
    const bool tick1776 = mcr::simulation::original_object_contact(car, params, kObjectX, kObjectY,
                                                                   kObjectZ, 0.05);
    car.pos_x = 2.323919063086327;
    car.pos_y = -5.642268376339512;
    const bool tick1777 = mcr::simulation::original_object_contact(car, params, kObjectX, kObjectY,
                                                                   kObjectZ, 0.05);
    if (tick1776 || !tick1777) {
        std::cerr << "FAIL armor contact: expected no contact at 1776 and contact at 1777\n";
        return false;
    }
    std::cout << "armor contact tick 1776 no, tick 1777 yes (captured pose)\n";
    return true;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    if (!check_captured_armor_contact()) return 1;
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != 475009693U || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, 475009693U);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    const auto extent = index->entry(41U);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
        std::cerr << "FAIL: course 41 extent\n";
        return 1;
    }
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
        std::cerr << "FAIL: course 41 read\n";
        return 1;
    }
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) {
        std::cerr << "FAIL: course 41 decode\n";
        return 1;
    }
    const auto world = mcr::simulation::CourseCollisionWorld::from_course_payload(*course);

    int failures = 0;
    for (const auto& capture : kCaptures) {
        std::uint32_t rng = capture.rng_before;
        const std::array<mcr::formats::AsphaltDuellCoursePoint, 1> cars{capture.car};
        const auto placed = mcr::simulation::place_fun_refill(world, cars, rng);
        if (!placed) {
            std::cerr << "FAIL " << capture.name << ": no placement\n";
            ++failures;
            continue;
        }
        const auto x = bits(placed->position.x);
        const auto y = bits(placed->position.y);
        std::cout << capture.name << " face=" << placed->face_index << " x=0x" << std::hex << x
                  << " y=0x" << y << " rng=0x" << rng << std::dec << '\n';
        if (x != capture.x_bits || y != capture.y_bits) {
            std::cerr << "FAIL " << capture.name << ": placement bits differ from key 423\n";
            ++failures;
        }
        if (rng != capture.rng_after) {
            std::cerr << "FAIL " << capture.name << ": RNG after placement differs\n";
            ++failures;
        }
        const auto draws = capture.calls_after - capture.calls_before;
        if (draws != 4U) {
            std::cerr << "FAIL " << capture.name << ": expected four draws\n";
            ++failures;
        }
    }
    if (failures != 0) return 1;
    std::cout << "PASS: pickup replacement placement matches captured key-423 positions and RNG\n";
    return 0;
}
