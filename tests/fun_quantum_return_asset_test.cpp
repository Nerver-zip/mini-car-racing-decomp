// Original prepared world-47 Quantumtorpedo trace: MCR-13-TERRAIN-COVERAGE.md,
// rounds 23-24, and the round-25 Plasma ground cue in MCR-13-COMBAT-PRESENTATION.md.
// Requires the hash-gated canonical DAT; the original is not run here.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/combat_cues.hpp"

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
constexpr std::size_t course_world = 47U;
constexpr std::size_t model_p0 = 0U;
constexpr std::size_t model_p1 = 0U;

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
    std::vector<std::byte> storage0;
    std::vector<std::byte> storage1;
    const auto view0 = load_model(model_p0, storage0);
    const auto view1 = load_model(model_p1, storage1);
    if (!view0 || !view1) {
        std::cerr << "FAIL: vehicle model payload\n";
        return 1;
    }

    const auto from_bits = [](std::uint64_t bits) {
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    };
    auto p0 = production_participant(0, model_p0, *view0);
    auto p1 = production_participant(1, model_p1, *view1);
    for (auto* p : {&p0, &p1}) {
        p->initial.pos_y = from_bits(0x3fe70ef0b4000001ULL);
        p->initial.yaw = from_bits(0x3ff921fb54524550ULL);
        p->initial.forward_x = from_bits(0xbdec306f72d00000ULL);
        p->initial.forward_y = 1.0;
        p->initial.car_active = true;
        p->script.assign(701U, CombatScriptInput{});
    }
    p0.initial.pos_x = from_bits(0x40014e028085fdcbULL);
    p1.initial.pos_x = from_bits(0x3ffc3a89010bfb96ULL);
    p0.front_weapon_ids = {7, -1, -1};
    p0.muzzle_half_extent = original_model_start_half_extent(*view0);
    p0.equipment.front[0] = {1U, 1U, 1U};
    for (std::uint64_t t = 504; t < 620; ++t) p0.script[t].fire_held[0] = true;
    CombatScenarioConfig config;
    config.participants = {p0, p1};
    CombatScenario scenario(course, config);
    for (std::uint64_t t = 0; t <= 594; ++t) {
        if (t == 499) scenario.probe_set_car_pose(0U, 5.0, 2.2, 0.269231, 1.570796, 0.0, 0.0);
        const auto& record = scenario.step();
        if (t == 562 || t == 563) {
            const auto& shots = scenario.shots(0U);
            check(shots.size() == 1U, "Quantumtorpedo remains live at the wall");
            if (shots.size() == 1U) {
                const auto& shot = shots[0];
                const double expected_y = t == 562 ? 3.3944478034973145 : 3.3652868270874023;
                check(std::fabs(shot.motion.position.y - expected_y) < 2e-5,
                      "projectile Y matches the original before/after the reflection");
                check(t == 562 ? shot.motion.direction.y > 0.0F : shot.motion.direction.y < 0.0F,
                      "projectile direction reverses at tick 563");
            }
        }
        if (t == 593) check(record.participants[0].health == 60, "owner health before return");
        if (t == 594) {
            check(record.participants[0].health == -40, "returning shot causes the observed owner health loss");
            check(record.hits.size() == 1U && record.hits[0].attacker == 0U &&
                      record.hits[0].victim == 0U && record.hits[0].weapon_id == 7 &&
                      record.hits[0].nominal_damage == 100,
                  "returning Quantumtorpedo records a 100-damage self-hit");
            check(scenario.shots(0U).empty(), "returning shot is removed at tick 594");
        }
    }
    // Round-25 original Plasma ground expiry and its positional enqueue at tick 586.
    p0.front_weapon_ids = {2, -1, -1};
    config.participants = {p0, p1};
    CombatScenario plasma(course, config);
    CombatCueLog cues;
    plasma.set_cue_sink(&cues);
    for (std::uint64_t t = 0; t <= 586; ++t) {
        if (t == 499) plasma.probe_set_car_pose(0U, 5.0, 2.2, 0.269231, 1.570796, 0.0, 0.0);
        plasma.step();
    }
    std::size_t ground_events = 0;
    for (const auto& event : cues.events()) {
        if (event.cue != mcr::audio::CombatCue::terrain_impact) continue;
        ++ground_events;
        const auto key = sound_for_cue_event(event);
        check(event.tick == 586U && event.weapon_id == 2 &&
                  event.terrain_reason == mcr::audio::TerrainExpiry::ground,
              "Plasma ground cue occurs at original tick 586");
        check(key && static_cast<std::uint16_t>(*key) == 397U,
              "Plasma ground cue resolves to original sound key 397");
        check(event.has_position && std::fabs(event.position[0] - 5.0F) < 2e-5F &&
                  std::fabs(event.position[1] - 5.40031004F) < 2e-5F,
              "Plasma ground cue position matches original enqueue");
    }
    check(ground_events == 1U && cues.dropped() == 0U,
          "exactly one Plasma terrain cue was emitted");
    {
        // Purchased Jumpjets on the world-47 ramp: original mcr13-r35-slope-jump-a.
        struct Sample { std::uint64_t tick; double x; double z; double vz; GroundContactState contact; };
        constexpr std::array<Sample, 10> samples{{
            {798, 4.415474987208236, 0.15631894767284393, 1.1912497580051422, GroundContactState::on_ground},
            {850, 5.164127824870856, 0.38544383140073885, -0.10875029365221654, GroundContactState::airborne},
            {870, 5.4232340222853495, 0.3269824683666229, 0.4822859037287049, GroundContactState::landing},
            {871, 5.434894805299131, 0.3307931842227504, 0.4572859027352941, GroundContactState::airborne},
            {889, 5.640797220794438, 0.3638266921043396, 0.2776940897026114, GroundContactState::landing},
            {893, 5.6842923676620805, 0.3711925745010376, 0.22044787295634183, GroundContactState::landing},
            {894, 5.695301087153899, 0.37305688858032227, 0.20917684425416366, GroundContactState::on_ground},
            {949, 6.478297247897434, 0.4956033229827881, 0.11785988631865228, GroundContactState::landing},
            {955, 6.567240863504085, 0.49933090806007385, 0.045185376027959905, GroundContactState::landing},
            {960, 6.636749570905553, 0.5, 0.0, GroundContactState::on_ground},
        }};
        auto jumper = production_participant(0, 0, *view0);
        jumper.engine_upgrade_level = jumper.tire_upgrade_level = jumper.armor_upgrade_level = 0;
        jumper.initial.pos_x = 0.0;
        jumper.initial.pos_y = 2.4;
        jumper.initial.yaw = 0.0;
        jumper.initial.forward_x = 1.0;
        jumper.initial.forward_y = 0.0;
        jumper.extra_id = 0;
        jumper.equipment.extra_remaining = 1U;
        jumper.script.resize(1001U);
        for (std::size_t t = 500; t < 1000; ++t) jumper.script[t].vehicle.throttle = 1.0F;
        for (std::size_t t = 798; t < 804; ++t) jumper.script[t].extra_held = true;
        CombatScenarioConfig jump_config;
        jump_config.participants = {jumper};
        CombatScenario jump(course, jump_config);
        std::size_t next = 0;
        for (std::uint64_t t = 0; t <= 1000; ++t) {
            jump.step();
            if (next == samples.size() || t != samples[next].tick) continue;
            const auto& car = jump.car(0U);
            check(std::abs(car.pos_x - samples[next].x) < 2e-6 &&
                      std::abs(car.pos_z - samples[next].z) < 2e-6 &&
                      std::abs(car.vel_z - samples[next].vz) < 2e-6 &&
                      car.contact_state == samples[next].contact,
                  "ramp Jumpjets match original landing at tick " + std::to_string(t));
            ++next;
        }
        check(next == samples.size() && jump.equipment(0U).extra_remaining == 0U,
              "ramp Jumpjets spend the charge and reach all landing samples");

        // Purchased downhill run, mcr13-r36-downhill-jump-a, starts on the plateau.
        constexpr std::array<Sample, 8> downhill{{
            {624, 5.506049225848842, 0.34100717306137085, 0.5511361658573151, GroundContactState::on_ground},
            {625, 5.48918787002857, 0.3453916411019034, 0.5261361648639044, GroundContactState::airborne},
            {670, 4.792686096147625, 0.3270676943576998, -0.5988638798395793, GroundContactState::airborne},
            {692, 4.489332205646379, 0.1688266396522522, -0.014636345859095286, GroundContactState::landing},
            {693, 4.475428470375203, 0.16849633676181464, -0.039636346852506034, GroundContactState::airborne},
            {712, 4.218386566452513, 0.12294215708971024, -0.21862546207870376, GroundContactState::landing},
            {716, 4.165511621492799, 0.11398779600858688, -0.281441390355849, GroundContactState::landing},
            {717, 4.152445940382975, 0.11177510023117065, -0.29207201339054123, GroundContactState::on_ground},
        }};
        jumper.initial.pos_x = 7.0;
        jumper.initial.pos_z = 0.5;
        jumper.initial.ground_z = 0.5;
        jumper.initial.yaw = 3.141593;
        jumper.initial.forward_x = -1.0;
        jumper.script.assign(901U, CombatScriptInput{});
        for (std::size_t t = 500; t < 850; ++t) jumper.script[t].vehicle.throttle = 1.0F;
        for (std::size_t t = 620; t < 626; ++t) jumper.script[t].extra_held = true;
        jump_config.participants = {jumper};
        CombatScenario descent(course, jump_config);
        next = 0;
        for (std::uint64_t t = 0; t <= 900; ++t) {
            descent.step();
            if (next == downhill.size() || t != downhill[next].tick) continue;
            const auto& car = descent.car(0U);
            check(std::abs(car.pos_x - downhill[next].x) < 2e-6 &&
                      std::abs(car.pos_z - downhill[next].z) < 2e-6 &&
                      std::abs(car.vel_z - downhill[next].vz) < 2e-6 &&
                      car.contact_state == downhill[next].contact,
                  "downhill Jumpjets match original landing at tick " + std::to_string(t));
            ++next;
        }
        check(next == downhill.size() && descent.equipment(0U).extra_remaining == 0U,
              "downhill Jumpjets spend the charge and reach all landing samples");
    }
    if (failures == 0) std::cout << "PASS: fun_quantum_return_asset\n";
    return failures == 0 ? 0 : 1;
}
