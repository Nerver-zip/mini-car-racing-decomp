// MCR-13 native replay of a two-car front-weapon run (QA aid; not in ctest).
//
// Counterpart of the purchase and prepared-standoff pilots (fun_purchase_contact_run.py,
// fun_standoff_run.py). Builds the world-N course from the read-only canonical DAT and
// runs CombatScenario with two real vehicle models:
//   participant 0: MODEL0, one front weapon WEAPON in slot 0 with ROUNDS rounds,
//                  placed at P0_POSE at tick 0 (the original shim places it at POSE_TICK),
//                  front key held FIRE_TICK..HOLD_UNTIL (script index = tick);
//   participant 1: MODEL1, parked at P1_POSE with a neutral script and no equipment, unless
//                  FUN_PAIR_P1_WEAPON (below) gives it one front weapon (MCR-13 round 16).
// Pose values are signed micro-units or exact double bit patterns (0x...), as in
// fun_proj_native_replay.cpp. Vehicle upgrade levels are the production defaults
// (engine 2, tire 2, armor 0), as in production_participant.
//
// Output (stdout, CSV). One row per participant per tick, then one row per live shot:
//   kind=p,tick,id,active,health,protection,emp_mask,emp0..emp5,x,y,vx,vy,ammo,glue,fx,fy,
//        z,vz,extra_remaining,booster_timer,contact_state
//   kind=s,tick,id,slot,x,y,z,dx,dy,dz,speed,ground,weapon,layer,lifetime,hit_mask
// Build (dev libraries; no game assets needed to build):
//   c++ -std=c++20 -O1 -Iinclude -o /tmp/fun_pair_replay analysis/qa_harness/fun_pair_replay.cpp
//       build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
// Usage (one line): DAT WORLD MODEL0 WEAPON ROUNDS P0_POSE(6) MODEL1 P1_POSE(6)
//       FIRE_TICK HOLD_UNTIL END_TICK HALF_EXTENT_BITS
//   P_POSE = X Y Z YAW FX FY ; HALF_EXTENT_BITS = float bits of the model half extent.
//
// Probe-only environment (unset means none; the compare script sets FUN_PAIR_LEVELS):
//   FUN_PAIR_LEVELS=engine,tire,armor   upgrade levels of both cars (default 2,2,0 from
//       production_participant; the purchase profiles use 0,0,0).
//   FUN_PAIR_P1_VEL=vx,vy, FUN_PAIR_P1_GRIP=0|1, FUN_PAIR_P1_EMP=mask   P1 start state
//       (used to probe the post-impact decay without a projectile).
//   FUN_PAIR_MIXED_IMPACT_AT=TICK   prepare simultaneous ground and vehicle impacts.
//   FUN_PAIR_EMP_SWEEP_AT=TICK   clone one existing P0 EMP shot to expire three together.
//   FUN_PAIR_REAR_OWNER_RETURN=1   mirror the shim's position-only standard-mine owner return
//       at ticks 525 and 540; requires an existing standard mine at both ticks.
//   FUN_PAIR_REAR_ORDER_SHIFT=1   move P0 X by 0.02 at tick 511, as in the rear-window probe.
//   FUN_PAIR_PRINT_CUES=1   emit q rows for routed projectile requests in manager order.
//   FUN_PAIR_PRINT_REAR_FRAMES=1   emit f rows with each rear object's selected frame.
//   FUN_PAIR_PRINT_PARAMS=1   print P1's contact ellipse and start state, then the run.
//   FUN_PAIR_P1_KEYS=START:END:MASK[,...]   script P1 with shim key masks (see main).
//   FUN_PAIR_P1_WEAPON=ID:ROUNDS   P1 gets one front weapon in slot 0 with ROUNDS rounds, fired by
//       the 0x40 bit of FUN_PAIR_P1_KEYS (MCR-13 round 16, the P1-shooter EMP case). The muzzle
//       half extent is the model's +0x80c (original_model_start_half_extent of P1's model), not the
//       P0 argument, so P1 fires from its own car extent.
//   FUN_PAIR_P2_WEAPON=ID:ROUNDS   same slot for the first extra participant.
//   FUN_PAIR_AMMO_CONTACT=CAR:X,Y,Z   pose a car at the captured Ammo Up on tick 650.
//   FUN_PAIR_LOW_HEALTH=1, FUN_PAIR_DEATHMATCH_POINT=1   P0 inputs at tick 490.
//   FUN_PAIR_VEHICLE_COLLISIONS=1 with FUN_PAIR_COLLISION_P0/P1="ext0,ext1,ext2,ext3,mass[,ram]"
//       enables the opt-in car-to-car step; the ram field sets that participant's Ram-Booster source flag.
//   FUN_PAIR_COLLISION_FIRST_TICK=N   the car-to-car step runs for ticks >= N only (default 0).
//   FUN_PAIR_EXTRA=ID:LEVEL   participant 0 gets the garage extra slot (0 Jumpjets, 1 Nitro)
//       with LEVEL charges; the P0 key masks 0x100 press it (MCR-13 round 14).
//   FUN_PAIR_POSE_AT=TICK:CAR:X,Y,Z,HEADING,VX,VY   sets participant CAR's grounded pose and planar
//       velocity before the update of TICK (MCR-13 follower pilots: a parked car placed behind a car
//       that is already fast). Values use the pose-word grammar (micro-units or 0x bit patterns);
//       HEADING is the yaw in radians (forward = cos, sin). Z must be the course height at X,Y
//       (a point off the mesh destroys the car), and the pose does not revive an inactive car.
//   FUN_PAIR_EXTRA_KEYS=ID=START:END:MASK[,...][;ID=...]   scripts an extra participant (ID 2 and
//       up, FUN_PAIR_EXTRA_CARS order) with the shim's QA key masks, as FUN_PAIR_P1_KEYS does for
//       participant 1 (MCR-13 driver-2 steering, round 10). Unset: the extra cars stay neutral.
//
// Limits: P1 is a parked participant with the same physics as the original car on a
// neutral script; it is not a replay of the original P1 input. Prepared poses are
// applied at tick 0, so the native car is at rest from the start.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_scenario.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <optional>
#include <stdexcept>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

double micro(const char* text) {
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        const auto bits = static_cast<std::uint64_t>(std::strtoull(text, nullptr, 16));
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    return static_cast<double>(std::strtoll(text, nullptr, 10)) / 1000000.0;
}

float float_from_bits(std::uint32_t bits) {
    float value = 0.0F;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

struct Pose {
    double x, y, z, yaw, fx, fy;
};

// Reads one model payload from the DAT and returns the decoded view. The bytes
// must outlive the view, so the caller keeps `storage` alive.
std::optional<mcr::formats::AsphaltDuellMeshPayloadView> load_model(
    std::ifstream& file, const mcr::formats::DatfileIndex& index, std::size_t model_index,
    std::vector<std::byte>& storage) {
    const auto resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(model_index, 8);
    if (!resource) return std::nullopt;
    const auto extent = index.entry(*resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size) return std::nullopt;
    storage.assign(extent->length, std::byte{});
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(storage.data()), storage.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(storage);
    const auto* view = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (!view) return std::nullopt;
    return *view;
}

CombatParticipantSpec make_participant(std::uint8_t id, std::size_t model_index,
                                       const mcr::formats::AsphaltDuellMeshPayloadView& view,
                                       const Pose& pose) {
    auto spec = production_participant(id, model_index, view);
    spec.initial.pos_x = pose.x;
    spec.initial.pos_y = pose.y;
    spec.initial.pos_z = pose.z;
    spec.initial.ground_z = pose.z;
    spec.initial.yaw = pose.yaw;
    spec.initial.forward_x = pose.fx;
    spec.initial.forward_y = pose.fy;
    spec.initial.car_active = true;
    // Unhit cars in the purchase captures have +0xb0c = -(tick + 2).
    // Infer the pre-tick-0 baseline here, outside the production default.
    spec.initial.fun_recent_damage_ticks = -1;
    return spec;
}

bool equip_front(CombatParticipantSpec& spec, const mcr::formats::AsphaltDuellMeshPayloadView& view,
                 const char* text) {
    int id = -1;
    unsigned rounds = 0;
    if (std::sscanf(text, "%d:%u", &id, &rounds) != 2 || id < 0 || id > 8 || rounds == 0U)
        return false;
    spec.front_weapon_ids = {id, -1, -1};
    spec.equipment.front[0] = {1U, rounds, rounds};
    spec.muzzle_half_extent = original_model_start_half_extent(view);
    return true;
}

Pose read_pose(char** argv, int first) {
    return Pose{micro(argv[first]), micro(argv[first + 1]), micro(argv[first + 2]),
                micro(argv[first + 3]), micro(argv[first + 4]), micro(argv[first + 5])};
}

} // namespace

// START:END:MASK[,...] spans in the shim's QA key masks (0x01 up, 0x02 down, 0x04 left,
// 0x08 right, 0x40 front 1, 0x80 rear). The span is HALF-OPEN, [START, END), as in the
// shim's lookup_batch_mask / lookup_p1_key_mask (dinput_qa_shim.c): KEY=500:506 covers
// ticks 500..505. Steering is the full +-1 that the game's driver byte carries
// (driver_steer_i8 = -100 / +100); the original clamps the value the same way.
// Returns false on a malformed spec.
bool apply_key_spans(const char* text, std::vector<CombatScriptInput>& script,
                     std::uint64_t end_tick) {
    std::map<std::uint64_t, std::uint32_t> tick_masks;
    const char* cursor = text;
    while (*cursor) {
        char* end = nullptr;
        const auto start = std::strtoull(cursor, &end, 10);
        if (end == cursor || *end != ':') return false;
        cursor = end + 1;
        const auto last = std::strtoull(cursor, &end, 10);
        if (end == cursor || *end != ':') return false;
        cursor = end + 1;
        const auto mask = std::strtoul(cursor, &end, 0);
        if (end == cursor) return false;
        cursor = end;
        for (auto t = start; t < last && t <= end_tick; ++t) {
            // Accumulate the masks of all spans on this tick first (the shim ORs them in
            // lookup_batch_mask / lookup_p1_key_mask); the direction is applied below.
            tick_masks[t] |= mask;
        }
        if (*cursor == ',') ++cursor;
        else if (*cursor != '\0') return false;
    }
    // Opposite keys of one axis held together give 0 (original_input_from_drive_keys:
    // throttle = up - down, steering = right - left), so an overlap cancels rather than
    // letting the later span win.
    for (const auto& [t, mask] : tick_masks) {
        auto& input = script[t];
        const bool up = (mask & 0x01U) != 0U;
        const bool down = (mask & 0x02U) != 0U;
        const bool left = (mask & 0x04U) != 0U;
        const bool right = (mask & 0x08U) != 0U;
        if (up || down) input.vehicle.throttle = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F);
        if (left || right) input.vehicle.steering = (right ? 1.0F : 0.0F) - (left ? 1.0F : 0.0F);
        if (mask & 0x40U) input.fire_held[0] = true;
        if (mask & 0x80U) input.rear_held = true;
        if (mask & 0x100U) input.extra_held = true;  // QA_KEY_EXTRA (MCR-13 round 14)
    }
    return true;
}

int main(int argc, char** argv) {
    if (argc != 23) {
        std::cerr << "usage: fun_pair_replay DAT WORLD MODEL0 WEAPON ROUNDS X Y Z YAW FX FY "
                     "MODEL1 X Y Z YAW FX FY FIRE_TICK HOLD_UNTIL END_TICK HALF_EXTENT_BITS\n";
        return 2;
    }
    const char* dat_path = argv[1];
    const auto resource = static_cast<std::size_t>(std::strtoul(argv[2], nullptr, 10));
    const auto model0 = static_cast<std::size_t>(std::strtoul(argv[3], nullptr, 10));
    const auto weapon = static_cast<std::int32_t>(std::strtol(argv[4], nullptr, 10));
    const auto rounds = static_cast<std::uint32_t>(std::strtoul(argv[5], nullptr, 10));
    const Pose pose0 = read_pose(argv, 6);
    const auto model1 = static_cast<std::size_t>(std::strtoul(argv[12], nullptr, 10));
    const Pose pose1 = read_pose(argv, 13);
    const auto fire_tick = static_cast<std::uint64_t>(std::strtoull(argv[19], nullptr, 10));
    const auto hold_until = static_cast<std::uint64_t>(std::strtoull(argv[20], nullptr, 10));
    const auto end_tick = static_cast<std::uint64_t>(std::strtoull(argv[21], nullptr, 10));
    const float half_extent = float_from_bits(
        static_cast<std::uint32_t>(std::strtoul(argv[22], nullptr, 10)));

    std::ifstream file(dat_path, std::ios::binary);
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
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
        std::cerr << "FAIL: course extent " << resource << '\n';
        return 1;
    }
    std::vector<std::byte> course_bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(course_bytes.data()), course_bytes.size())) {
        std::cerr << "FAIL: course read " << resource << '\n';
        return 1;
    }
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(course_bytes);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) {
        std::cerr << "FAIL: course decode " << resource << '\n';
        return 1;
    }
    auto world_course = CourseCollisionWorld::from_course_payload(*course);

    std::vector<std::byte> storage0, storage1;
    const auto view0 = load_model(file, *index, model0, storage0);
    const auto view1 = load_model(file, *index, model1, storage1);
    if (!view0 || !view1) {
        std::cerr << "FAIL: vehicle model payload\n";
        return 1;
    }

    CombatScenarioConfig config;
    auto p0 = make_participant(0, model0, *view0, pose0);
    // Probe-only: FUN_PAIR_LEVELS=engine,tire,armor applies to both cars (unset = defaults).
    int levels[3] = {p0.engine_upgrade_level, p0.tire_upgrade_level, p0.armor_upgrade_level};
    if (const char* text = std::getenv("FUN_PAIR_LEVELS")) {
        if (std::sscanf(text, "%d,%d,%d", &levels[0], &levels[1], &levels[2]) != 3) {
            std::cerr << "FAIL: FUN_PAIR_LEVELS needs engine,tire,armor\n";
            return 1;
        }
    }
    p0.front_weapon_ids = {weapon, -1, -1};
    p0.muzzle_half_extent = half_extent;
    if (weapon >= 0) p0.equipment.front[0] = {1U, rounds, rounds};
    p0.script.assign(end_tick + 1U, CombatScriptInput{});
    // Probe-only FUN_PAIR_FIRE_SPANS=a:b[,a:b...]: several front-hold windows (the second
    // round of a two-press pilot). Absent, the single argv window applies as before.
    if (const char* text = std::getenv("FUN_PAIR_FIRE_SPANS")) {
        unsigned long long a = 0, b = 0;
        const char* cursor = text;
        while (std::sscanf(cursor, "%llu:%llu", &a, &b) == 2) {
            for (std::uint64_t t = a; t < b && t <= end_tick; ++t) p0.script[t].fire_held[0] = true;
            const char* comma = std::strchr(cursor, ',');
            if (!comma) break;
            cursor = comma + 1;
        }
    } else {
        for (std::uint64_t t = fire_tick; t <= hold_until && t <= end_tick; ++t)
            p0.script[t].fire_held[0] = true;
    }
    auto p1 = make_participant(1, model1, *view1, pose1);
    p1.script.assign(end_tick + 1U, CombatScriptInput{});
    // FUN_PAIR_P1_KEYS=START:END:MASK[,...] scripts participant 1 with the shim's QA key
    // masks (0x01 up, 0x02 down, 0x04 left, 0x08 right; the P1KEY channel). Half-open
    // tick spans, as the shim reads them; an absent variable keeps P1 neutral (parked).
    if (const char* text = std::getenv("FUN_PAIR_P1_KEYS")) {
        if (!apply_key_spans(text, p1.script, end_tick)) return 2;
    }
    // FUN_PAIR_P1_WEAPON=ID:ROUNDS: P1 front slot 0 (see the header). Rounds are the garage
    // purchase's single round unless the caller says otherwise; the EMP case fires once.
    if (const char* text = std::getenv("FUN_PAIR_P1_WEAPON")) {
        if (!equip_front(p1, *view1, text)) {
            std::cerr << "FAIL: FUN_PAIR_P1_WEAPON needs ID:ROUNDS\n";
            return 1;
        }
    }
    // FUN_PAIR_P0_KEYS: the same grammar for participant 0 (throttle, steering, front 1 and
    // rear). FUN_PAIR_REAR_ID=<id> equips the rear item with FUN_PAIR_REAR_CHARGES (default 1).
    if (const char* text = std::getenv("FUN_PAIR_P0_KEYS")) {
        if (!apply_key_spans(text, p0.script, end_tick)) return 2;
    }
    // FUN_PAIR_EXTRA=ID:LEVEL equips participant 0 with the garage extra slot: ID 0 Jumpjets,
    // ID 1 Nitro, charges = LEVEL (no multiplier, fun_loadout.hpp). Driven by the 0x100 key bit.
    if (const char* text = std::getenv("FUN_PAIR_EXTRA")) {
        int extra_id = -1;
        int extra_level = 0;
        if (std::sscanf(text, "%d:%d", &extra_id, &extra_level) != 2 || (extra_id != 0 && extra_id != 1) ||
            extra_level < 1) {
            std::cerr << "FAIL: FUN_PAIR_EXTRA needs ID:LEVEL (0 Jumpjets, 1 Nitro; level >= 1)\n";
            return 1;
        }
        p0.extra_id = extra_id;
        p0.equipment.extra_capacity = static_cast<std::uint32_t>(extra_level);
        p0.equipment.extra_remaining = static_cast<std::uint32_t>(extra_level);
    }
    if (const char* text = std::getenv("FUN_PAIR_REAR_ID")) {
        p0.rear_weapon_id = static_cast<std::int32_t>(std::strtol(text, nullptr, 10));
        const char* charges = std::getenv("FUN_PAIR_REAR_CHARGES");
        p0.equipment.rear_remaining = charges ? static_cast<std::uint32_t>(std::strtoul(charges, nullptr, 10)) : 1U;
        p0.equipment.rear_factor = p0.equipment.rear_remaining;
        p0.equipment.rear_multiplier = 1U;
    }
    for (auto* spec : {&p0, &p1}) {
        spec->engine_upgrade_level = levels[0];
        spec->tire_upgrade_level = levels[1];
        spec->armor_upgrade_level = levels[2];
        // Health follows the armor level exactly as production_participant does.
        const auto params = OriginalVehicleParameters::from_model_index(
            spec->model_index, levels[0], levels[1], levels[2]);
        spec->initial.max_health = params.max_health;
        spec->initial.current_health = params.max_health;
    }
    // Probe-only overrides (unset means none): P1 start velocity "vx,vy" in units per
    // tick-state (the original planar velocity), grip state 0/1, and an EMP mask.
    if (const char* text = std::getenv("FUN_PAIR_P1_VEL")) {
        if (std::sscanf(text, "%lf,%lf", &p1.initial.vel_x, &p1.initial.vel_y) != 2) {
            std::cerr << "FAIL: FUN_PAIR_P1_VEL needs vx,vy\n";
            return 1;
        }
    }
    if (const char* text = std::getenv("FUN_PAIR_P1_GRIP")) p1.initial.grip_state = std::atoi(text) ? 1U : 0U;
    if (const char* text = std::getenv("FUN_PAIR_P1_EMP")) {
        p1.initial.emp.mask = static_cast<std::uint32_t>(std::strtoul(text, nullptr, 0));
        for (auto& counter : p1.initial.emp.remaining) counter = 360;
    }
    // Probe-only car-to-car step (CombatScenario::vehicle_collisions). FUN_PAIR_COLLISION_P0 and
    // FUN_PAIR_COLLISION_P1 take "ext0,ext1,ext2,ext3,mass[,ram]" (the box offsets +0x800..+0x80c,
    // the nominal speed +0xaa8 and the source flag +0xb08); FUN_PAIR_VEHICLE_COLLISIONS=1 enables
    // the step. The values are the original's pre-call bytes (fun_collision_calls.bin).
    auto parse_collision = [](const char* text, CombatParticipantSpec& spec) {
        float v[6] = {0, 0, 0, 0, 0, 0};
        const int n = std::sscanf(text, "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
        if (n < 5) return false;
        spec.collision_extents = {v[0], v[1], v[2], v[3]};
        spec.collision_mass = v[4];
        spec.ram_booster = n >= 6 && v[5] != 0.0F;
        return true;
    };
    if (const char* text = std::getenv("FUN_PAIR_COLLISION_P0")) {
        if (!parse_collision(text, p0)) { std::cerr << "FAIL: FUN_PAIR_COLLISION_P0\n"; return 1; }
    }
    if (const char* text = std::getenv("FUN_PAIR_COLLISION_P1")) {
        if (!parse_collision(text, p1)) { std::cerr << "FAIL: FUN_PAIR_COLLISION_P1\n"; return 1; }
    }
    config.vehicle_collisions = std::getenv("FUN_PAIR_VEHICLE_COLLISIONS") != nullptr;
    if (const char* text = std::getenv("FUN_PAIR_COLLISION_FIRST_TICK"))
        config.vehicle_collision_first_tick = std::strtoull(text, nullptr, 10);
    // Probe-only Active armor state (MCR-13 armor pilot): FUN_PAIR_P0_PROTECTION=1 and
    // FUN_PAIR_P1_PROTECTION=1 set the protection charge (equipment special_remaining,
    // original +0xb8c) before the first tick, as the shim's FUN_PREPARE_ACTIVE_ARMOR does.
    if (std::getenv("FUN_PAIR_P0_PROTECTION")) p0.equipment.special_remaining = 1U;
    if (std::getenv("FUN_PAIR_P1_PROTECTION")) p1.equipment.special_remaining = 1U;
    if (std::getenv("FUN_PAIR_P1_ARMOR_INSTALLED")) p1.equipment.special_capacity = 1U;
    // FUN_PAIR_EXTRA_CARS="model,x,y,z,yaw,fx,fy[;model,...]" adds parked participants 2, 3, ...
    // (MCR-13 three-car runs). Each is a neutral-script car at its traced prepared pose, with
    // P0's upgrade levels, no equipment and the pose words of the two-car form.
    std::deque<std::vector<std::byte>> extra_storage;
    std::vector<CombatParticipantSpec> extras;
    if (const char* text = std::getenv("FUN_PAIR_EXTRA_CARS")) {
        const std::string all(text);
        std::size_t begin = 0;
        std::uint8_t next_id = 2;
        while (begin < all.size()) {
            std::size_t stop = all.find(';', begin);
            if (stop == std::string::npos) stop = all.size();
            const std::string entry = all.substr(begin, stop - begin);
            begin = stop + 1;
            std::vector<std::string> fields;
            std::size_t cursor = 0;
            while (cursor <= entry.size()) {
                std::size_t comma = entry.find(',', cursor);
                if (comma == std::string::npos) comma = entry.size();
                fields.push_back(entry.substr(cursor, comma - cursor));
                cursor = comma + 1;
            }
            if (fields.size() != 7) {
                std::cerr << "FAIL: FUN_PAIR_EXTRA_CARS needs model,x,y,z,yaw,fx,fy per car\n";
                return 1;
            }
            const auto model = static_cast<std::size_t>(std::strtoul(fields[0].c_str(), nullptr, 10));
            const Pose pose{micro(fields[1].c_str()), micro(fields[2].c_str()), micro(fields[3].c_str()),
                            micro(fields[4].c_str()), micro(fields[5].c_str()), micro(fields[6].c_str())};
            extra_storage.emplace_back();
            const auto view = load_model(file, *index, model, extra_storage.back());
            if (!view) {
                std::cerr << "FAIL: extra car model " << model << '\n';
                return 1;
            }
            auto spec = make_participant(next_id, model, *view, pose);
            if (next_id == 2U) {
                if (const char* text = std::getenv("FUN_PAIR_P2_WEAPON")) {
                    if (!equip_front(spec, *view, text)) {
                        std::cerr << "FAIL: FUN_PAIR_P2_WEAPON needs ID:ROUNDS\n";
                        return 1;
                    }
                }
            }
            ++next_id;
            spec.engine_upgrade_level = levels[0];
            spec.tire_upgrade_level = levels[1];
            spec.armor_upgrade_level = levels[2];
            const auto params = OriginalVehicleParameters::from_model_index(
                spec.model_index, levels[0], levels[1], levels[2]);
            spec.initial.max_health = params.max_health;
            spec.initial.current_health = params.max_health;
            spec.script.assign(end_tick + 1U, CombatScriptInput{});
            extras.push_back(std::move(spec));
        }
    }
    // FUN_PAIR_EXTRA_KEYS=ID=spans[;ID=spans]: masks for extra participants (ID >= 2), applied
    // with the same half-open grammar and overlap rule as FUN_PAIR_P1_KEYS.
    if (const char* text = std::getenv("FUN_PAIR_EXTRA_KEYS")) {
        const std::string all(text);
        std::size_t begin = 0;
        while (begin < all.size()) {
            std::size_t stop = all.find(';', begin);
            if (stop == std::string::npos) stop = all.size();
            const std::string entry = all.substr(begin, stop - begin);
            begin = stop + 1;
            const std::size_t eq = entry.find('=');
            if (eq == std::string::npos) {
                std::cerr << "FAIL: FUN_PAIR_EXTRA_KEYS needs ID=START:END:MASK\n";
                return 1;
            }
            const auto id = static_cast<std::uint8_t>(std::strtoul(entry.substr(0, eq).c_str(), nullptr, 10));
            auto found = std::find_if(extras.begin(), extras.end(),
                                      [id](const CombatParticipantSpec& spec) { return spec.id == id; });
            if (found == extras.end()) {
                std::cerr << "FAIL: FUN_PAIR_EXTRA_KEYS names no extra participant " << int{id} << '\n';
                return 1;
            }
            if (!apply_key_spans(entry.substr(eq + 1).c_str(), found->script, end_tick)) return 2;
        }
    }
    config.participants = {p0, p1};
    for (auto& spec : extras) config.participants.push_back(std::move(spec));
    const auto participant_count = static_cast<std::uint8_t>(config.participants.size());

    // In the versioned protocol initial placement and replacement use
    // the production generator. The old CLI can still replay a lone pickup.
    FunGameplayRng gameplay;
    FunCosmeticRng cosmetic;
    int draw_tick = -2;
    CombatScenario scenario(world_course, config);
    if (const char* seed = std::getenv("FUN_PAIR_ORACLE_SEED")) {
        gameplay.seed_once(static_cast<std::uint32_t>(std::strtoul(seed, nullptr, 10)));
        const auto draw = [](void* context, PickupDraw kind, std::uint32_t before,
                             std::uint32_t result, std::uint32_t after) noexcept {
            std::fprintf(stderr, "PLACEMENT,%d,%d,%u,%u,%u\n", *static_cast<int*>(context),
                         static_cast<int>(kind), before, result, after);
        };
        scenario.initialize_objects(world_course, gameplay, cosmetic, {draw, &draw_tick});
    }
    const bool trace_terrain = std::getenv("FUN_PAIR_TERRAIN") != nullptr;
    scenario.record_projectile_motion(trace_terrain);
    CombatCueLog world_cues;
    if (std::getenv("FUN_PAIR_PRINT_WORLD_CUES")) scenario.set_cue_sink(&world_cues);
    std::optional<std::uint32_t> projectile_rng;
    CombatCueLog projectile_sounds;
    if (const char* seed = std::getenv("FUN_PAIR_PROJECTILE_RNG"))
        projectile_rng = static_cast<std::uint32_t>(std::strtoul(seed, nullptr, 0));
    if (projectile_rng) scenario.set_cosmetic_trace(&*projectile_rng, &projectile_sounds);
    // Probe-only second front round (FUN_PAIR_RELOAD=TICK:SLOT:REMAINING, P0 slot only): sets
    // the slot's remaining rounds before the update of TICK, as FUN_PREPARE_FRONT_TICK does.
    std::uint64_t reload_tick = ~0ULL;
    std::size_t reload_slot = 0;
    std::uint32_t reload_remaining = 0;
    if (const char* text = std::getenv("FUN_PAIR_RELOAD")) {
        unsigned long long t = 0;
        unsigned long slot = 0, remaining = 0;
        if (std::sscanf(text, "%llu:%lu:%lu", &t, &slot, &remaining) != 3) {
            std::cerr << "FAIL: FUN_PAIR_RELOAD needs TICK:SLOT:REMAINING\n";
            return 1;
        }
        reload_tick = t;
        reload_slot = slot;
        reload_remaining = static_cast<std::uint32_t>(remaining);
    }
    // Probe-only FUN_PAIR_POSE_AT=TICK:CAR:X,Y,Z,HEADING,VX,VY (see the header). The six values
    // use the pose-word grammar; HEADING is the yaw, so the forward vector is (cos, sin).
    std::uint64_t pose_tick = ~0ULL;
    std::uint8_t pose_car = 0;
    std::array<double, 6> pose_values{};
    if (const char* text = std::getenv("FUN_PAIR_POSE_AT")) {
        const std::string all(text);
        const auto first_colon = all.find(':');
        const auto second_colon = first_colon == std::string::npos ? std::string::npos
                                                                   : all.find(':', first_colon + 1);
        bool ok = second_colon != std::string::npos;
        if (ok) {
            pose_tick = std::strtoull(all.substr(0, first_colon).c_str(), nullptr, 10);
            pose_car = static_cast<std::uint8_t>(
                std::strtoul(all.substr(first_colon + 1, second_colon - first_colon - 1).c_str(), nullptr, 10));
            std::size_t cursor = second_colon + 1;
            for (std::size_t i = 0; ok && i < pose_values.size(); ++i) {
                const std::size_t comma = i + 1 < pose_values.size() ? all.find(',', cursor) : all.size();
                if (comma == std::string::npos || comma <= cursor) {
                    ok = false;
                    break;
                }
                pose_values[i] = micro(all.substr(cursor, comma - cursor).c_str());
                cursor = comma + 1;
            }
        }
        if (!ok) {
            std::cerr << "FAIL: FUN_PAIR_POSE_AT needs TICK:CAR:X,Y,Z,HEADING,VX,VY\n";
            return 1;
        }
    }
    if (pose_tick != ~0ULL && pose_car >= participant_count) {
        std::cerr << "FAIL: FUN_PAIR_POSE_AT names no participant " << int{pose_car} << '\n';
        return 1;
    }
    if (std::getenv("FUN_PAIR_PRINT_PARAMS")) {
        // Probe-only: the native P1 contact parameters and the start state.
        const auto& params = scenario.params(1U);
        const auto& car = scenario.car(1U);
        std::printf("params1 radius=%.17g aspect=%.17g wheel=%.17g roll=%.17g pitch=%.17g yaw=%.17g z=%.17g\n",
                    static_cast<double>(params.bounding_radius), static_cast<double>(params.aspect_scale),
                    static_cast<double>(params.wheel_radius), car.roll, car.pitch, car.yaw, car.pos_z);
        std::printf("muzzle1 bits=0x%08x\n", std::bit_cast<std::uint32_t>(p1.muzzle_half_extent));
    }
    const char* mixed_text = std::getenv("FUN_PAIR_MIXED_IMPACT_AT");
    const auto mixed_tick = mixed_text ? std::strtoull(mixed_text, nullptr, 10) : ~0ULL;
    const char* sweep_text = std::getenv("FUN_PAIR_EMP_SWEEP_AT");
    const auto sweep_tick = sweep_text ? std::strtoull(sweep_text, nullptr, 10) : ~0ULL;
    // Mirror the prepared inputs only. Collection is resolved by the shared
    // contact pass and destruction by the normal lifecycle and score path.
    const bool low_health = std::getenv("FUN_PAIR_LOW_HEALTH") != nullptr;
    const bool initial_point = std::getenv("FUN_PAIR_DEATHMATCH_POINT") != nullptr;
    const char* refill = std::getenv("FUN_PAIR_AMMO_CONTACT");
    unsigned pickup_car = 0;
    float x = 0, y = 0, z = 0;
    if (refill && (std::sscanf(refill, "%u:%f,%f,%f", &pickup_car, &x, &y, &z) != 4 ||
                   pickup_car >= participant_count)) {
        std::cerr << "FAIL: FUN_PAIR_AMMO_CONTACT needs CAR:X,Y,Z\n";
        return 1;
    }
    const bool rear_owner_return = std::getenv("FUN_PAIR_REAR_OWNER_RETURN") != nullptr;
    const bool rear_order_shift = std::getenv("FUN_PAIR_REAR_ORDER_SHIFT") != nullptr;
    std::printf("kind,tick,id,a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p\n");
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        if (t == 490U && low_health) scenario.probe_set_health(0U, 20);
        if (t == 490U && initial_point) scenario.probe_set_deathmatch_point(0U);
        if (t == 650U && refill) {
            if (!gameplay.seeded()) scenario.probe_set_pickups({FunInitialPickup{{{x, y, z - 0.01F}}, 10U}});
            scenario.probe_set_car_position(static_cast<std::uint8_t>(pickup_car), x, y, z);
        }
        if (t == reload_tick) scenario.probe_set_front_remaining(0U, reload_slot, reload_remaining);
        if (t == mixed_tick && !scenario.probe_prepare_mixed_impact(0U)) {
            std::cerr << "FAIL: FUN_PAIR_MIXED_IMPACT_AT requires one live EMP projectile\n";
            return 1;
        }
        if (t == sweep_tick && !scenario.probe_prepare_emp_sweep(0U)) {
            std::cerr << "FAIL: FUN_PAIR_EMP_SWEEP_AT requires one live EMP projectile\n";
            return 1;
        }
        if (t == pose_tick) {
            if (!scenario.car(pose_car).car_active) {
                std::cerr << "warning: FUN_PAIR_POSE_AT car " << int{pose_car}
                          << " is inactive (destroyed or respawning); the pose does not revive it\n";
            }
            scenario.probe_set_car_pose(pose_car, pose_values[0], pose_values[1], pose_values[2],
                                        pose_values[3], pose_values[4], pose_values[5]);
        }
        if (rear_order_shift && t == 511U) {
            const auto& car = scenario.car(0U);
            scenario.probe_set_car_position(0U, car.pos_x + 0.02, car.pos_y, car.pos_z);
        }
        if (rear_owner_return && (t == 525U || t == 540U)) {
            const auto& mines = scenario.all_rear_objects();
            const auto it = std::find_if(mines.begin(), mines.end(), [](const auto& mine) {
                return mine.definition == 0;
            });
            if (it == mines.end()) {
                std::cerr << "FAIL: FUN_PAIR_REAR_OWNER_RETURN requires a live standard mine\n";
                return 1;
            }
            scenario.probe_set_car_position(0U, static_cast<double>(it->x) + (t == 525U ? 0.2 : 0.0),
                                            static_cast<double>(it->y), static_cast<double>(it->z));
        }
        world_cues.clear();
        projectile_sounds.clear();
        const std::uint32_t cosmetic_before = projectile_rng ? *projectile_rng : 0U;
        draw_tick = static_cast<int>(t);
        const auto& record = scenario.step();
        if (gameplay.seeded()) {
            for (const auto& event : record.events) {
                if (event.kind == CombatEventKind::pickup)
                    std::cerr << "PICKUP," << t << ',' << +event.participant << ',' << event.count
                              << ',' << event.weapon_id << '\n';
            }
        }
        if (trace_terrain) {
            // A triangle is identified by its three ordered course vertex IDs.
            const auto triangle = [&](std::optional<std::uint32_t> face) {
                if (!face) {
                    std::cerr << ",-1,-1,-1";
                } else {
                    for (auto vertex : world_course.faces()[*face].vertices) std::cerr << ',' << vertex;
                }
            };
            std::size_t slot = 0;
            for (const auto& step : scenario.projectile_motion()) {
                std::cerr << "TERRAIN," << t << ',' << slot++ << ',' << step.edge;
                triangle(step.boundary_face);
                triangle(step.ground_face);
                std::cerr << '\n';
            }
        }
        if (projectile_rng && *projectile_rng != cosmetic_before && std::getenv("FUN_PAIR_PRINT_COSMETIC"))
            // COSMETIC,tick,state before,state after: the projectile cosmetic LCG draws of this tick
            // (cue rows and low-health draws), compared with fun_cosmetic_full_calls.bin.
            std::fprintf(stderr, "COSMETIC,%llu,%u,%u\n", static_cast<unsigned long long>(t),
                         cosmetic_before, *projectile_rng);
        if (std::getenv("FUN_PAIR_PRINT_IMPACTS")) {
            // IMPACT,tick,index,slot,frame,countdown,x,y,z,layer,victim,attached (stderr; see fun_proj_compare).
            std::size_t index = 0;
            for (const auto& effect : scenario.projectile_impact_effects()) {
                std::fprintf(stderr, "IMPACT,%llu,%zu,%u,%u,%d,%.9g,%.9g,%.9g,%d,%d,%d\n",
                             static_cast<unsigned long long>(record.tick), index++,
                             static_cast<unsigned>(effect.slot), static_cast<unsigned>(effect.frame),
                             static_cast<int>(effect.countdown),
                             static_cast<double>(effect.position.x), static_cast<double>(effect.position.y),
                             static_cast<double>(effect.position.z), static_cast<int>(static_cast<std::int8_t>(effect.layer)),
                             effect.victim == mcr::simulation::kWorldVictim ? -1 : static_cast<int>(effect.victim),
                             effect.attached ? 1 : 0);
            }
        }
        if (std::getenv("FUN_PAIR_PRINT_WORLD_CUES")) {
            for (const auto& cue : world_cues.events()) {
                const auto sound = sound_for_cue_event(cue);
                if (!sound) continue;
                std::printf("q,%llu,0,%u,%.9g,%.9g\n",
                            static_cast<unsigned long long>(record.tick),
                            static_cast<unsigned>(*sound), static_cast<double>(cue.position[0]),
                            static_cast<double>(cue.position[1]));
            }
        }
        if (std::getenv("FUN_PAIR_PRINT_CUES")) {
            if (projectile_rng) {
                for (const auto& cue : projectile_sounds.events()) {
                    const auto sound = sound_for_cue_event(cue);
                    if (!sound) continue;
                    std::printf("q,%llu,%u,%u,%.9g,%.9g\n",
                                static_cast<unsigned long long>(record.tick),
                                static_cast<unsigned>(cue.source_participant), static_cast<unsigned>(*sound),
                                static_cast<double>(cue.position[0]),
                                static_cast<double>(cue.position[1]));
                }
            } else {
            for (std::uint8_t id = 0; id < participant_count; ++id) {
                CombatCueLog cues;
                emit_ordered_projectile_cues(&cues, scenario.projectile_cue_requests(id), record.tick);
                for (const auto& cue : cues.events()) {
                    const auto sound = sound_for_cue_event(cue);
                    if (!sound) continue;
                    std::printf("q,%llu,%u,%u,%.9g,%.9g\n",
                                static_cast<unsigned long long>(record.tick), id,
                                static_cast<unsigned>(*sound), static_cast<double>(cue.position[0]),
                                static_cast<double>(cue.position[1]));
                }
            }
            }
        }
        // Live rear objects (the shared pool): slot, definition (0 mine, 1 oil, 2 glue,
        // 3 EMP mine, 4 cluster), deployer, position and lifetime after this tick.
        for (const auto& mine : scenario.all_rear_objects()) {
            std::printf("r,%llu,%zu,%d,%u,%.9g,%.9g,%.9g,%d\n",
                        static_cast<unsigned long long>(record.tick), mine.slot, mine.definition,
                        static_cast<unsigned>(mine.deployer), static_cast<double>(mine.x),
                        static_cast<double>(mine.y), static_cast<double>(mine.z), mine.lifetime);
            if (std::getenv("FUN_PAIR_PRINT_REAR_FRAMES"))
                std::printf("f,%llu,%zu,%d,%u\n",
                            static_cast<unsigned long long>(record.tick), mine.slot,
                            mine.definition, static_cast<unsigned>(mine.animation_frame));
        }
        for (const auto& sample : record.participants) {
            const auto& car = scenario.car(sample.id);
            const auto& remaining = car.emp.remaining;
            // Column 18: the glue flag (+0x7a6, car.glue_active), compared with the
            // original's fun_duel_emp.bin glue word.
            // Columns 19-20: the forward unit vector (+0x750/+0x758), for the heading rate.
            // Columns 21-24 (MCR-13 round 14): height and vertical speed (+0x708, +0x748), the
            // extra charge (remaining, garage level) and the Nitro boost timer (booster_timer).
            // Column 25: the post-update ground-contact byte (+0x7a5).
            // Columns 26-29: +0xa0c, signed +0xb0c, +0xaf4 and +0x9ec.
            std::printf("p,%llu,%u,%d,%d,%u,%u,%d,%d,%d,%d,%d,%d,%.17g,%.17g,%.17g,%.17g,%u,%d,%.17g,%.17g,%.17g,%.17g,%u,%d,%u,%d,%d,%d,%d\n",
                        static_cast<unsigned long long>(record.tick), sample.id,
                        sample.active ? 1 : 0, sample.health, sample.protection,
                        sample.emp_mask, remaining[0], remaining[1], remaining[2],
                        remaining[3], remaining[4], remaining[5],
                        sample.position[0], sample.position[1], sample.velocity[0],
                        sample.velocity[1], scenario.equipment(sample.id).front[0].remaining,
                        car.glue_active ? 1 : 0, car.forward_x, car.forward_y,
                        car.pos_z, car.vel_z, scenario.equipment(sample.id).extra_remaining,
                        car.booster_timer, static_cast<unsigned>(car.contact_state),
                        car.fun_last_damage_source, car.fun_recent_damage_ticks,
                        scenario.session().score(sample.id), car.fun_self_damage_penalty ? 1 : 0);
        }
        for (std::uint8_t id = 0; id < participant_count; ++id) {
            std::size_t slot = 0;
            for (const auto& shot : scenario.shots(id)) {
                if (slot >= 8U) break;
                std::printf("s,%llu,%u,%zu,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%d,%d,%d\n",
                            static_cast<unsigned long long>(record.tick), id, slot,
                            static_cast<double>(shot.motion.position.x),
                            static_cast<double>(shot.motion.position.y),
                            static_cast<double>(shot.motion.position.z),
                            static_cast<double>(shot.motion.direction.x),
                            static_cast<double>(shot.motion.direction.y),
                            static_cast<double>(shot.motion.direction.z),
                            static_cast<double>(shot.motion.speed),
                            static_cast<double>(shot.ground_height),
                            static_cast<int>(shot.weapon_id), static_cast<int>(shot.layer),
                            static_cast<int>(shot.lifetime), static_cast<int>(shot.hit_participant_mask));
                ++slot;
            }
        }
    }
    return 0;
}
