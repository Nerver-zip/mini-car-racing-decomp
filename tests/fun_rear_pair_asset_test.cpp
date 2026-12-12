// MCR-13 two-car rear-item and car-to-car regression on the canonical course (world 41).
//
// Observed references (ignored local captures under analysis/raw/qa-harness/, run with
// fun_purchase_contact_run.py; see analysis/evidence/MCR-13-REAR-CONTACT-VEHICLE-COLLISION.md
// and MCR-13-CAR-COLLISION-RAM-BOOSTER.md). Each run buys one item in the original garage
// for P0, places P0 at a prepared pose (exact bit patterns from fun_duel_pose.bin) and scripts
// the keys; P1 is parked or scripted. The constants below are the observed rows, not the raw
// captures:
//   * mcr13-emp-mine-m4-rear-a (defense:4, Van model 4, P1 scripted up over 500..598): the
//     EMP mine is dropped at tick 504 (rear charge 1 -> 0); P1 loses 10 health at tick 600
//     (60 -> 50), the EMP mask is 8 (effect 3, forced steering) with counter 360 on slot 3,
//     and P1 planar velocity is (-0.034578070748788388, 1.904180289914) at tick 601.
//   * mcr13-cluster-m6-rear-a (defense:5, Van-class model 6, P1 parked): the cluster is live
//     from tick 504 and expires at tick 612, when eight front shots (the fragments) appear;
//     no car is hit.
//   * mcr13-ram-buy-m4-a (special:1 Ram-Booster, model 4, P0 driven over 500..639 into the
//     parked P1): P1 60 -> 29 at tick 598 (damage 31, tripled impulse) and 29 -> 21 at tick 654
//     (damage 8); P0 100 -> 99 at tick 598 (damage 1, the booster owner's own impulse is not
//     tripled). mcr13-ram-control-m4-a (same geometry, no purchase): P1 60 -> 53 (damage 7), no
//     change at 654, P0 100 -> 99.
//   * mcr13-glue-m4-rear-b (defense:3, Van, P1 scripted up over 500..598): the glue flag is set at
//     tick 601 and P1's planar speed falls from 1.907 to 0 at tick 602 (the 2*v^5 term).
//   * mcr13-cluster-m6-frag-b (defense:5, model 6, P0 at y -2.139214, P1 parked): the fragment
//     aimed at P1 hits it at tick 739 (60 -> 40); P0 and P1 are otherwise unchanged.
//   * mcr13-homing-m4-mov-a (weapon:8, Van, P0 at y -2.139 firing at 504, P1 scripted up over
//     500..559): Homing hits the moving P1 at tick 537 (60 -> 20) and does not hit again.
// The native runs use CombatScenario with the same initial conditions; the Ram-Booster case
// enables the car-to-car step with the original's box offsets, masses and source flag.
// The canonical DAT (argv[1]) is required; the test exits with status 77 when absent.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_cues.hpp"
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
#include <utility>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

constexpr std::uint32_t dat_size = 475009693U;
constexpr std::size_t course_world = 41U;
constexpr std::size_t model_van = 4U;     // Van: mounts mine, oil, glue, EMP mine, Ram-Booster
constexpr std::size_t model_cluster = 6U; // mounts all five defense items
constexpr std::size_t model_micro = 0U;   // P1 in every run
constexpr std::size_t model_pickup = 3U;  // Pickup: mounts the Disruptor (mcr13-disruptor-moving-a)
constexpr std::uint64_t end_tick = 900U;  // longest pilot end (homing 900)
constexpr std::int32_t rear_mine_emp = 3;   // rear IDs: 0 mine, 1 oil, 2 glue, 3 EMP mine, 4 cluster
constexpr std::int32_t rear_cluster = 4;
constexpr std::int32_t rear_glue = 2;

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

// START:END:MASK spans, half-open as in the shim (dinput_qa_shim.c). Masks: 0x01 up, 0x04
// left, 0x40 front 1, 0x80 rear.
void apply_span(std::vector<CombatScriptInput>& script, std::uint64_t start, std::uint64_t last,
                std::uint32_t mask) {
    for (auto t = start; t < last && t < script.size(); ++t) {
        auto& input = script[t];
        if (mask & 0x01U) input.vehicle.throttle = 1.0F;
        if (mask & 0x04U) input.vehicle.steering = -1.0F;
        if (mask & 0x40U) input.fire_held[0] = true;
        if (mask & 0x80U) input.rear_held = true;
    }
}

// The replay's key grammar (analysis/qa_harness/fun_pair_replay.cpp, apply_key_spans):
// throttle = up - down and steering = right - left, so an opposite pair cancels.
void apply_key_span(std::vector<CombatScriptInput>& script, std::uint64_t start, std::uint64_t last,
                    std::uint32_t mask) {
    for (auto t = start; t < last && t < script.size(); ++t) {
        auto& input = script[t];
        const bool up = (mask & 0x01U) != 0U;
        const bool down = (mask & 0x02U) != 0U;
        const bool left = (mask & 0x04U) != 0U;
        const bool right = (mask & 0x08U) != 0U;
        if (up || down) input.vehicle.throttle = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F);
        if (left || right) input.vehicle.steering = (right ? 1.0F : 0.0F) - (left ? 1.0F : 0.0F);
        if (mask & 0x40U) input.fire_held[0] = true;
        if (mask & 0x80U) input.rear_held = true;
    }
}

struct Pose {
    std::uint64_t x, y, z, fx, fy;  // exact double bit patterns
    double yaw;
};

// Prepared pose of P0 (exact pilot values, x = 4.85..., y = -1.2 for the mine and cluster
// runs, y = -3.5 for the Ram-Booster run) and the P1 grid pose (+Y).
constexpr Pose p0_rear_pose{0x4013691c087442c8ULL, 0xbff3333333333333ULL, 0x0000000000000000ULL,
                            0x3f1921f7cd9ef404ULL, 0x3feffffffd885918ULL, 1.570796};
constexpr Pose p0_ram_pose{0x4013691c087442c8ULL, 0xc00c000000000000ULL, 0x0000000000000000ULL,
                           0x3f1921f7cd9ef404ULL, 0x3feffffffd885918ULL, 1.570796};
constexpr Pose p1_grid_pose{0x4013691c2042fee5ULL, 0xc003838263000000ULL, 0x0000000000000000ULL,
                            0xbdec306f72d00000ULL, 0x3ff0000000000000ULL, 1.5707963267948966};

// MCR-13 fragment-hit pilot (mcr13-cluster-m6-frag-b): P0 drops the cluster 0.30 north of
// the parked P1, so the fragment aimed at P1 (ID 9, slot 6 at -Y) reaches it at tick 739.
// The recorded P0 pose at tick 499 equals the requested one: no car-to-car overlap.
constexpr Pose p0_cluster_hit_pose{0x4013691c087442c8ULL, 0xc0011d1c3ac929aaULL, 0x0000000000000000ULL,
                                   0x3f1921f7cd9ef404ULL, 0x3feffffffd885918ULL, 1.570796};
// MCR-13 moving-Homing pilot (mcr13-homing-m4-mov-a): P0 (Van) faces -X at y = -2.139 and
// fires at 504; P1 (Micro) drives +Y over 500..559 and is hit at tick 537 (60 -> 20).
// fx and fy are the recorded doubles at tick 499 (fy is the post-update value -4.1e-10).
constexpr Pose p0_homing_pose{0x4015ee3ac0c62e4dULL, 0xc0011cac083126e9ULL, 0x0000000000000000ULL,
                              0xbff0000000000000ULL, 0xbdfc306f72d00000ULL, 3.141593};
constexpr Pose p0_moving_missile_pose{0x4015ee3ac0c62e4dULL, 0xc001e978d4fdf3b6ULL,
                                     0x0000000000000000ULL, 0xbff0000000000000ULL,
                                     0xbdfc306f72d00000ULL, 3.141593};
constexpr Pose p0_machinegun_pose{0x4015ee3ac0c62e4dULL, 0xc0038382a12f9011ULL,
                                 0x0000000000000000ULL, 0xbff0000000000000ULL,
                                 0xbdfc306f72d00000ULL, 3.141593};
constexpr std::int32_t front_homing = 1;   // ID 1 (Homing), bought as weapon:8 in the garage
constexpr float homing_muzzle_half_extent = 0.13624316453933716F;  // float bits 1040941908 (Van)
// Pickup muzzle half extent of the Disruptor pilot (float bits 1040926049).
constexpr std::uint32_t pickup_half_extent_bits = 1040926049U;
// MCR-13 moving-glue pilot (mcr13-glue-moving-a): P0 (Van) prepared at y = -2.1 (drops glue at 504);
// P1 (Micro) is driven +Y over 500..598 and reaches the glue at tick 542 at about 1.40 units/s.
constexpr Pose p0_glue_moving_pose{0x4013691c087442c8ULL, 0xc000cccccccccccdULL,
                                   0x0000000000000000ULL, 0x3f1921f7cd9ef404ULL,
                                   0x3feffffffd885918ULL, 1.570796};

// Car-to-car bodies of the Ram-Booster run (original pre-call bytes at tick 598).
constexpr std::array<float, 4> p1_extents{-0.04513867571949959F, 0.04537500441074371F,
                                          -0.08921387046575546F, 0.08921387046575546F};
constexpr std::array<float, 4> p0_extents{-0.05648242309689522F, 0.057664062827825546F,
                                          -0.13624316453933716F, 0.13624316453933716F};
constexpr float p1_mass = 2.2477452754974365F;
constexpr float p0_mass = 2.743891716003418F;

struct Run {
    std::vector<std::int32_t> p0_health, p1_health;
    std::vector<double> p1_vx, p1_vy, p1_x, p1_y;
    std::vector<std::uint32_t> p1_emp_mask;
    std::vector<std::int32_t> p1_emp3;
    std::vector<bool> p1_glue;
    std::vector<std::size_t> rear_items;
    std::vector<std::size_t> p0_shots;
    std::vector<std::uint32_t> p1_protection;
    std::vector<std::optional<std::array<float, 2U>>> p1_shield_position;
    std::vector<std::size_t> shield_cue_count;
    std::vector<CombatCueEvent> tick598_cues;
    std::vector<std::pair<std::uint64_t, unsigned>> projectile_sounds;
};

struct Setup {
    std::size_t model0;
    Pose pose0;
    std::int32_t rear_id;  // -1: no rear item
    std::uint32_t p0_mask_span_1_start, p0_mask_span_1_end, p0_mask_1;  // 500..506 press
    std::uint32_t p0_mask_span_2_end;                                    // steer away
    std::optional<std::pair<std::uint64_t, std::uint64_t>> p0_throttle;  // [start, end)
    std::optional<std::pair<std::uint64_t, std::uint64_t>> p1_throttle;
    bool ram_booster;
    bool vehicle_collisions;
    // Front weapon (homing case): ID, and the inclusive fire span [fire_start, fire_last].
    std::int32_t front_weapon_id{-1};
    std::uint64_t fire_start{}, fire_last{};
    float muzzle_half_extent{};
    bool p1_protected{};
    std::uint32_t front_rounds{1U};
    std::optional<std::uint32_t> cosmetic_seed{};
};

CombatParticipantSpec make_spec(std::uint8_t id, std::size_t model_index,
                                const mcr::formats::AsphaltDuellMeshPayloadView& view,
                                const Pose& pose) {
    auto spec = production_participant(id, model_index, view);
    spec.engine_upgrade_level = 0;  // purchase profiles: no upgrades bought
    spec.tire_upgrade_level = 0;
    spec.armor_upgrade_level = 0;
    const auto params = OriginalVehicleParameters::from_model_index(model_index, 0, 0, 0);
    spec.initial.max_health = params.max_health;
    spec.initial.current_health = params.max_health;
    spec.initial.pos_x = from_bits(pose.x);
    spec.initial.pos_y = from_bits(pose.y);
    spec.initial.pos_z = from_bits(pose.z);
    spec.initial.ground_z = from_bits(pose.z);
    spec.initial.yaw = pose.yaw;
    spec.initial.forward_x = from_bits(pose.fx);
    spec.initial.forward_y = from_bits(pose.fy);
    spec.initial.car_active = true;
    spec.script.assign(end_tick + 1U, CombatScriptInput{});
    return spec;
}

Run run_pair(const CourseCollisionWorld& course,
             const mcr::formats::AsphaltDuellMeshPayloadView& view_p0,
             const mcr::formats::AsphaltDuellMeshPayloadView& view_p1, const Setup& setup) {
    CombatParticipantSpec p0 = make_spec(0, setup.model0, view_p0, setup.pose0);
    CombatParticipantSpec p1 = make_spec(1, model_micro, view_p1, p1_grid_pose);
    if (setup.p1_protected) p1.equipment.special_remaining = 1U;
    // The purchase profiles have no upgrades bought (levels 0,0,0, as fun_pair_replay's
    // FUN_PAIR_LEVELS); the production default 2,2,0 shifts post-hit velocity by up to 0.029.
    for (CombatParticipantSpec* spec : {&p0, &p1}) {
        spec->engine_upgrade_level = 0;
        spec->tire_upgrade_level = 0;
        spec->armor_upgrade_level = 0;
        const auto params = OriginalVehicleParameters::from_model_index(spec->model_index, 0, 0, 0);
        spec->initial.max_health = params.max_health;
        spec->initial.current_health = params.max_health;
    }
    if (setup.rear_id >= 0) {
        p0.rear_weapon_id = setup.rear_id;
        p0.equipment.rear_remaining = 1U;  // one charge bought in the garage
        p0.equipment.rear_factor = 1U;
        p0.equipment.rear_multiplier = 1U;
    }
    // P0 press (500..506, up+left+rear for the rear drop; poll tick 504) then steer away.
    if (setup.rear_id >= 0) {
        apply_span(p0.script, setup.p0_mask_span_1_start, setup.p0_mask_span_1_end, setup.p0_mask_1);
        apply_span(p0.script, setup.p0_mask_span_1_end, setup.p0_mask_span_2_end, 0x05U);
    }
    if (setup.p0_throttle) {
        apply_span(p0.script, setup.p0_throttle->first, setup.p0_throttle->second, 0x01U);
    }
    if (setup.p1_throttle) {
        apply_span(p1.script, setup.p1_throttle->first, setup.p1_throttle->second, 0x01U);
    }
    if (setup.front_weapon_id >= 0) {
        // One round, as the replay does for FUN_PAIR_* front-weapon runs.
        p0.front_weapon_ids = {setup.front_weapon_id, -1, -1};
        p0.equipment.front[0] = {1U, setup.front_rounds, setup.front_rounds};
        p0.muzzle_half_extent = setup.muzzle_half_extent;
        for (auto t = setup.fire_start; t <= setup.fire_last && t < p0.script.size(); ++t)
            p0.script[t].fire_held[0] = true;
    }
    if (setup.ram_booster) {
        p0.ram_booster = true;
    }
    if (setup.vehicle_collisions) {
        p0.collision_extents = p0_extents;
        p0.collision_mass = p0_mass;
        p1.collision_extents = p1_extents;
        p1.collision_mass = p1_mass;
    }
    CombatScenarioConfig config;
    config.participants = {p0, p1};
    config.vehicle_collisions = setup.vehicle_collisions;
    CombatScenario scenario(course, config);
    CombatCueLog cue_log;
    scenario.set_cue_sink(&cue_log);
    CombatCueLog projectile_log;
    auto cosmetic_rng = setup.cosmetic_seed;
    if (cosmetic_rng) scenario.set_cosmetic_trace(&*cosmetic_rng, &projectile_log);

    Run out;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        cue_log.clear();
        projectile_log.clear();
        const auto& record = scenario.step();
        for (const auto& cue : projectile_log.events()) {
            const auto sound = sound_for_cue_event(cue);
            if (sound) out.projectile_sounds.emplace_back(t, static_cast<unsigned>(*sound));
        }
        if (t == 598U)
            out.tick598_cues.assign(cue_log.events().begin(), cue_log.events().end());
        out.p0_health.push_back(record.participants[0].health);
        out.p1_health.push_back(record.participants[1].health);
        out.p1_vx.push_back(record.participants[1].velocity[0]);
        out.p1_vy.push_back(record.participants[1].velocity[1]);
        out.p1_x.push_back(record.participants[1].position[0]);
        out.p1_y.push_back(record.participants[1].position[1]);
        out.p1_emp_mask.push_back(record.participants[1].emp_mask);
        out.p1_emp3.push_back(scenario.car(1U).emp.remaining[3]);
        out.p1_glue.push_back(scenario.car(1U).glue_active);
        out.rear_items.push_back(scenario.all_rear_objects().size());
        out.p0_shots.push_back(scenario.shots(0U).size());
        out.p1_protection.push_back(record.participants[1].protection);
        std::optional<std::array<float, 2U>> shield;
        std::size_t shield_count = 0U;
        for (const auto& cue : cue_log.events()) {
            if (cue.cue == mcr::audio::CombatCue::shield_block && cue.has_position &&
                sound_for_cue_event(cue) && static_cast<unsigned>(*sound_for_cue_event(cue)) == 416U) {
                shield = cue.position;
                ++shield_count;
            }
        }
        out.p1_shield_position.push_back(shield);
        out.shield_cue_count.push_back(shield_count);
    }
    return out;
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
    std::vector<std::byte> storage_van, storage_cluster, storage_micro, storage_pickup;
    const auto view_van = load_model(model_van, storage_van);
    const auto view_cluster = load_model(model_cluster, storage_cluster);
    const auto view_micro = load_model(model_micro, storage_micro);
    const auto view_pickup = load_model(model_pickup, storage_pickup);
    if (!view_van || !view_cluster || !view_micro || !view_pickup) {
        std::cerr << "FAIL: vehicle model payload\n";
        return 1;
    }

    // mcr13-v-armor-ctrl-a and R226 use the same prepared P0 pose.
    // Only the control prepares a second round. R226 moves P1 to the
    // captured pickup and lets the normal contact pass resolve the charge.
    for (const bool protected_target : {false, true}) {
        const auto model = protected_target ? model_van : model_micro;
        const auto& view = protected_target ? *view_van : *view_micro;
        auto p0 = make_spec(0, model, view, p1_grid_pose);
        auto p1 = make_spec(1, model, view, p1_grid_pose);
        p0.front_weapon_ids = {3, -1, -1};
        p0.muzzle_half_extent = original_model_start_half_extent(view);
        p0.equipment.front[0] = {1U, 1U, 1U};
        apply_span(p0.script, 504, 506, 0x40);
        if (protected_target) {
            p1.initial.pos_x = 4.8526463568159741;
            p1.initial.pos_y = -2.4862428307533264;
            p1.equipment.special_capacity = p1.equipment.special_remaining = 1U;
        } else {
            apply_span(p0.script, 624, 626, 0x40);
        }
        CombatScenarioConfig config;
        config.participants = {p0, p1};
        CombatScenario scenario(course, config);
        for (unsigned t = 0; t <= (protected_target ? 700U : 900U); ++t) {
            if (t == 499U)
                scenario.probe_set_car_pose(0, 5.482646, -2.439214, 0, 3.141593, 0, 0);
            if (t == 600U && !protected_target) scenario.probe_set_front_remaining(0, 0, 1);
            if (t == 650U && protected_target) {
                constexpr float x = 3.2445969581604F, y = -3.8188905715942F;
                scenario.probe_set_pickups({FunInitialPickup{{{x, y, 0}}, 10U}});
                scenario.probe_set_car_position(1, x, y, 0.01F);
            }
            scenario.step();
            const auto& victim = scenario.car(1);
            if (protected_target && t >= 499U) {
                check(victim.current_health == 100 && victim.fun_last_damage_source == -1 &&
                          scenario.equipment(1).special_remaining == (t < 529U || t >= 650U),
                      "R226 Missile consumes protection and Ammo Up refills it without a hit");
            } else if (!protected_target && t >= 652U) {
                check(victim.car_active == (t >= 772U) && victim.current_health == (t < 772U ? -20 : 60) &&
                          victim.fun_recent_damage_ticks == 692 - static_cast<int>(t) &&
                          victim.fun_last_damage_source == (t < 772U ? 0 : -1) &&
                          fun_barrier_damage_source(victim) == (t < 692U ? 0 : 1),
                      "control: signed clock, cause and barrier attribution across respawn");
            }
        }
    }
    {
        // R219. P2 fires six shots at 504. P0's Homing is already in
        // flight when P1 is destroyed. The next update turns toward P2.
        auto p0 = make_spec(0, model_van, *view_van, p1_grid_pose);
        auto p1 = make_spec(1, model_micro, *view_micro, p1_grid_pose);
        auto p2 = make_spec(2, model_van, *view_van, p1_grid_pose);
        p1.initial.pos_x = p2.initial.pos_x = 4.852646;
        p1.initial.pos_y = -2.439214;
        p1.initial.yaw = 3.141593;
        p1.initial.forward_x = -1.0;
        p1.initial.forward_y = 0.0;
        p2.initial.pos_y = -3.0;
        p2.initial.yaw = 1.570796;
        p0.front_weapon_ids = {1, -1, -1};
        p2.front_weapon_ids = {5, -1, -1};
        p0.muzzle_half_extent = p2.muzzle_half_extent = homing_muzzle_half_extent;
        p0.equipment.front[0] = p2.equipment.front[0] = {1U, 1U, 1U};
        apply_span(p2.script, 504, 506, 0x40);
        apply_span(p0.script, 510, 516, 0x40);
        CombatScenarioConfig config;
        config.participants = {p0, p1, p2};
        CombatScenario scenario(course, config);
        for (unsigned t = 0; t <= 652U; ++t) {
            if (t == 499U)
                scenario.probe_set_car_pose(0, 5.482646, -2.439214, 0, 3.141593, 0, 0);
            scenario.step();
            if (t == 510U)
                check(scenario.shots(0).size() == 1 && scenario.shots(2).size() == 6,
                      "R219 simultaneous Homing and Swarmer pools");
            if (t == 532U || t == 533U) {
                const double dy = t == 532U ? -3.8186414e-8 : -0.00975191314;
                check(scenario.car(1).current_health == -60 && scenario.car(1).fun_last_damage_source == 2 &&
                          scenario.shots(0).size() == 1 &&
                          std::abs(scenario.shots(0)[0].motion.direction.y - dy) < 1.e-6,
                      "R219 Homing turns the update after P2 eliminates P1");
            }
        }
        check(scenario.session().score(2) == 1 && scenario.car(1).car_active &&
                  scenario.car(1).fun_last_damage_source == -1 && scenario.car(1).fun_recent_damage_ticks == -80,
              "R219 P1 reactivation clears P2 credit on the car but preserves P2 score");
    }

    // R225 and R228. Both owners return to a purchased Clustermine.
    // In R225 the first 40 damage comes from P1. Only R228 starts the
    // encounter with prepared low health and a Deathmatch point.
    for (const bool lethal : {false, true}) {
        auto p0 = make_spec(0, model_cluster, *view_cluster, p1_grid_pose);
        auto p1 = make_spec(1, model_van, *view_van, p1_grid_pose);
        p1.initial.pos_x = 4.852646;
        p1.initial.pos_y = -3.5;
        p1.initial.yaw = 1.570796;
        if (!lethal) {
            p1.front_weapon_ids = {1, -1, -1};
            p1.equipment.front[0] = {1U, 1U, 1U};
            p1.muzzle_half_extent = homing_muzzle_half_extent;
            apply_span(p1.script, 504, 506, 0x40);
        }
        p0.rear_weapon_id = rear_cluster;
        p0.equipment.rear_remaining = 1U;
        apply_span(p0.script, 530, 536, 0x80);
        apply_key_span(p0.script, 537, lethal ? 570 : 562, 1);
        apply_key_span(p0.script, lethal ? 570 : 563, 650, 2);
        CombatScenarioConfig config;
        config.participants = {p0, p1};
        CombatScenario scenario(course, config);
        for (unsigned t = 0; t <= (lethal ? 800U : 780U); ++t) {
            if (t == 490U && lethal) {
                scenario.probe_set_health(0, 20);
                scenario.probe_set_deathmatch_point(0);
            }
            if (t == 499U)
                scenario.probe_set_car_pose(0, 4.852646, -2.139214, 0, 3.141593, 0, 0);
            scenario.step();
            const auto& owner = scenario.car(0);
            if (!lethal && t >= 567U) {
                check(owner.car_active && owner.current_health == (t < 615U ? 40 : 0) &&
                          owner.fun_last_damage_source == (t < 615U ? 1 : 0) &&
                          !owner.fun_self_damage_penalty && scenario.session().combat_result(0, 0) == 0,
                      "R225 zero health keeps P0 active and records no destruction");
            }
            if (lethal && t >= 490U && t < 621U)
                check(scenario.session().score(0) == 1 && owner.current_health == 20,
                      "R228 prepared point survives until owner contact");
            if (lethal && t >= 621U) {
                check(owner.car_active == (t >= 741U) && owner.current_health == (t < 741U ? -20 : 80) &&
                          owner.fun_last_damage_source == (t < 741U ? 0 : -1) &&
                          owner.fun_recent_damage_ticks == 661 - static_cast<int>(t) &&
                          !owner.fun_self_damage_penalty && scenario.session().score(0) == 0 &&
                          scenario.session().combat_result(0, 0) == 1 &&
                          scenario.session().combat_result(0, 1) == 0,
                      "R228 self-destruction consumes one point and respawns after 120 updates");
            }
        }
    }

    // Prepared Active Armor and purchased standard mine: mcr13-r39-armored-mine-a.
    {
        Setup setup{model_van, p0_rear_pose, 0, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 600U},
                    false, false};
        setup.p1_protected = true;
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[599] == 60 && r.p1_health[600] == 60 &&
                  r.p1_protection[599] == 1U && r.p1_protection[600] == 0U,
              "armored mine: protection consumed at tick 600 without health loss");
        check(r.rear_items[599] == 1U && r.rear_items[600] == 0U,
              "armored mine: blocked contact still consumes the object");
        check(std::fabs(r.p1_y[600] - (-1.302582626860951)) < 2e-6,
              "armored mine: target position matches original at contact");
        const auto& shield = r.p1_shield_position[600];
        check(r.shield_cue_count[600] == 1U && shield &&
                  std::fabs((*shield)[0] - 4.852646350860596F) < 2e-6F &&
                  std::fabs((*shield)[1] - (-1.3025826215744019F)) < 2e-6F,
              "armored mine: shield request position matches original key 416");
    }

    // Prepared Active Armor and purchased EMP mine: mcr13-r40-armored-emp-mine-b.
    {
        Setup setup{model_van, p0_rear_pose, rear_mine_emp, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 599U},
                    false, false};
        setup.p1_protected = true;
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[599] == 60 && r.p1_health[600] == 50 &&
                  r.p1_protection[599] == 1U && r.p1_protection[600] == 0U,
              "armored EMP mine: ten health lost and protection consumed at tick 600");
        check(r.p1_emp_mask[599] == 0U && r.p1_emp_mask[600] == 0U &&
                  r.p1_emp_mask[640] == 0U && r.rear_items[599] == 1U && r.rear_items[600] == 0U,
              "armored EMP mine: electronics effect blocked and mine consumed");
        const auto& shield = r.p1_shield_position[600];
        check(r.shield_cue_count[600] == 1U && shield &&
                  std::fabs((*shield)[0] - 4.852646350860596F) < 2e-6F &&
                  std::fabs((*shield)[1] - (-1.3025826215744019F)) < 2e-6F,
              "armored EMP mine: shield request position matches original key 416");
    }

    // Case 1: EMP mine (P0 Van drops at 504, P1 scripted up over 500..598).
    {
        Setup setup{model_van, p0_rear_pose, rear_mine_emp, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 599U},
                    false, false};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[599] == 60 && r.p1_health[600] == 50, "EMP mine: P1 60 -> 50 at tick 600");
        check(r.p1_emp_mask[599] == 0U && r.p1_emp_mask[600] == 8U,
              "EMP mine: EMP mask 8 first set at tick 600");
        check(r.p1_emp3[600] == 360, "EMP mine: effect counter 3 is 360 at tick 600");
        check(r.p0_health[700] == 100, "EMP mine: P0 is not hit by its own mine");
        check(r.rear_items[599] == 1U && r.rear_items[600] == 0U,
              "EMP mine: the object is consumed by the tick-600 hit");
        check(std::fabs(r.p1_vx[601] - (-0.034578070748788388)) < 1e-7,
              "EMP mine: P1 vx at tick 601 matches the original (-0.0345781)");
        check(std::fabs(r.p1_vy[601] - 1.904180289914) < 1e-7,
              "EMP mine: P1 vy at tick 601 matches the original (1.9041803)");
        check(std::fabs(r.p1_y[601] - (-1.286713)) < 1e-6,
              "EMP mine: P1 y at tick 601 matches the original (-1.286713)");
    }

    // Case 2: cluster mine (P0 model 6 drops at 504; P1 parked): expiry at 612, eight fragments.
    {
        Setup setup{model_cluster, p0_rear_pose, rear_cluster, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::nullopt, false, false};
        const auto r = run_pair(course, *view_cluster, *view_micro, setup);
        check(r.rear_items[504] == 1U && r.rear_items[611] == 1U && r.rear_items[612] == 0U,
              "cluster: live from 504 and expired at tick 612 (lifetime 108)");
        check(r.p0_shots[611] == 0U && r.p0_shots[612] == 8U,
              "cluster: eight fragment shots appear at the expiry tick 612");
        check(r.p1_health[700] == 60, "cluster: parked P1 is not hit by the fragments");
        check(r.p0_health[700] == 80, "cluster: P0 (model 6) takes no self damage");
    }

    // Purchased Ram-Booster against prepared P1 armor: mcr13-r44-armored-ram-a.
    {
        Setup setup{model_van, p0_ram_pose, -1, 0U, 0U, 0U, 0U,
                    std::pair<std::uint64_t, std::uint64_t>{500U, 640U}, std::nullopt,
                    true, true};
        setup.p1_protected = true;
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[597] == 60 && r.p1_health[598] == 60 && r.p1_health[654] == 52 &&
                  r.p1_protection[597] == 1U && r.p1_protection[598] == 0U,
              "protected Ram-Booster collision blocks 31 then takes 8 on second contact");
        const auto& cues = r.tick598_cues;
        check(cues.size() == 2U, "protected collision emits shield and spark requests");
        if (cues.size() == 2U) {
            const std::array<unsigned, 2U> keys{416U, 368U};
            for (std::size_t i = 0; i < keys.size(); ++i)
                check(sound_for_cue_event(cues[i]) &&
                          static_cast<unsigned>(*sound_for_cue_event(cues[i])) == keys[i] &&
                          cues[i].has_position &&
                          std::fabs(cues[i].position[0] - 4.852646350860596F) < 2e-5F &&
                          std::fabs(cues[i].position[1] - (-2.430558919906616F)) < 2e-5F,
                      "protected collision cue order and position match original");
        }
    }

    // Case 3: Ram-Booster (P0 model 4 with the source flag drives into the parked P1).
    {
        Setup setup{model_van, p0_ram_pose, -1, 0U, 0U, 0U, 0U,
                    std::pair<std::uint64_t, std::uint64_t>{500U, 640U}, std::nullopt,
                    true, true};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[597] == 60 && r.p1_health[598] == 29,
              "Ram-Booster: P1 60 -> 29 at tick 598 (tripled impulse, damage 31)");
        check(r.p1_health[653] == 29 && r.p1_health[654] == 21,
              "Ram-Booster: P1 29 -> 21 at tick 654 (damage 8)");
        check(r.p0_health[597] == 100 && r.p0_health[598] == 99 && r.p0_health[700] == 99,
              "Ram-Booster: P0 takes its own normal damage 1 and nothing more");
    }
    // Control: the same geometry with no purchase (source flag clear).
    {
        Setup setup{model_van, p0_ram_pose, -1, 0U, 0U, 0U, 0U,
                    std::pair<std::uint64_t, std::uint64_t>{500U, 640U}, std::nullopt,
                    false, true};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[597] == 60 && r.p1_health[598] == 53,
              "Ram control: P1 60 -> 53 at tick 598 (plain impulse, damage 7)");
        check(r.p1_health[700] == 53, "Ram control: no second contact for the plain impulse");
        check(r.p0_health[598] == 99 && r.p0_health[700] == 99,
              "Ram control: P0 takes damage 1, the same as the purchased run");
    }

    // Case 4: glue (P0 Van drops glue at 504; P1 scripted up over 500..598). The original sets
    // the glue flag at tick 601 and P1's planar speed falls from 1.907 to 0 at tick 602.
    {
        Setup setup{model_van, p0_rear_pose, rear_glue, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 599U},
                    false, false};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(!r.p1_glue[600] && r.p1_glue[601], "glue: P1 glue flag first set at tick 601");
        check(r.p1_health[900] == 60, "glue: glue deals no damage to P1");
        check(std::fabs(r.p1_vy[601] - 1.9070137202868294) < 1e-7,
              "glue: P1 vy at tick 601 matches the original (1.9070137)");
        check(std::fabs(r.p1_vx[602]) < 1e-12 && std::fabs(r.p1_vy[602]) < 1e-12,
              "glue: P1 planar speed is zero at tick 602 (2*v^5 loss, one tick)");
        check(std::fabs(r.p1_y[602] - (-1.2866908458585609)) < 1e-8,
              "glue: P1 stays at y -1.2866908 on the glue");
    }
    // Case 5: fragment hit on the parked P1 (P0 model 6 drops the cluster at 504, 0.30 north
    // of P1). The fragment aimed at -Y reaches P1 at tick 739 (60 -> 40, 20 damage).
    {
        Setup setup{model_cluster, p0_cluster_hit_pose, rear_cluster, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::nullopt, false, false};
        const auto r = run_pair(course, *view_cluster, *view_micro, setup);
        check(r.p1_health[738] == 60 && r.p1_health[739] == 40,
              "fragment hit: P1 60 -> 40 at tick 739 (one 20-damage fragment)");
        check(r.p1_health[900] == 40, "fragment hit: no further fragment hits P1");
        check(r.p0_health[900] == 80, "fragment hit: the deployer P0 takes no damage");
        check(std::fabs(r.p1_y[499] - (-2.4392135366797447)) < 1e-12,
              "fragment hit: P1 is not displaced at tick 499 (no car-to-car overlap)");
    }
    // MCR-13 moving-target pilots (analysis/evidence/MCR-13-MOVING-TARGET-PILOTS.md). P1 (Micro)
    // is driven +Y from its grid cell by the P1 throttle span [start, end); each case replays one
    // Original capture. Expected rows are the observed Original health and flag ticks.
    {
        // EMP-Missile (ID 6, Van) fired at 516 at the standoff; P1 drives 500..560 (mcr13-emp-moving-b).
        Setup setup{model_van, p0_homing_pose, -1, 0U, 0U, 0U, 0U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 560U},
                    false, false, 6, 516U, 518U, homing_muzzle_half_extent, false, 1U, std::nullopt};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[540] == 60 && r.p1_health[541] == 50,
              "EMP moving: P1 60 -> 50 at tick 541 (Original row, moving target)");
        check(r.p1_emp_mask[540] == 0U && r.p1_emp_mask[541] != 0U,
              "EMP moving: the EMP flag is set at tick 541");
        check(std::fabs(r.p1_y[540] - (-2.2103316847026746)) < 1e-6,
              "EMP moving: P1 y at tick 540 matches the Original-compared replay");
    }
    {
        // Swarmer (ID 5, Van) fired at 504; P1 drives 500..560 (mcr13-swarmer-moving-a).
        Setup setup{model_van, p0_homing_pose, -1, 0U, 0U, 0U, 0U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 560U},
                    false, false, 5, 504U, 506U, homing_muzzle_half_extent, false, 1U, std::nullopt};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[535] == 60 && r.p1_health[536] == 40 && r.p1_health[537] == 20 &&
                  r.p1_health[538] == 0,
              "Swarmer moving: P1 hit at 536, 537 and 538 (60 -> 40 -> 20 -> 0)");
    }
    {
        // Disruptor (ID 8, Pickup) fired at 510 at the standoff; P1 drives 500..560
        // (mcr13-disruptor-moving-a): one penetration of the moving car, no second hit.
        float pickup_half_extent = 0.0F;
        std::memcpy(&pickup_half_extent, &pickup_half_extent_bits, sizeof(pickup_half_extent));
        Setup setup{model_pickup, p0_homing_pose, -1, 0U, 0U, 0U, 0U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 560U},
                    false, false, 8, 510U, 512U, pickup_half_extent, false, 1U, std::nullopt};
        const auto r = run_pair(course, *view_pickup, *view_micro, setup);
        check(r.p1_health[535] == 60 && r.p1_health[536] == 40,
              "Disruptor moving: P1 60 -> 40 at tick 536 (one penetration)");
        check(r.p1_health[900] == 40, "Disruptor moving: no second hit on the moving car");
    }
    {
        // Moving car into glue (mcr13-glue-moving-a): P0 (Van) drops glue at 504 at y -2.1; P1
        // drives 500..598 and reaches the glue at 542 at about 1.40 units/s.
        Setup setup{model_van, p0_glue_moving_pose, rear_glue, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{500U, 599U},
                    false, false};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(!r.p1_glue[541] && r.p1_glue[542], "glue moving: glue flag first set at tick 542");
        check(std::fabs(r.p1_vy[541] - 1.3996903577958082) < 1e-6,
              "glue moving: P1 vy at tick 541 matches the Original-compared replay (1.39969)");
        check(std::fabs(r.p1_vy[543] - 0.041666666666666664) < 1e-6 &&
                  std::fabs(r.p1_vx[543]) < 1e-9,
              "glue moving: P1 speed falls to 0.0417 at tick 543");
        check(r.p1_health[900] == 60, "glue moving: glue deals no damage to the moving P1");
    }
    {
        // Moving car into cluster fragments (mcr13-cluster-moving-a): P0 (model 6) drops the
        // cluster at 504; P1 drives 640..680 and is hit by fragments at 668 and 687.
        Setup setup{model_cluster, p0_cluster_hit_pose, rear_cluster, 500U, 506U, 0x85U, 545U,
                    std::nullopt, std::pair<std::uint64_t, std::uint64_t>{640U, 680U},
                    false, false};
        const auto r = run_pair(course, *view_cluster, *view_micro, setup);
        check(r.p1_health[667] == 60 && r.p1_health[668] == 40,
              "cluster moving: P1 60 -> 40 at tick 668 (fragment hit on a moving car)");
        check(r.p1_health[686] == 40 && r.p1_health[687] == 20,
              "cluster moving: second fragment hit at tick 687 (40 -> 20)");
        check(std::fabs(r.p1_vy[667] - 1.0206978813822882) < 1e-6,
              "cluster moving: P1 speed at tick 667 matches the Original-compared replay (1.0207)");
        check(r.p0_health[900] == 80, "cluster moving: the deployer P0 takes no damage");
    }
    // Purchased machine gun and low-health draws: mcr13-r50-low-health-rng-a.
    {
        Setup setup{model_micro, p0_machinegun_pose, -1, 0U, 0U, 0U, 0U,
                    std::nullopt, std::nullopt, false, false, 0, 504U, 800U,
                    0.08921387046575546F};
        setup.front_rounds = 10U;
        setup.cosmetic_seed = 0xd2f65b55U;
        const auto r = run_pair(course, *view_micro, *view_micro, setup);
        const std::vector<std::pair<std::uint64_t, unsigned>> original{
            {510U, 384U}, {534U, 385U}, {558U, 385U}, {582U, 385U}, {606U, 387U},
            {630U, 385U}, {654U, 387U}, {678U, 386U}, {702U, 387U}, {726U, 386U}};
        check(r.projectile_sounds == original && r.p1_health[630] == 24 && r.p1_health[726] == 0,
              "machine-gun impact variants include captured low-health RNG draws");
    }

    {
        // mcr13-r77-armor-mine-order-a: the original allocated repair after
        // the purchased mine in the same bucket, then prepared P1 at both.
        FunObjectClock clock;
        FunRearMineWorld rear(course.world_half_extent(), nullptr, &clock);
        FunRefillWorld pickups(course, &clock);
        auto p0 = make_spec(0, model_van, *view_van, p1_grid_pose);
        auto p1 = make_spec(1, model_micro, *view_micro, p1_grid_pose);
        CombatScenarioConfig config;
        config.participants = {p0, p1};
        CombatScenario fixture(course, config);
        auto owner = fixture.car(0U);
        auto victim = fixture.car(1U);
        owner.pos_x = victim.pos_x = 4.8526458740234375;
        owner.pos_y = victim.pos_y = -1.2000000476837158;
        owner.pos_z = victim.pos_z = 0.0;
        owner.wheel_positions_valid = victim.wheel_positions_valid = false;
        victim.current_health = 20;
        victim.max_health = 60;
        FunRefillState owner_gear{}, victim_gear{};
        owner_gear.rear_remaining = 1U;
        auto rear_update = rear.deploy(owner, owner_gear, 0U, 0, true);
        pickups.probe_set_objects({{{{4.8526458740234375F, -1.2000000476837158F, 0.0F}, 0U, 0}, 9U}});
        RearContactTarget target{1U, victim, fixture.params(1U), victim_gear};
        FunRefillWorld::Collected collected;
        rear.contact_pass(std::span<RearContactTarget>(&target, 1U), rear_update, &pickups, &collected);
        check(victim.current_health == 30 && collected.armor == 1U &&
                  rear_update.contacts.size() == 1U && pickups.objects().empty() && rear.mines().empty(),
              "mixed armor and mine: original round-77 health and consumption match");
    }
    {
        // mcr13-r76-projectile-mine-a: purchased mine and prepared Missile,
        // P1 protection, position and Missile XYZ at the same mine at 520.
        auto p0 = make_spec(0, model_van, *view_van, p1_grid_pose);
        auto p1 = make_spec(1, model_micro, *view_micro, p1_grid_pose);
        p0.initial.pos_x = from_bits(0x4015ee3ae0665008ULL);
        p0.initial.pos_y = from_bits(0xc003e3d348000000ULL);
        p0.front_weapon_ids = {3, -1, -1};
        p0.equipment.front[0] = {1U, 1U, 1U};
        p0.muzzle_half_extent = homing_muzzle_half_extent;
        p0.rear_weapon_id = 0;
        p0.equipment.rear_remaining = 1U;
        for (std::size_t t = 500; t < 506; ++t) {
            p0.script[t].fire_held[0] = true;
            p0.script[t].rear_held = true;
        }
        CombatScenarioConfig config;
        config.participants = {p0, p1};
        CombatScenario scenario(course, config);
        CombatCueLog cue_log;
        CombatCueLog projectile_log;
        std::uint32_t cosmetic_rng = 0xd2f65b55U;
        scenario.set_cue_sink(&cue_log);
        scenario.set_cosmetic_trace(&cosmetic_rng, &projectile_log);
        for (std::uint64_t tick = 0; tick <= 520U; ++tick) {
            if (tick == 499U)
                scenario.probe_set_car_pose(0U, 4.852646, -1.2, 0.0, 1.570796, 0.0, 0.0);
            if (tick == 510U) {
                const auto& car = scenario.car(0U);
                scenario.probe_set_car_position(0U, car.pos_x + 0.6, car.pos_y, car.pos_z);
            }
            if (tick == 520U) {
                const auto& mines = scenario.all_rear_objects();
                check(mines.size() == 1U, "mixed impact: original-style purchased mine remains live");
                if (mines.size() == 1U) {
                    const auto mine = mines.front();
                    scenario.probe_set_car_position(1U, mine.x, mine.y, mine.z);
                    scenario.probe_set_protection(1U, 1U);
                    check(scenario.probe_set_missile_position(0U, mine.x - 0.03F,
                                                             mine.y - 0.06F, mine.z + 0.04F),
                          "mixed impact: prepared original-style Missile exists");
                }
            }
            scenario.step();
        }
        check(scenario.car(0U).current_health == 100 && scenario.car(1U).current_health == 30 &&
                  scenario.equipment(1U).special_remaining == 0U && scenario.all_rear_objects().empty(),
              "mixed impact: original P1 protection and 60-to-30 mine damage match");
        check(scenario.hits_received(1U).size() == 1U && scenario.hits_received(1U)[0].blocked,
              "mixed impact: P1 protection blocks the Missile before mine contact");
        std::vector<unsigned> rear_keys;
        for (const auto& cue : cue_log.events()) {
            const auto sound = sound_for_cue_event(cue);
            if (cue.tick == 520U && sound) rear_keys.push_back(static_cast<unsigned>(*sound));
        }
        std::vector<unsigned> projectile_keys;
        for (const auto& cue : projectile_log.events()) {
            const auto sound = sound_for_cue_event(cue);
            if (cue.tick == 520U && sound) projectile_keys.push_back(static_cast<unsigned>(*sound));
        }
        check(projectile_keys == std::vector<unsigned>{416U} && rear_keys == std::vector<unsigned>{409U},
              "mixed impact: projectile shield and mine cues match original at tick 520");
    }

    // Purchased Missile and scripted moving P1: mcr13-r46-moving-missile-a.
    {
        Setup setup{model_van, p0_moving_missile_pose, -1, 0U, 0U, 0U, 0U, std::nullopt,
                    std::pair<std::uint64_t, std::uint64_t>{500U, 560U}, false, false,
                    3, 504U, 506U, homing_muzzle_half_extent};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[529] == 60 && r.p1_health[530] == 20 && r.p1_health[700] == 20,
              "moving Missile: P1 takes 40 damage once at tick 530");
        check(std::fabs(r.p1_y[530] - (-2.3132937381811116)) < 1e-8 &&
                  std::fabs(r.p1_vx[530] - (-0.03892556806573972)) < 1e-8 &&
                  std::fabs(r.p1_vy[530] - 0.59366022016587527) < 1e-8,
              "moving Missile: target position and impact velocity match original");
    }

    // Case 6: moving-target Homing (P0 Van at y -2.139 fires at 504; P1 Micro drives +Y over
    // 500..559). The original hits P1 at tick 537 (60 -> 20) and the shot does not hit again.
    {
        Setup setup{model_van, p0_homing_pose, -1, 0U, 0U, 0U, 0U, std::nullopt,
                    std::pair<std::uint64_t, std::uint64_t>{500U, 560U}, false, false,
                    front_homing, 504U, 506U, homing_muzzle_half_extent};
        const auto r = run_pair(course, *view_van, *view_micro, setup);
        check(r.p1_health[536] == 60 && r.p1_health[537] == 20,
              "homing: moving P1 is hit at tick 537 (one 40-damage hit)");
        check(r.p1_health[900] == 20, "homing: no second hit on the moving P1");
        check(std::fabs(r.p1_y[537] - (-2.2439186991496545)) < 1e-9,
              "homing: P1 y at tick 537 matches the original");
        check(std::fabs(r.p1_vy[537] - 0.9656289302606276) < 1e-9,
              "homing: P1 vy at tick 537 matches the original");
    }

    {
        // r70: purchased Homing hits moving P1 while a second opponent is present.
        auto p0 = make_spec(0, model_van, *view_van, p1_grid_pose);
        auto p1 = make_spec(1, model_micro, *view_micro, p1_grid_pose);
        auto p2 = make_spec(2, model_micro, *view_micro, p1_grid_pose);
        p0.initial.pos_x = from_bits(0x4015ee3ae0665008ULL);
        p0.initial.pos_y = from_bits(0xc003e3d348000000ULL);
        p2.initial.pos_x = 4.222646;
        p2.initial.pos_y = -2.8;
        p2.initial.yaw = 1.570796;
        p2.initial.forward_x = 0.0;
        p2.initial.forward_y = 1.0;
        p0.front_weapon_ids = {front_homing, -1, -1};
        p0.equipment.front[0] = {1U, 1U, 1U};
        p0.muzzle_half_extent = homing_muzzle_half_extent;
        for (std::size_t t = 504; t <= 506; ++t) p0.script[t].fire_held[0] = true;
        apply_span(p1.script, 500U, 560U, 0x01U);
        CombatScenarioConfig config;
        config.participants = {p0, p1, p2};
        CombatScenario scenario(course, config);
        for (std::uint64_t tick = 0; tick <= 900U; ++tick) {
            if (tick == 499U)
                scenario.probe_set_car_pose(0U, 5.482646, -2.139, 0.0, 3.141593, 0.0, 0.0);
            scenario.step();
            if (tick == 536U)
                check(scenario.car(1U).current_health == 60,
                      "three-car Homing: moving P1 is intact before impact");
            if (tick == 537U) {
                check(scenario.car(1U).current_health == 20 && scenario.car(2U).current_health == 60,
                      "three-car Homing: original impact damages only moving P1");
                check(std::fabs(scenario.car(1U).pos_y - (-2.2439186991496545)) < 1e-9 &&
                          std::fabs(scenario.car(1U).vel_y - 0.9656289302606276) < 1e-9,
                      "three-car Homing: target position and impact velocity match original");
            }
        }
        check(scenario.car(1U).current_health == 20 && scenario.car(2U).current_health == 60,
              "three-car Homing: no subsequent damage to either opponent");
    }

    {
        // r69: purchased Homing, one moving and one parked opponent. The
        // projectile turns toward P1, then changes direction while P2 becomes
        // nearer; the selected target pointer itself was not traced.
        auto p0 = make_spec(0, model_van, *view_van, p1_grid_pose);
        auto p1 = make_spec(1, model_micro, *view_micro, p1_grid_pose);
        auto p2 = make_spec(2, model_micro, *view_micro, p1_grid_pose);
        p0.initial.pos_x = from_bits(0x4015ee3ae0665008ULL);
        p0.initial.pos_y = from_bits(0xc003e3d348000000ULL);
        p1.initial.pos_x = 4.852646; p1.initial.pos_y = -2.25;
        p2.initial.pos_x = 4.552646; p2.initial.pos_y = -2.64;
        for (auto* p : {&p1, &p2}) {
            p->initial.yaw = 1.570796;
            p->initial.forward_x = 0.0;
            p->initial.forward_y = 1.0;
        }
        p0.front_weapon_ids = {front_homing, -1, -1};
        p0.equipment.front[0] = {1U, 1U, 1U};
        p0.muzzle_half_extent = homing_muzzle_half_extent;
        for (std::size_t t = 504; t <= 506; ++t) p0.script[t].fire_held[0] = true;
        apply_span(p1.script, 500U, 560U, 0x01U);
        CombatScenarioConfig config;
        config.participants = {p0, p1, p2};
        CombatScenario scenario(course, config);
        struct Sample { std::uint64_t tick; float x, y, dy; };
        constexpr std::array<Sample, 6U> samples{{
            {504U, 5.337757111F, -2.439168692F, 0.005235876F},
            {540U, 4.828006268F, -2.352153301F, 0.318835199F},
            {544U, 4.750505924F, -2.323292255F, 0.366907090F},
            {545U, 4.730441093F, -2.315685034F, 0.354515374F},
            {549U, 4.646234035F, -2.287034512F, 0.302473813F},
            {560U, 4.388484478F, -2.205240488F, 0.302473813F},
        }};
        std::size_t next = 0U;
        for (std::uint64_t tick = 0; tick <= 560U; ++tick) {
            if (tick == 499U)
                scenario.probe_set_car_pose(0U, 5.482646, -2.439214, 0.0, 3.141593, 0.0, 0.0);
            scenario.step();
            if (tick != samples[next].tick) continue;
            const auto& expected = samples[next++];
            const auto& shots = scenario.shots(0U);
            check(shots.size() == 1U, "three-car Homing remains live at captured sample");
            if (shots.size() == 1U)
                check(std::fabs(shots[0].motion.position.x - expected.x) < 2e-5F &&
                          std::fabs(shots[0].motion.position.y - expected.y) < 2e-5F &&
                          std::fabs(shots[0].motion.direction.y - expected.dy) < 2e-5F,
                      "three-car Homing trajectory matches original sample");
            check(scenario.car(1U).current_health == 60 && scenario.car(2U).current_health == 60,
                  "three-car Homing misses both opponents in the captured window");
        }
        check(next == samples.size(), "all three-car Homing samples checked");

        // Deliberate counterfactual: without P2, the native missile continues
        // turning toward P1 at 545 and diverges from the captured trajectory.
        config.participants = {p0, p1};
        CombatScenario p1_only(course, config);
        for (std::uint64_t tick = 0; tick <= 545U; ++tick) {
            if (tick == 499U)
                p1_only.probe_set_car_pose(0U, 5.482646, -2.439214, 0.0, 3.141593, 0.0, 0.0);
            p1_only.step();
        }
        const auto& counterfactual = p1_only.shots(0U);
        check(counterfactual.size() == 1U &&
                  std::fabs(counterfactual[0].motion.direction.y - 0.379234016F) < 2e-5F &&
                  std::fabs(counterfactual[0].motion.direction.y - 0.354515374F) > 0.02F,
              "removing P2 changes the native turn at the original transition");
    }

    {
        // Natural two-car sequence (mcr13-mine-natural-a: no prepared pose, a mine bought for P0,
        // P1 scripted to meet P0). Car-to-car contact at 584 (P0 100 to 94, P1 60 to 55). At 628
        // P0 takes a course-boundary hit (94 to 85) that turns its velocity inside the tick, and P1
        // follows at 629 (55 to 51). The Original runs every car's motion, then the car-to-car pass
        // (FUN_0040d9b0 at 0x4202a0..0x4202e2), then each car's ground and barrier pass
        // (0x420306..0x42038e). The 628 pair therefore sees the pre-barrier state and no impulse;
        // a barrier applied before the pair gives native P0 16 damage at 628 instead of 9.
        // Expected values are the Original's telemetry rows (qa-io/fun_duel_emp.bin, post-step).
        // The poses are the replay's argv for this run (pair_compare.json native_command).
        const double natural_yaw = from_bits(0x3ff921fb54524550ULL);
        const Pose natural_p0{0x4015ee3ae0665008ULL, 0xc003e3d348000000ULL, 0xbf2b4e81c71c71c7ULL,
                              0xbdec306f72d00000ULL, 0x3ff0000000000000ULL, natural_yaw};
        const Pose natural_p1{0x4013691c2042fee5ULL, 0xc003838263000000ULL, 0xbf2b4e81c71c71c7ULL,
                              0xbdec306f72d00000ULL, 0x3ff0000000000000ULL, natural_yaw};
        CombatParticipantSpec p0 = make_spec(0, model_van, *view_van, natural_p0);
        CombatParticipantSpec p1 = make_spec(1, model_micro, *view_micro, natural_p1);
        // The same zero-upgrade profile as run_pair and the replay (native_levels 0,0,0).
        for (CombatParticipantSpec* spec : {&p0, &p1}) {
            spec->engine_upgrade_level = 0;
            spec->tire_upgrade_level = 0;
            spec->armor_upgrade_level = 0;
            const auto params = OriginalVehicleParameters::from_model_index(spec->model_index, 0, 0, 0);
            spec->initial.max_health = params.max_health;
            spec->initial.current_health = params.max_health;
        }
        p0.rear_weapon_id = 0;  // mine: one charge bought in the garage
        p0.equipment.rear_remaining = 1U;
        p0.equipment.rear_factor = 1U;
        p0.equipment.rear_multiplier = 1U;
        apply_key_span(p0.script, 500U, 506U, 0x81U);
        apply_key_span(p0.script, 506U, 640U, 0x01U);
        apply_key_span(p1.script, 500U, 580U, 0x09U);
        apply_key_span(p1.script, 580U, 640U, 0x01U);
        p0.collision_extents = p0_extents;
        p0.collision_mass = p0_mass;
        p1.collision_extents = p1_extents;
        p1.collision_mass = p1_mass;
        CombatScenarioConfig config;
        config.participants = {p0, p1};
        config.vehicle_collisions = true;
        CombatScenario scenario(course, config);
        struct Sample {
            std::int32_t h0{}, h1{};
            double x0{}, y0{}, vx0{}, vy0{}, x1{}, y1{}, vx1{}, vy1{};
        };
        std::vector<Sample> samples;
        for (std::uint64_t t = 0; t <= 640U; ++t) {
            const auto& record = scenario.step();
            const auto& a = record.participants[0];
            const auto& b = record.participants[1];
            samples.push_back({a.health, b.health, a.position[0], a.position[1], a.velocity[0],
                               a.velocity[1], b.position[0], b.position[1], b.velocity[0],
                               b.velocity[1]});
        }
        const auto near = [](double value, double expected) {
            return std::fabs(value - expected) < 1e-6;
        };
        check(samples[583].h0 == 100 && samples[584].h0 == 94 && samples[583].h1 == 60 &&
                  samples[584].h1 == 55,
              "natural contact: car-to-car at 584 takes P0 100 to 94 and P1 60 to 55");
        check(samples[627].h0 == 94 && samples[628].h0 == 85 && samples[628].h1 == 55,
              "natural boundary hit: P0 takes 9 at 628 (not 16) and P1 is unhurt there");
        check(samples[629].h0 == 75 && samples[629].h1 == 51 && samples[640].h0 == 75 &&
                  samples[640].h1 == 51,
              "natural contacts: P0 75 and P1 51 from 629 to 640");
        check(near(samples[628].x0, 5.845337025446763) && near(samples[628].y0, -1.2810246893601966) &&
                  near(samples[628].vx0, -1.094681978225708) &&
                  near(samples[628].vy0, 0.7948752045631409),
              "natural boundary hit: P0 position and velocity at 628 match the Original");
        check(near(samples[629].x1, 5.680895712779938) && near(samples[629].y1, -1.3291626885900458) &&
                  near(samples[629].vx1, -0.4098062142729759) &&
                  near(samples[629].vy1, 0.7749346494674683),
              "natural car-to-car at 629: P1 position and velocity match the Original");
        check(near(samples[640].vx0, -0.20727453975390084) &&
                  near(samples[640].vy0, 0.9700557989938435),
              "natural sequence: P0 velocity at 640 matches the Original");
    }

    if (failures == 0) std::cout << "PASS: fun_rear_pair_asset\n";
    return failures == 0 ? 0 : 1;
}
