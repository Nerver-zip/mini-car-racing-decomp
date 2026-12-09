// MCR-13 two-car EMP-Missile regression on the canonical course (world 41).
//
// Observed reference: the garage-purchase pilot mcr13-emp-m4-a (Fun Deathmatch,
// 2026-12-07). P0 bought EMP-Missile on the Van (model 4) with a prepared pose facing
// a parked P1 (Micro, model 0); the original fired on the 6-tick poll at tick 504.
// The constants below are the observed rows of that run (not the raw capture):
//   * P0 ammunition 1 -> 0 at tick 504; the missile is at x 5.337374687 at tick 504
//     and x 4.912374973 at tick 528 (slot 0);
//   * P1 loses 10 health at tick 529 (60 -> 50), source 0;
//   * the EMP flag (+0xa1c) is set at 529 with counter 360 (+0xa20) and is cleared
//     after tick 889 (mask 0 at 890);
//   * P1 planar vx is -0.355348354878 at tick 530 and -0.338957334655 at 531 (the
//     post-impact decay, native with zero upgrade levels as in the purchase profile).
// The test runs CombatScenario with the same initial conditions and checks those rows.
// It is native-only evidence against the observed rows; the original is not run.
// The canonical DAT (argv[1]) is required; the test exits with status 77 when absent.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_refill_world.hpp"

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
constexpr std::size_t model_p0 = 4U;  // Transporter (Van), EMP-Missile on models 4-6
constexpr std::size_t model_p1 = 0U;  // Micro, health 60 at armor level 0
constexpr std::uint64_t fire_tick = 504U;  // key 500 acts at the 6-tick poll
constexpr std::uint64_t hold_until = 506U;
constexpr std::uint64_t end_tick = 900U;
constexpr std::uint32_t emp_duration = 360U;

// Upgrade levels (engine, tire, armor) of both cars: none bought in the purchase profile.
constexpr int upgrade_engine = 0;
constexpr int upgrade_tire = 0;
constexpr int upgrade_armor = 0;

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
    std::vector<std::byte> storage2;
    const auto view0 = load_model(model_p0, storage0);
    const auto view1 = load_model(model_p1, storage1);
    const auto view2 = load_model(2U, storage2);
    if (!view0 || !view1 || !view2) {
        std::cerr << "FAIL: vehicle model payload\n";
        return 1;
    }

    // Initial state from the pilot's pose trace (exact double bit patterns).
    const auto from_bits = [](std::uint64_t bits) {
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    };
    const double p0_pos_x = from_bits(0x4015ee3ac0c62e4dULL);
    const double p0_pos_y = from_bits(0xc0038382a12f9011ULL);
    const double p0_fx = from_bits(0xbff0000000000000ULL);  // -1.0, prepared facing P1
    const double p0_fy = from_bits(0xbdfc306f72d00000ULL);
    const double p1_pos_x = from_bits(0x4013691c2042fee5ULL);
    const double p1_pos_y = from_bits(0xc003838263000000ULL);
    const double p1_fx = from_bits(0xbdec306f72d00000ULL);
    const double p1_fy = from_bits(0x3ff0000000000000ULL);

    // Half extent of the Van's muzzle (fun_launch_car snapshot of the pilot).
    constexpr std::uint32_t half_extent_bits = 1040941908U;
    float half_extent = 0.0F;
    std::memcpy(&half_extent, &half_extent_bits, sizeof(half_extent));

    CombatParticipantSpec p0 = production_participant(0, model_p0, *view0);
    p0.engine_upgrade_level = upgrade_engine;
    p0.tire_upgrade_level = upgrade_tire;
    p0.armor_upgrade_level = upgrade_armor;
    p0.initial.pos_x = p0_pos_x;
    p0.initial.pos_y = p0_pos_y;
    p0.initial.pos_z = 0.0;
    p0.initial.ground_z = 0.0;
    p0.initial.yaw = 3.141593;  // pose yaw, micro-units as in the pilot manifest
    p0.initial.forward_x = p0_fx;
    p0.initial.forward_y = p0_fy;
    p0.initial.car_active = true;
    p0.front_weapon_ids = {6, -1, -1};
    p0.muzzle_half_extent = half_extent;
    p0.equipment.front[0] = {1U, 1U, 1U};  // one round bought in the garage
    p0.script.assign(end_tick + 1U, CombatScriptInput{});
    for (std::uint64_t t = fire_tick; t <= hold_until; ++t) p0.script[t].fire_held[0] = true;

    CombatParticipantSpec p1 = production_participant(1, model_p1, *view1);
    p1.engine_upgrade_level = upgrade_engine;
    p1.tire_upgrade_level = upgrade_tire;
    p1.armor_upgrade_level = upgrade_armor;
    p1.initial.pos_x = p1_pos_x;
    p1.initial.pos_y = p1_pos_y;
    p1.initial.pos_z = 0.0;
    p1.initial.ground_z = 0.0;
    p1.initial.yaw = 1.570796;  // inferred from the forward vector (+Y)
    p1.initial.forward_x = p1_fx;
    p1.initial.forward_y = p1_fy;
    p1.initial.car_active = true;
    p1.script.assign(end_tick + 1U, CombatScriptInput{});

    CombatScenarioConfig config;
    config.participants = {p0, p1};
    CombatScenario scenario(course, config);
    CombatCueLog terrain_cues;
    scenario.set_cue_sink(&terrain_cues);

    bool p1_hit_seen = false;
    std::uint64_t p1_hit_tick = 0U;
    std::int32_t p1_health_before = -1;
    std::int32_t p1_health_after = -1;
    std::optional<std::uint64_t> emp_first;
    std::uint32_t emp_counter_first = 0U;
    std::optional<std::uint64_t> emp_last_set;
    std::optional<std::uint64_t> emp_clear;
    std::optional<double> shot_x_504;
    std::optional<double> shot_x_528;
    std::optional<double> p1_vx_530;
    std::optional<double> p1_vx_531;
    std::optional<std::uint32_t> ammo_at_504;
    std::int32_t p1_health_prev = 60;

    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const auto& record = scenario.step();
        const auto& p1_sample = record.participants[1];
        if (!p1_hit_seen && p1_sample.health != p1_health_prev) {
            p1_hit_seen = true;
            p1_hit_tick = record.tick;
            p1_health_before = p1_health_prev;
            p1_health_after = p1_sample.health;
        }
        p1_health_prev = p1_sample.health;
        if (p1_sample.emp_mask != 0U && !emp_first) {
            emp_first = record.tick;
            emp_counter_first = scenario.car(1U).emp.remaining[0];
        }
        if (p1_sample.emp_mask != 0U) emp_last_set = record.tick;
        if (p1_sample.emp_mask == 0U && emp_first && !emp_clear && record.tick > *emp_first)
            emp_clear = record.tick;
        if (record.tick == 504U) {
            ammo_at_504 = scenario.equipment(0U).front[0].remaining;
            for (const auto& shot : scenario.shots(0U))
                if (!shot_x_504) shot_x_504 = shot.motion.position.x;
        }
        if (record.tick == 528U)
            for (const auto& shot : scenario.shots(0U))
                if (!shot_x_528) shot_x_528 = shot.motion.position.x;
        if (record.tick == 530U) p1_vx_530 = p1_sample.velocity[0];
        if (record.tick == 531U) p1_vx_531 = p1_sample.velocity[0];
    }

    check(p1_hit_seen && p1_hit_tick == 529U, "P1 first health change is at tick 529");
    check(p1_health_before == 60 && p1_health_after == 50, "P1 health 60 -> 50 (damage 10)");
    check(emp_first && *emp_first == 529U, "P1 EMP flag is first set at tick 529");
    check(emp_counter_first == emp_duration, "EMP counter is 360 when set");
    check(emp_last_set && *emp_last_set == 889U, "EMP flag is last set at tick 889");
    check(emp_clear && *emp_clear == 890U, "EMP flag is cleared at tick 890 (360 ticks)");
    check(ammo_at_504 && *ammo_at_504 == 0U, "P0 ammunition is 0 after the tick-504 shot");
    check(shot_x_504 && std::fabs(*shot_x_504 - 5.337374687194824) < 1e-6,
          "missile slot 0 x at tick 504 matches the observed 5.337374687");
    check(shot_x_528 && std::fabs(*shot_x_528 - 4.912374973297119) < 1e-6,
          "missile slot 0 x at tick 528 matches the observed 4.912374973");
    check(p1_vx_530 && std::fabs(*p1_vx_530 - (-0.355348354878)) < 1e-9,
          "P1 vx at tick 530 matches the observed -0.355348354878");
    check(p1_vx_531 && std::fabs(*p1_vx_531 - (-0.338957334655)) < 1e-9,
          "P1 vx at tick 531 matches the observed -0.338957334655");

    // The sweep's EMP terrain request after a vehicle hit (round 26); the hit cue
    // itself is emitted separately from the damage path.
    std::size_t emp_sweep_cues = 0U;
    for (const auto& cue : terrain_cues.events()) {
        if (cue.cue != mcr::audio::CombatCue::terrain_impact || cue.weapon_id != 6) continue;
        ++emp_sweep_cues;
        const auto key = sound_for_cue_event(cue);
        check(cue.tick == 529U && cue.terrain_reason == mcr::audio::TerrainExpiry::lifetime &&
                  key && static_cast<std::uint16_t>(*key) == 397U,
              "EMP vehicle-hit sweep emits terrain key 397 on the hit tick");
    }
    check(emp_sweep_cues == 1U && terrain_cues.dropped() == 0U,
          "one EMP sweep cue is emitted on vehicle-hit removal");

    // Round 29: one prepared model-0 Swarmer volley produces six positional
    // impact enqueues on the same original tick, in projectile slot order.
    {
        auto shooter = production_participant(0, 0, *view1);
        auto victim = production_participant(1, 0, *view1);
        for (auto* car : {&shooter, &victim}) {
            car->engine_upgrade_level = 0;
            car->tire_upgrade_level = 0;
            car->armor_upgrade_level = 0;
            car->initial.current_health = car->initial.max_health = 60;
            car->initial.pos_y = from_bits(0xc003838263000000ULL);
            car->initial.yaw = from_bits(0x3ff921fb54524550ULL);
            car->initial.forward_x = from_bits(0xbdec306f72d00000ULL);
            car->initial.forward_y = 1.0;
            car->initial.car_active = true;
            car->script.assign(701U, CombatScriptInput{});
        }
        shooter.initial.pos_x = from_bits(0x4015ee3ae042fee5ULL);
        victim.initial.pos_x = from_bits(0x4013691c2042fee5ULL);
        shooter.front_weapon_ids = {5, -1, -1};
        shooter.muzzle_half_extent = original_model_start_half_extent(*view1);
        shooter.equipment.front[0] = {1U, 1U, 1U};
        for (std::uint64_t t = 504; t < 506; ++t) shooter.script[t].fire_held[0] = true;
        CombatScenarioConfig volley_config;
        volley_config.participants = {shooter, victim};
        CombatScenario volley(course, volley_config);
        constexpr std::array<std::array<float, 2U>, 6U> original_xy{{
            {4.885549068F, -2.490002394F}, {4.883931637F, -2.469784260F},
            {4.883117676F, -2.449420214F}, {4.883117676F, -2.429007769F},
            {4.883931637F, -2.408643723F}, {4.885549068F, -2.388425827F},
        }};
        for (std::uint64_t t = 0; t <= 538; ++t) {
            if (t == 499) volley.probe_set_car_pose(0U, 5.482646, -2.439214, 0.0, 3.141593, 0.0, 0.0);
            const auto& sample = volley.step();
            if (t != 538) continue;
            check(sample.participants[1].health == -60, "Swarmer volley matches original health at tick 538");
            CombatCueLog ordered;
            emit_ordered_projectile_cues(&ordered, volley.projectile_cue_requests(0U), t);
            const auto events = ordered.events();
            check(events.size() == original_xy.size(), "Swarmer emits six impact cues");
            if (events.size() == original_xy.size()) {
                for (std::size_t i = 0; i < events.size(); ++i) {
                    const auto key = sound_for_cue_event(events[i]);
                    check(key && static_cast<std::uint16_t>(*key) == 381U && events[i].tick == 538U,
                          "Swarmer cue matches original key and tick");
                    check(std::fabs(events[i].position[0] - original_xy[i][0]) < 2e-5F &&
                              std::fabs(events[i].position[1] - original_xy[i][1]) < 2e-5F,
                          "Swarmer impact positions retain original order");
                }
            }
        }
    }

    // Round 30: original slot 0 EMP is cloned by the explicit QA fixture at
    // tick 510; all three countdowns are zero. Original sweep sound positions
    // establish the swap-and-recheck order 0, 2, 1.
    {
        auto shooter = production_participant(0, 0, *view1);
        auto victim = production_participant(1, 0, *view1);
        for (auto* car : {&shooter, &victim}) {
            car->engine_upgrade_level = 0;
            car->tire_upgrade_level = 0;
            car->armor_upgrade_level = 0;
            car->initial.current_health = car->initial.max_health = 60;
            car->initial.pos_y = from_bits(0xc003838263000000ULL);
            car->initial.yaw = from_bits(0x3ff921fb54524550ULL);
            car->initial.forward_x = from_bits(0xbdec306f72d00000ULL);
            car->initial.forward_y = 1.0;
            car->initial.car_active = true;
            car->script.assign(601U, CombatScriptInput{});
        }
        shooter.initial.pos_x = from_bits(0x4015ee3ae042fee5ULL);
        victim.initial.pos_x = from_bits(0x4013691c2042fee5ULL);
        shooter.front_weapon_ids = {6, -1, -1};
        shooter.muzzle_half_extent = original_model_start_half_extent(*view1);
        shooter.equipment.front[0] = {1U, 1U, 1U};
        for (std::uint64_t t = 504; t < 506; ++t) shooter.script[t].fire_held[0] = true;
        CombatScenarioConfig sweep_config;
        sweep_config.participants = {shooter, victim};
        CombatScenario sweep(course, sweep_config);
        constexpr std::array<std::array<float, 2U>, 3U> original_xy{{
            {5.315654278F, -2.439213991F}, {5.315654278F, -2.639214039F},
            {5.315654278F, -2.239213943F},
        }};
        for (std::uint64_t t = 0; t <= 510; ++t) {
            if (t == 499) sweep.probe_set_car_pose(0U, 5.482646, -2.439214, 0.0, 3.141593, 0.0, 0.0);
            if (t == 510) check(sweep.probe_prepare_emp_sweep(0U), "EMP sweep fixture prepares one live shot");
            sweep.step();
            if (t != 510) continue;
            CombatCueLog ordered;
            emit_ordered_projectile_cues(&ordered, sweep.projectile_cue_requests(0U), t);
            const auto events = ordered.events();
            check(events.size() == original_xy.size(), "original EMP sweep produces three cues");
            if (events.size() == original_xy.size()) {
                for (std::size_t i = 0; i < events.size(); ++i) {
                    const auto key = sound_for_cue_event(events[i]);
                    check(key && static_cast<std::uint16_t>(*key) == 397U && events[i].tick == 510U,
                          "EMP sweep cue key and tick match original");
                    check(std::fabs(events[i].position[0] - original_xy[i][0]) < 2e-5F &&
                              std::fabs(events[i].position[1] - original_xy[i][1]) < 2e-5F,
                          "EMP sweep positions retain original compaction order");
                }
            }
        }
    }

    // Round 31: a prepared Plasma ground impact and EMP vehicle hit occur on
    // one update; the original enqueues ground, vehicle, then EMP sweep.
    {
        auto shooter = production_participant(0, 0, *view1);
        auto victim = production_participant(1, 0, *view1);
        for (auto* car : {&shooter, &victim}) {
            car->engine_upgrade_level = 0;
            car->tire_upgrade_level = 0;
            car->armor_upgrade_level = 0;
            car->initial.current_health = car->initial.max_health = 60;
            car->initial.pos_y = from_bits(0xc003838263000000ULL);
            car->initial.yaw = from_bits(0x3ff921fb54524550ULL);
            car->initial.forward_x = from_bits(0xbdec306f72d00000ULL);
            car->initial.forward_y = 1.0;
            car->initial.car_active = true;
            car->script.assign(601U, CombatScriptInput{});
        }
        shooter.initial.pos_x = from_bits(0x4015ee3ae042fee5ULL);
        victim.initial.pos_x = from_bits(0x4013691c2042fee5ULL);
        shooter.front_weapon_ids = {6, -1, -1};
        shooter.muzzle_half_extent = original_model_start_half_extent(*view1);
        shooter.equipment.front[0] = {1U, 1U, 1U};
        for (std::uint64_t t = 504; t < 506; ++t) shooter.script[t].fire_held[0] = true;
        CombatScenarioConfig sweep_config;
        sweep_config.participants = {shooter, victim};
        CombatScenario sweep(course, sweep_config);
        constexpr std::array<std::array<float, 2U>, 3U> original_xy{{
            {5.31634903F, -2.439213991F}, {4.88680553F, -2.439213991F},
            {4.88680553F, -2.439213991F},
        }};
        for (std::uint64_t t = 0; t <= 510; ++t) {
            if (t == 499) sweep.probe_set_car_pose(0U, 5.482646, -2.439214, 0.0, 3.141593, 0.0, 0.0);
            if (t == 510) check(sweep.probe_prepare_mixed_impact(0U), "mixed-impact fixture prepares one live EMP shot");
            const auto& sample = sweep.step();
            if (t != 510) continue;
            check(sample.participants[1].health == 50, "mixed fixture matches original EMP damage");
            CombatCueLog ordered;
            emit_ordered_projectile_cues(&ordered, sweep.projectile_cue_requests(0U), t);
            const auto events = ordered.events();
            check(events.size() == original_xy.size(), "original mixed impacts produce three cues");
            if (events.size() == original_xy.size()) {
                for (std::size_t i = 0; i < events.size(); ++i) {
                    const auto key = sound_for_cue_event(events[i]);
                    const std::array<std::uint16_t, 3U> expected_keys{397U, 396U, 397U};
                    check(key && static_cast<std::uint16_t>(*key) == expected_keys[i] && events[i].tick == 510U,
                          "mixed impact cue key and tick match original");
                    check(std::fabs(events[i].position[0] - original_xy[i][0]) < 2e-5F &&
                              std::fabs(events[i].position[1] - original_xy[i][1]) < 2e-5F,
                          "mixed impact positions retain original order");
                }
            }
        }
    }

    {
        // Purchased Jumpjets, mcr13-r15-jump-space-a: sampled original vertical
        // arc and +0x7a5 contact byte, including three landing/bounce transitions.
        struct JumpSample { std::uint64_t tick; double z; double vz; GroundContactState contact; };
        constexpr std::array<JumpSample, 10> samples{{
            {504, 0.0, 0.8799999952316284, GroundContactState::on_ground},
            {520, 0.08899999823835165, 0.479999979337057, GroundContactState::airborne},
            {540, 0.12524999305605897, -0.02000004053115805, GroundContactState::airborne},
            {560, 0.07816665122906381, -0.5200000603993731, GroundContactState::airborne},
            {574, 0.0, 0.2711500335454952, GroundContactState::landing},
            {575, 0.0020512502712673707, 0.24615003255208448, GroundContactState::airborne},
            {595, 0.0, 0.07911658203607777, GroundContactState::landing},
            {596, 0.00045097150868889183, 0.05411658104266702, GroundContactState::airborne},
            {601, 0.0, 0.02209200187539701, GroundContactState::landing},
            {602, 0.0, 0.0, GroundContactState::on_ground},
        }};
        auto jumper = production_participant(0, 0, *view1);
        jumper.engine_upgrade_level = jumper.tire_upgrade_level = jumper.armor_upgrade_level = 0;
        jumper.initial.pos_x = 5.482646469201176;
        jumper.initial.pos_y = -2.4392135366797447;
        jumper.initial.yaw = 1.570796327;
        jumper.initial.forward_x = -2.0510342851735343e-10;
        jumper.initial.forward_y = 1.0;
        jumper.extra_id = 0;
        jumper.equipment.extra_remaining = 1U;
        jumper.script.resize(621U);
        for (std::size_t t = 500; t < 506; ++t) jumper.script[t].extra_held = true;
        CombatScenarioConfig jump_config;
        jump_config.participants = {jumper};
        CombatScenario jump(course, jump_config);
        std::size_t next = 0;
        for (std::uint64_t t = 0; t <= 620; ++t) {
            jump.step();
            if (next == samples.size() || t != samples[next].tick) continue;
            const auto& car = jump.car(0U);
            check(std::abs(car.pos_z - samples[next].z) < 2e-7 &&
                      std::abs(car.vel_z - samples[next].vz) < 2e-7 &&
                      car.contact_state == samples[next].contact,
                  "purchased Jumpjets match original vertical arc and contact at tick " + std::to_string(t));
            ++next;
        }
        check(next == samples.size() && jump.equipment(0U).extra_remaining == 0U,
              "purchased Jumpjets consume their charge and reach every landing sample");

        // A second purchased run continues throttle through the full moving
        // landing. Values are from mcr13-r34-moving-jump-a, not the native replay.
        struct MovingJumpSample { std::uint64_t tick; double y; double z; double vz; GroundContactState contact; };
        constexpr std::array<MovingJumpSample, 7> moving_samples{{
            {534, -2.2752641862706926, 0.0, 0.8799999952316284, GroundContactState::on_ground},
            {604, -1.603087890201603, 0.0, 0.2711500335454952, GroundContactState::landing},
            {605, -1.5940511062236415, 0.0020512502712673707, 0.24615003255208448, GroundContactState::airborne},
            {625, -1.4155394345438215, 0.0, 0.07911658203607777, GroundContactState::landing},
            {626, -1.406771416293474, 0.00045097150868889183, 0.05411658104266702, GroundContactState::airborne},
            {631, -1.3630764661069985, 0.0, 0.02209200187539701, GroundContactState::landing},
            {632, -1.3544141927869884, 0.0, 0.0, GroundContactState::on_ground},
        }};
        jumper.script.assign(681U, CombatScriptInput{});
        for (std::size_t t = 500; t < 680; ++t) jumper.script[t].vehicle.throttle = 1.0F;
        for (std::size_t t = 530; t < 536; ++t) jumper.script[t].extra_held = true;
        jump_config.participants = {jumper};
        CombatScenario moving(course, jump_config);
        next = 0;
        for (std::uint64_t t = 0; t <= 680; ++t) {
            moving.step();
            if (next == moving_samples.size() || t != moving_samples[next].tick) continue;
            const auto& car = moving.car(0U);
            check(std::abs(car.pos_y - moving_samples[next].y) < 2e-7 &&
                      std::abs(car.pos_z - moving_samples[next].z) < 2e-7 &&
                      std::abs(car.vel_z - moving_samples[next].vz) < 2e-7 &&
                      car.contact_state == moving_samples[next].contact,
                  "moving Jumpjets match original contact at tick " + std::to_string(t));
            ++next;
        }
        check(next == moving_samples.size() && moving.equipment(0U).extra_remaining == 0U,
              "moving Jumpjets consume the charge and reach final landing");
    }
    {
        // mcr13-r37-armor-pickup-a: prepared low health and original object
        // coordinates, then original contact at tick 500. Replacement is separate.
        constexpr float pickup_x = -1.3699736595153809F;
        constexpr float pickup_y = -1.5205434560775757F;
        auto pilot = production_participant(0, 0, *view1);
        pilot.engine_upgrade_level = pilot.tire_upgrade_level = pilot.armor_upgrade_level = 0;
        CombatScenarioConfig repair_config;
        repair_config.participants = {pilot};
        CombatScenario repair_car(course, repair_config);
        auto car = repair_car.car(0U);
        car.pos_x = -1.3722845737303315;
        car.pos_y = -1.5019881551287062;
        car.pos_z = 0.0;
        car.yaw = 1.570796327;
        car.forward_x = -2.0510342851735343e-10;
        car.forward_y = 1.0;
        car.current_health = 20;
        car.max_health = 60;
        FunLowHealthLatch latch;
        latch.tick(20, true);
        FunRefillState gear{};
        FunRefillWorld pickups(course);
        pickups.probe_set_objects({{{{pickup_x, pickup_y, 0.0F}, 0U, 0}, 9U}});
        const auto collected = pickups.collect(car, repair_car.params(0U), gear, &latch);
        check(collected.armor == 1U && collected.ammo == 0U && pickups.objects().empty(),
              "original armor pickup is consumed by native contact");
        check(car.current_health == 60 && !latch.latched(),
              "original armor pickup restores health and clears the latch");
        CombatCueLog cue;
        emit_refill_cues(&cue, collected.contacts, {}, 500U);
        check(cue.events().size() == 1U && cue.events()[0].has_position &&
                  cue.events()[0].position[0] == pickup_x && cue.events()[0].position[1] == pickup_y &&
                  sound_for_cue_event(cue.events()[0]) &&
                  static_cast<unsigned>(*sound_for_cue_event(cue.events()[0])) == 420U,
              "armor pickup emits captured original positional key 420");
    }
    {
        // mcr13-r73-p1-armor-pickup-a: P1 is prepared at the recorded
        // definition-9 object after its health is set to 20 at tick 490.
        auto pilot = production_participant(0, 0, *view1);
        pilot.engine_upgrade_level = pilot.tire_upgrade_level = pilot.armor_upgrade_level = 0;
        CombatScenarioConfig config;
        config.participants = {pilot};
        CombatScenario fixture(course, config);
        auto owner = fixture.car(0U);
        owner.pos_x = 5.482646469201176;
        owner.pos_y = -2.4392135366797447;
        owner.current_health = owner.max_health = 60;
        auto target = owner;
        target.pos_x = -2.783459186553955;
        target.pos_y = 1.3376572132110596;
        target.current_health = 20;
        FunLowHealthLatch target_latch;
        target_latch.tick(20, true);
        FunRefillState owner_gear{}, target_gear{};
        FunRefillWorld pickups(course);
        pickups.probe_set_objects({{{{-2.783459186553955F, 1.3376572132110596F, 0.0F}, 0U, 0}, 9U}});
        std::array<FunRefillWorld::Target, 2U> targets{{
            {0U, owner, fixture.params(0U), owner_gear, nullptr},
            {1U, target, fixture.params(0U), target_gear, &target_latch},
        }};
        const auto collected = pickups.collect(targets);
        check(collected.participants == std::vector<std::uint8_t>{1U} &&
                  collected.armor == 1U && pickups.objects().empty(),
              "original prepared P1 armor pickup is consumed by participant 1");
        check(owner.current_health == 60 && target.current_health == 60 && !target_latch.latched(),
              "original prepared P1 armor pickup restores P1 and leaves P0 unchanged");
    }
    {
        // mcr13-r38-ammo-pickup-a: purchased Laser fires at tick 504, then the
        // original car is prepared onto a definition-10 pickup at tick 650.
        constexpr float pickup_x = 4.855694770812988F;
        constexpr float pickup_y = -6.929471492767334F;
        auto pilot = production_participant(0, 0, *view1);
        pilot.engine_upgrade_level = pilot.tire_upgrade_level = pilot.armor_upgrade_level = 0;
        pilot.initial.pos_x = 5.482646469201176;
        pilot.initial.pos_y = -2.4392135366797447;
        pilot.initial.yaw = 1.570796327;
        pilot.initial.forward_x = -2.0510342851735343e-10;
        pilot.initial.forward_y = 1.0;
        pilot.front_weapon_ids = {4, -1, -1};
        pilot.muzzle_half_extent = original_model_start_half_extent(*view1);
        pilot.equipment.front[0] = {1U, 1U, 1U};
        pilot.script.resize(650U);
        for (std::size_t t = 500; t < 506; ++t) pilot.script[t].fire_held[0] = true;
        CombatScenarioConfig ammo_config;
        ammo_config.participants = {pilot};
        CombatScenario ammo_car(course, ammo_config);
        for (std::uint64_t t = 0; t <= 649; ++t) ammo_car.step();
        auto gear = ammo_car.equipment(0U);
        check(gear.front[0].remaining == 0U,
              "purchased Laser round was consumed before captured Ammo Up contact");
        auto car = ammo_car.car(0U);
        car.pos_x = 4.855694770812988;
        car.pos_y = -6.929471492767334;
        car.pos_z = 0.009791666434870826;
        car.wheel_positions_valid = false;
        FunRefillWorld pickups(course);
        // Native placement stores the ground Z; definition 10 adds 0.01 at contact.
        pickups.probe_set_objects({{{{pickup_x, pickup_y, 0.0F}, 0U, 0}, 10U}});
        const auto collected = pickups.collect(car, ammo_car.params(0U), gear);
        check(collected.ammo == 1U && collected.armor == 0U && pickups.objects().empty() &&
                  gear.front[0].remaining == 1U,
              "captured Ammo Up contact consumes object and refills the fired Laser round");
        CombatCueLog cue;
        emit_refill_cues(&cue, collected.contacts, {}, 650U);
        check(cue.events().size() == 1U && cue.events()[0].has_position &&
                  cue.events()[0].position[0] == pickup_x && cue.events()[0].position[1] == pickup_y &&
                  sound_for_cue_event(cue.events()[0]) &&
                  static_cast<unsigned>(*sound_for_cue_event(cue.events()[0])) == 419U,
              "Ammo Up emits captured original positional key 419");
    }
    {
        // Purchased EMP missile and purchased P1 armor, mcr13-r41-purchased-armor-emp-a.
        auto target = production_participant(1U, 2U, *view2);
        target.engine_upgrade_level = target.tire_upgrade_level = target.armor_upgrade_level = 0;
        target.initial.pos_x = 4.852646357415128;
        target.initial.pos_y = -2.499949872493744;
        target.initial.yaw = 1.570796327;
        target.initial.forward_x = -2.0510342851735343e-10;
        target.initial.forward_y = 1.0;
        target.equipment.special_remaining = 1U;
        CombatScenarioConfig armored_config;
        armored_config.participants = {p0, target};
        CombatScenario armored(course, armored_config);
        for (std::uint64_t t = 0; t <= 529; ++t) armored.step();
        check(armored.car(1U).current_health == 70 &&
                  armored.equipment(1U).special_remaining == 0U && armored.car(1U).emp.mask == 0U,
              "purchased EMP missile damages and consumes armor without an EMP effect");
        CombatCueLog cue;
        emit_ordered_projectile_cues(&cue, armored.projectile_cue_requests(0U), 529U);
        const auto events = cue.events();
        const std::array<unsigned, 3U> keys{396U, 416U, 397U};
        const std::array<std::array<float, 2U>, 3U> original{{
            {4.885986328125F, -2.439213991165161F},
            {4.852646350860596F, -2.4999499320983887F},
            {4.885986328125F, -2.439213991165161F},
        }};
        check(events.size() == keys.size(), "protected EMP produces three ordered requests");
        if (events.size() == keys.size()) {
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const auto sound = sound_for_cue_event(events[i]);
                check(sound && static_cast<unsigned>(*sound) == keys[i] && events[i].has_position &&
                          std::fabs(events[i].position[0] - original[i][0]) < 2e-5F &&
                          std::fabs(events[i].position[1] - original[i][1]) < 2e-5F,
                      "protected EMP cue key and position match original order");
            }
        }
    }
    {
        // Purchased Missile and P1 armor, mcr13-r42-purchased-armor-missile-a.
        auto shooter = production_participant(0U, 0U, *view1);
        shooter.engine_upgrade_level = shooter.tire_upgrade_level = shooter.armor_upgrade_level = 0;
        shooter.initial = p0.initial;
        shooter.front_weapon_ids = {3, -1, -1};
        shooter.muzzle_half_extent = 0.08921387046575546F;
        shooter.equipment.front[0] = {1U, 1U, 1U};
        shooter.script = p0.script;
        auto target = production_participant(1U, 2U, *view2);
        target.engine_upgrade_level = target.tire_upgrade_level = target.armor_upgrade_level = 0;
        target.initial.pos_x = 4.852646357415128;
        target.initial.pos_y = -2.499949872493744;
        target.initial.yaw = 1.570796327;
        target.initial.forward_x = -2.0510342851735343e-10;
        target.initial.forward_y = 1.0;
        target.equipment.special_remaining = 1U;
        CombatScenarioConfig config42;
        config42.participants = {shooter, target};
        CombatScenario blocked(course, config42);
        for (std::uint64_t t = 0; t <= 530; ++t) blocked.step();
        CombatCueLog cues;
        emit_ordered_projectile_cues(&cues, blocked.projectile_cue_requests(0U), 530U);
        const auto events = cues.events();
        check(blocked.car(1U).current_health == 80 && blocked.equipment(1U).special_remaining == 0U,
              "purchased armor blocks purchased Missile without health loss");
        check(events.size() == 1U && sound_for_cue_event(events[0]) &&
                  static_cast<unsigned>(*sound_for_cue_event(events[0])) == 416U &&
                  events[0].has_position &&
                  std::fabs(events[0].position[0] - 4.852646350860596F) < 2e-5F &&
                  std::fabs(events[0].position[1] - (-2.4999499320983887F)) < 2e-5F &&
                  !blocked.car(1U).fun_shield_block_position,
              "blocked Missile emits original shield key and position once");
    }
    if (failures == 0) std::cout << "PASS: fun_emp_missile_pair_asset\n";
    return failures == 0 ? 0 : 1;
}
