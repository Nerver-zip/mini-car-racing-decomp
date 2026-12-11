// MCR-13 engine-level driving regression on the canonical course (world 41), model 4 (Van).
//
// Observed reference: mcr13-nitro-m4-e3-a (round 19, fun_upgrade_runtime.py --model 4 --motor 3,
// throttle 500..900). The Nitro press in that run did not register (no fun_extra.bin, and
// observed_special reports nothing bought), so the recorded motion is a plain engine-level-3
// drive. The native replay of that drive with the Nitro bit removed is exact over 900 ticks
// (fun_drive_compare, levels 3,0,0, no extra; worst error 1e-6 in vx, 0 elsewhere).
// With FUN_EXTRA_DIK=0x39 in the shim config the press registers: mcr13-v5-nitro-m4-e3-b and
// mcr13-v5-jump-m3-e3-b consume the charge at tick 504, and the boosted runs are pinned below.
//
// Observed Original rows (telemetry, float32 precision, speed = planar |v|):
//   * tick 0: pose x 5.482646471256892, y -2.4862428307533264, yaw 1.570796327 (exact bits pinned below);
//   * tick 550: speed 1.727496, y -2.127229, x 5.482646;
//   * tick 600: speed 2.599411, y -1.181101, x 5.482646;
//   * health 100 until tick 636, 92 from 636, 90 from 681 (cause not identified in this run).
// The test runs CombatScenario with the same grid pose, engine level 3 and throttle span, and
// checks those rows. It is native-only evidence against the recorded rows; the Original is not run.
// The canonical DAT (argv[1]) is required; the test exits with status 77 when it is absent.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_scenario.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

constexpr std::uint32_t dat_size = 475009693U;
constexpr std::size_t course_world = 41U;
constexpr std::size_t model_van = 4U;   // Van, engine level 3 in the observed run
constexpr std::size_t model_micro = 0U; // second car, parked far from the track of P0
constexpr std::size_t model_pickup = 3U; // Pickup, engine 3 in the Jumpjets capture
constexpr std::uint64_t end_tick = 900U;
constexpr std::uint64_t throttle_start = 500U;  // manifest key span 500:900 (throttle held on [500, 900))
constexpr int engine_level = 3;
constexpr double tolerance = 2e-5;

double from_bits(std::uint64_t bits) {
    double value = 0.0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool load_bytes(std::ifstream& file, std::size_t offset, std::vector<std::byte>& out) {
    file.clear();
    file.seekg(static_cast<std::streamoff>(offset));
    return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()),
                                       static_cast<std::streamsize>(out.size())));
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != dat_size || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    int failures = 0;
    const auto check = [&](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << "\n";
            ++failures;
        }
    };

    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    const auto course_extent = index->entry(course_world);
    if (!course_extent ||
        course_extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
        std::cerr << "FAIL: course extent\n";
        return 1;
    }
    std::vector<std::byte> course_bytes(course_extent->length);
    check(load_bytes(file, course_extent->offset, course_bytes), "course read");
    const auto decoded_course = mcr::formats::decode_asphalt_duell_course_payload(course_bytes);
    const auto* course_view =
        std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded_course);
    if (!course_view || !course_view->has_face_grid) {
        std::cerr << "FAIL: course decode\n";
        return 1;
    }
    const auto course = CourseCollisionWorld::from_course_payload(*course_view);

    const auto load_model = [&](std::size_t model_index, std::vector<std::byte>& storage)
        -> std::optional<mcr::formats::AsphaltDuellMeshPayloadView> {
        const auto resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(model_index, 8);
        if (!resource) return std::nullopt;
        const auto extent = index->entry(*resource);
        if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size)
            return std::nullopt;
        storage.assign(extent->length, std::byte{});
        if (!load_bytes(file, extent->offset, storage)) return std::nullopt;
        const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(storage);
        const auto* view = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
        if (!view) return std::nullopt;
        return *view;
    };
    std::vector<std::byte> storage_van;
    std::vector<std::byte> storage_micro;
    std::vector<std::byte> storage_pickup;
    const auto view_van = load_model(model_van, storage_van);
    const auto view_micro = load_model(model_micro, storage_micro);
    const auto view_pickup = load_model(model_pickup, storage_pickup);
    if (!view_van || !view_micro || !view_pickup) {
        std::cerr << "FAIL: vehicle model payload\n";
        return 1;
    }

    // Grid pose of P0 (exact bit patterns of the observed run's tick-0 telemetry, facing +Y).
    CombatParticipantSpec p0 = production_participant(0, model_van, *view_van);
    p0.engine_upgrade_level = engine_level;
    p0.tire_upgrade_level = 0;
    p0.armor_upgrade_level = 0;
    p0.initial.pos_x = from_bits(0x4015ee3ae0665008ULL);
    p0.initial.pos_y = from_bits(0xc003e3d348000000ULL);
    p0.initial.pos_z = 0.0;
    p0.initial.ground_z = 0.0;
    p0.initial.yaw = from_bits(0x3ff921fb54524550ULL);
    p0.initial.forward_x = from_bits(0xbdec306f72d00000ULL);
    p0.initial.forward_y = from_bits(0x3ff0000000000000ULL);
    p0.initial.car_active = true;
    p0.script.assign(end_tick + 1U, CombatScriptInput{});
    for (std::uint64_t t = throttle_start; t < end_tick; ++t) p0.script[t].vehicle.throttle = 1.0F;

    // P1 is a parked Micro far from the track, so it cannot touch P0 (no car-to-car step).
    CombatParticipantSpec p1 = production_participant(1, model_micro, *view_micro);
    p1.engine_upgrade_level = 0;
    p1.tire_upgrade_level = 0;
    p1.armor_upgrade_level = 0;
    p1.initial.pos_x = -7.0;
    p1.initial.pos_y = 2.4;
    p1.initial.pos_z = 0.5;
    p1.initial.ground_z = 0.5;
    p1.initial.yaw = 1.570796;
    p1.initial.forward_x = 0.0;
    p1.initial.forward_y = 1.0;
    p1.initial.car_active = true;
    p1.script.assign(end_tick + 1U, CombatScriptInput{});

    CombatScenarioConfig config;
    config.participants = {p0, p1};
    CombatScenario scenario(course, config);

    std::optional<double> y_550;
    std::optional<double> speed_550;
    std::optional<double> y_600;
    std::optional<double> speed_600;
    std::optional<double> x_600;
    std::optional<std::int32_t> health_600;
    std::optional<std::int32_t> health_690;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = scenario.step();
        const auto& sample = record.participants[0];
        const double speed = std::hypot(sample.velocity[0], sample.velocity[1]);
        if (record.tick == 550U) {
            y_550 = sample.position[1];
            speed_550 = speed;
        }
        if (record.tick == 600U) {
            y_600 = sample.position[1];
            x_600 = sample.position[0];
            speed_600 = speed;
            health_600 = sample.health;
        }
        if (record.tick == 690U) health_690 = sample.health;
    }

    check(y_550 && std::fabs(*y_550 - (-2.127229)) < tolerance,
          "engine 3 drive: P0 y at tick 550 matches the observed row (-2.127229)");
    check(speed_550 && std::fabs(*speed_550 - 1.727496) < tolerance,
          "engine 3 drive: P0 planar speed at tick 550 matches the observed row (1.727496)");
    check(y_600 && std::fabs(*y_600 - (-1.181101)) < tolerance,
          "engine 3 drive: P0 y at tick 600 matches the observed row (-1.181101)");
    check(speed_600 && std::fabs(*speed_600 - 2.599411) < tolerance,
          "engine 3 drive: P0 planar speed at tick 600 matches the observed row (2.599411)");
    check(x_600 && std::fabs(*x_600 - 5.482646) < tolerance,
          "engine 3 drive: P0 holds x 5.482646 along the straight");
    check(health_600 && *health_600 == 100, "engine 3 drive: P0 health is 100 at tick 600");
    check(health_690 && *health_690 == 90, "engine 3 drive: P0 health is 90 at tick 690 (observed 90 from 681)");

    // Nitro boost (MCR-13 scenario 5, capture mcr13-v5-nitro-m4-e3-b): the same drive with the
    // Nitro extra (ID 1, garage charge 1) and its key held over the original poll span 500..505.
    // The Original consumes the charge at tick 504 (fun_extra.bin: live charge 1 -> 0) and its
    // boosted planar speed is 2.785621 at 550 and 3.348056 at 600, against 1.727496 and
    // 2.599411 without the boost. fun_drive_compare replays the same run exactly (worst 1e-6).
    CombatParticipantSpec p0_nitro = p0;
    p0_nitro.extra_id = 1;
    p0_nitro.equipment.extra_remaining = 1U;
    for (std::uint64_t t = 500U; t < 506U; ++t) p0_nitro.script[t].extra_held = true;
    CombatScenarioConfig nitro_config;
    nitro_config.participants = {p0_nitro, p1};
    CombatScenario nitro_scenario(course, nitro_config);
    std::optional<double> nitro_speed_550;
    std::optional<double> nitro_speed_600;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = nitro_scenario.step();
        const auto& sample = record.participants[0];
        const double speed = std::hypot(sample.velocity[0], sample.velocity[1]);
        if (record.tick == 550U) nitro_speed_550 = speed;
        if (record.tick == 600U) nitro_speed_600 = speed;
    }
    check(nitro_speed_550 && std::fabs(*nitro_speed_550 - 2.785621) < tolerance,
          "nitro boost: P0 planar speed at tick 550 matches the Original (2.785621)");
    check(nitro_speed_600 && std::fabs(*nitro_speed_600 - 3.348056) < tolerance,
          "nitro boost: P0 planar speed at tick 600 matches the Original (3.348056)");

    // Jumpjets (MCR-13 scenario 5, capture mcr13-v5-jump-m3-e3-b): Pickup (model 3) at engine
    // level 3, Jumpjets ID 0, charge 1, key held over 500..505. The Original consumes the charge at
    // tick 504; its planar speed is 0.087567 at 550 and 0.085875 at 600. fun_drive_compare replays
    // the run exactly (worst 7e-7 in vx).
    CombatParticipantSpec p0_jump = production_participant(0, model_pickup, *view_pickup);
    p0_jump.engine_upgrade_level = engine_level;
    p0_jump.tire_upgrade_level = 0;
    p0_jump.armor_upgrade_level = 0;
    p0_jump.initial = p0.initial;
    p0_jump.script = p0.script;
    p0_jump.extra_id = 0;
    p0_jump.equipment.extra_remaining = 1U;
    for (std::uint64_t t = 500U; t < 506U; ++t) p0_jump.script[t].extra_held = true;
    CombatScenarioConfig jump_config;
    jump_config.participants = {p0_jump, p1};
    CombatScenario jump_scenario(course, jump_config);
    std::optional<double> jump_speed_550;
    std::optional<double> jump_speed_600;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = jump_scenario.step();
        const auto& sample = record.participants[0];
        const double speed = std::hypot(sample.velocity[0], sample.velocity[1]);
        if (record.tick == 550U) jump_speed_550 = speed;
        if (record.tick == 600U) jump_speed_600 = speed;
    }
    check(jump_speed_550 && std::fabs(*jump_speed_550 - 0.087567) < tolerance,
          "jumpjets: P0 planar speed at tick 550 matches the Original (0.087567)");
    check(jump_speed_600 && std::fabs(*jump_speed_600 - 0.085875) < tolerance,
          "jumpjets: P0 planar speed at tick 600 matches the Original (0.085875)");

    if (failures == 0) std::cout << "PASS: fun upgrade drive (model 4 Nitro boost, model 3 Jumpjets, engine level 3)\n";
    return failures == 0 ? 0 : 1;
}
