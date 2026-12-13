// MCR-13 front-shot expiry reasons (FunFrontProjectileWorld::expired), the terrain
// cue events they produce (simulation::emit_terrain_expiry_cues) and the muzzle
// orientation rule (the previous tick's pitch and roll; MCR-13-TERRAIN-COVERAGE.md
// section 4.4).
//
// The asset-free cases use synthetic geometry and run in every build. The asset
// part (argv[1] = canonical DAT, exit 77 when absent) replays four stored static-pose
// captures and compares the ground and edge reasons with the original's routine calls
// (FUN_00412190 at 0x412410 and FUN_00412ad0 at 0x412e35, from qa-io/fun_proj_ground_calls.bin
// and fun_proj_edge_calls.bin; summarised as expiry_by_routine in compare_summary.json).
// The fixture car words are the float64 values of fun_proj_state.bin at tick 503.
#include "mcr/audio/combat_cues.hpp"
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace audio = mcr::audio;
using namespace mcr::simulation;

namespace {

constexpr float muzzle_extent = 0.08921387046575546F;  // model 0 half extent (fun_launch_car.bin)
constexpr std::uint32_t dat_size = 475009693U;

struct Expiry {
    std::uint64_t tick{};
    std::uint32_t slot{};
    std::int32_t weapon_id{};
    FunProjectileExpiry reason{};
};

OriginalVehicleState car_at(double x, double y, double z, double yaw, double fx, double fy,
                            double ground) {
    OriginalVehicleState car{};
    car.car_active = true;
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = z;
    car.yaw = yaw;
    car.forward_x = fx;
    car.forward_y = fy;
    car.ground_z = ground;
    return car;
}

// One update per tick from tick 0 to end_tick. The trigger is pressed on press_tick and
// held through hold_until, as the replay tool and the comparator do.
std::vector<Expiry> run_shots(FunFrontProjectileWorld& world, OriginalVehicleState& car,
                              const OriginalVehicleParameters& params, FunRefillState& ammo,
                              std::uint64_t press_tick, std::uint64_t hold_until,
                              std::uint64_t end_tick,
                              std::span<const FunFrontProjectileWorld::Target> targets = {}) {
    std::vector<Expiry> out;
    for (std::uint64_t t = 0; t <= end_tick; ++t) {
        const bool held = t >= press_tick && t <= hold_until;
        world.update(car, params, muzzle_extent, ammo, {held, false, false},
                     {t == press_tick, false, false}, targets);
        for (const auto& event : world.expired())
            out.push_back({t, event.slot, event.weapon_id, event.reason});
    }
    return out;
}

FunRefillState one_round() {
    FunRefillState ammo{};
    ammo.front[0] = {1U, 1U, 1U};
    return ammo;
}

OriginalVehicleParameters radius_params(float radius) {
    OriginalVehicleParameters params{};
    params.bounding_radius = radius;
    params.aspect_scale = 1.0F;
    return params;
}

const char* reason_name(FunProjectileExpiry reason) {
    switch (reason) {
        case FunProjectileExpiry::ground: return "ground";
        case FunProjectileExpiry::edge: return "edge";
        case FunProjectileExpiry::lifetime: return "lifetime";
        case FunProjectileExpiry::other: return "other";
    }
    return "?";
}

// Missile geometry: the triangle is the boundary of the course; no vehicle is involved.
CourseCollisionWorld triangle_course() {
    return CourseCollisionWorld::from_triangles(
        {{-10, -10, 0}, {10, -10, 0}, {0, 10, 0}},
        {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 0, 0, 0}});
}

// A plane z = 0.5 x bounded by three edges. The apex is off the scanline y = 0 so the
// height evaluation (FUN_00409ee0) sees two edge crossings, not a vertex.
CourseCollisionWorld ramp_course() {
    return CourseCollisionWorld::from_triangles(
        {{0, -10, 0}, {0, 10, 0}, {10, -2, 5}},
        {{{0, 1, 2}, {-1, -1, -1}, 0, 0, 0, 0, 0}});
}

std::optional<mcr::formats::AsphaltDuellCoursePayloadView> decode_course(
    const std::string& dat_path, std::size_t resource, std::vector<std::byte>& storage) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size)
        return std::nullopt;
    storage.assign(extent->length, std::byte{});
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(storage.data()), storage.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(storage);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) return std::nullopt;
    return *course;
}

std::optional<OriginalVehicleParameters> load_model_params(const std::string& dat_path,
                                                           std::size_t model) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(model, 8);
    if (!resource) return std::nullopt;
    const auto extent = index->entry(*resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size)
        return std::nullopt;
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(bytes);
    const auto* payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded);
    if (!payload) return std::nullopt;
    auto params = OriginalVehicleParameters::from_model_index(model);
    if (!apply_original_model_collision_ellipse(params, *payload)) return std::nullopt;
    return params;
}

struct Fixture {
    const char* run;
    std::size_t world;
    std::int32_t weapon_id;
    OriginalVehicleState car;
    std::vector<Expiry> original;  // ground and edge reasons of the original's routine calls
};

std::vector<Fixture> fixtures() {
    // Pose words: fun_proj_state.bin at tick 503 (static: the captures' planar velocity is 0).
    const auto w42_car = car_at(4.2, 3.0, 0.0, 0.3999854904934082, 0.92106664417393602,
                                0.38940497812709574, 0.0);
    return {
        {"mcr13-t-w43-missile-bound", 43, 3,
         car_at(0.0, -9.1999999999999993, -0.25, 4.7124848547992553, 9.5874414418538112e-05,
                -0.99999999540404827, -0.25),
         {{543, 0, 3, FunProjectileExpiry::edge}}},
        {"mcr13-w42-plasma", 42, 2, w42_car, {{525, 0, 2, FunProjectileExpiry::ground}}},
        {"mcr13-w43-plasma", 43, 2,
         car_at(-3.3700000000000001, 3.2000000000000002, 0.0, 1.1999564714802247,
                0.36239832441516023, 0.93202331218756773, 0.0),
         {{537, 0, 2, FunProjectileExpiry::ground}}},
        {"mcr13-w42-emp", 42, 6, w42_car, {{546, 0, 6, FunProjectileExpiry::edge}}},
        {"mcr13-w42-disruptor", 42, 8, w42_car,
         {{540, 1, 8, FunProjectileExpiry::ground}, {541, 0, 8, FunProjectileExpiry::ground}}},
    };
}

} // namespace

int main(int argc, char** argv) {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << '\n';
            ++failures;
        }
    };
    const auto params = radius_params(0.005F);

    // Edge: a Missile (no reflection) travelling +x from (0, -5) meets the right side
    // of the triangle at x = 7.5. The reason is edge, and the shot leaves the pool.
    {
        auto course = triangle_course();
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1});
        auto car = car_at(0.0, -5.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto ammo = one_round();
        const auto events = run_shots(world, car, params, ammo, 0, 0, 200);
        check(events.size() == 1U, "edge: one expiry for one Missile");
        if (events.size() == 1U) {
            check(events[0].reason == FunProjectileExpiry::edge, "edge: reason is edge");
            check(events[0].weapon_id == 3, "edge: weapon id reported");
            check(events[0].slot == 0U, "edge: pool slot 0");
        }
        check(world.shots().empty(), "edge: the shot is removed");
    }

    // Ground: a Plasma leaves a ramp z = 0.5 x while the shot is at z = 0.64. The ground rises
    // past the shot after about five ticks; the reason is ground.
    {
        auto course = ramp_course();
        FunFrontProjectileWorld world(course);
        world.reset({2, -1, -1});
        auto car = car_at(1.0, 0.0, 0.6, 0.0, 1.0, 0.0, 0.5);
        auto ammo = one_round();
        const auto events = run_shots(world, car, params, ammo, 0, 0, 60);
        check(events.size() == 1U, "ground: one expiry for one Plasma");
        if (events.size() == 1U) {
            check(events[0].reason == FunProjectileExpiry::ground, "ground: reason is ground");
            check(events[0].tick >= 1U && events[0].tick <= 10U, "ground: expiry within a few ticks");
            check(events[0].weapon_id == 2, "ground: weapon id reported");
        }
    }

    // Lifetime: a Plasma (countdown 480) in an edgeless plane expires on the 481st update
    // counted from its spawn tick, that is at tick press + 480.
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({2, -1, -1});
        auto car = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto ammo = one_round();
        const auto events = run_shots(world, car, params, ammo, 0, 0, 600);
        check(events.size() == 1U, "lifetime: one countdown expiry");
        if (events.size() == 1U) {
            check(events[0].reason == FunProjectileExpiry::lifetime, "lifetime: reason is lifetime");
            check(events[0].tick == 480U, "lifetime: expiry at press + 480");
        }
    }

    // Other (bounds): the Missile leaves a 2 m plane before it meets any edge.
    {
        auto course = CourseCollisionWorld::flat_plane(2.0F);
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1});
        auto car = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto ammo = one_round();
        const auto events = run_shots(world, car, params, ammo, 0, 0, 200);
        check(events.size() == 1U && events[0].reason == FunProjectileExpiry::other,
              "bounds: leaving the course is reason other");
    }

    // Other (vehicle hit): a target of radius 1 at (3, 0) takes the Missile; the removal
    // rule of ID 3 expires the shot at the hit, and the event matches the hit position.
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1});
        auto owner = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto target = car_at(3.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        target.car_active = true;
        const auto target_params = radius_params(1.0F);
        auto target_equipment = one_round();
        const std::array<FunFrontProjectileWorld::Target, 1> targets{
            {{&target, &target_params, &target_equipment, 1U}}};
        auto ammo = one_round();
        std::size_t hit_count = 0U;
        std::uint8_t victim = 0xFFU;
        std::vector<Expiry> events;
        for (std::uint64_t t = 0; t <= 200U; ++t) {
            world.update(owner, params, muzzle_extent, ammo, {t == 0U, false, false},
                         {t == 0U, false, false}, targets);
            hit_count += world.hits().size();
            if (!world.hits().empty()) victim = world.hits()[0].victim;
            for (const auto& event : world.expired())
                events.push_back({t, event.slot, event.weapon_id, event.reason});
        }
        check(events.size() == 1U && events[0].reason == FunProjectileExpiry::other,
              "vehicle hit: removal is reason other");
        check(hit_count == 1U && victim == 1U, "vehicle hit: one hit on participant 1");
    }

    // Protected projectile contacts publish a single positioned cue through
    // the manager regardless of whether the victim is participant 0 or 1.
    for (std::uint8_t owner_id : {std::uint8_t{0U}, std::uint8_t{1U}}) {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1}, owner_id);
        auto owner = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto target = car_at(3.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        target.current_health = 80;
        const auto target_params = radius_params(1.0F);
        FunRefillState target_equipment{};
        target_equipment.special_remaining = 1U;
        const std::array<FunFrontProjectileWorld::Target, 1> targets{{
            {&target, &target_params, &target_equipment, static_cast<std::uint8_t>(1U - owner_id)}}};
        auto ammo = one_round();
        bool saw_block = false;
        for (unsigned t = 0; t <= 200U; ++t) {
            world.update(owner, params, muzzle_extent, ammo, {t == 0U, false, false},
                         {t == 0U, false, false}, targets);
            if (world.hits().empty()) continue;
            saw_block = true;
            const auto requests = world.cue_requests();
            check(world.hits()[0].blocked && target.current_health == 80 &&
                      target_equipment.special_remaining == 0U,
                  "protected missile consumes shield without health loss");
            check(requests.size() == 2U && requests[0].kind == FunProjectileCueKind::vehicle &&
                      requests[0].blocked && requests[1].kind == FunProjectileCueKind::shield &&
                      requests[1].position[0] == 3.0F && requests[1].position[1] == 0.0F,
                  "protected missile emits ordered victim-position shield request");
            check(!target.fun_shield_block_position,
                  "projectile shield request is not duplicated in local victim state");
        }
        check(saw_block, "protected missile reaches target");
    }

    // QA mixed-impact preparation: one original-constructed EMP record becomes
    // a ground-bound Plasma and a second EMP reaches the target on the same update.
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({6, -1, -1});
        auto owner = car_at(5.482646, 0.0, 0.0, 3.141593, -1.0, 0.0, 0.0);
        auto target = car_at(4.852646, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        target.current_health = 60;
        const auto target_params = radius_params(0.05F);
        FunRefillState target_equipment{};
        const std::array<FunFrontProjectileWorld::Target, 1> targets{
            {{&target, &target_params, &target_equipment, 1U}}};
        auto ammo = one_round();
        check(!world.probe_prepare_mixed_impact(), "mixed probe refuses an empty pool");
        for (unsigned t = 0; t < 6U; ++t)
            world.update(owner, params, muzzle_extent, ammo, {t == 0U, false, false},
                         {t == 0U, false, false}, targets);
        check(world.probe_prepare_mixed_impact(), "mixed probe prepares one live EMP");
        check(!world.probe_prepare_mixed_impact(), "mixed probe refuses a non-single pool");
        world.update(owner, params, muzzle_extent, ammo, {}, {}, targets);
        const auto requests = world.cue_requests();
        check(requests.size() == 3U, "mixed probe produces three ordered requests");
        if (requests.size() == 3U) {
            check(requests[0].kind == FunProjectileCueKind::ground && requests[0].weapon_id == 2 &&
                      requests[1].kind == FunProjectileCueKind::vehicle && requests[1].weapon_id == 6 &&
                      requests[2].kind == FunProjectileCueKind::sweep && requests[2].weapon_id == 6,
                  "mixed probe orders ground, vehicle, then sweep");
        }
    }

    // QA preparation for the Original simultaneous-sweep experiment: reject an
    // empty pool, clone one constructed EMP, then observe the real compaction pass.
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({6, -1, -1});
        auto owner = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto ammo = one_round();
        check(!world.probe_prepare_emp_sweep(), "EMP sweep probe refuses an empty pool");
        world.update(owner, params, muzzle_extent, ammo, {true, false, false}, {true, false, false});
        check(world.probe_prepare_emp_sweep(), "EMP sweep probe clones a live EMP");
        check(!world.probe_prepare_emp_sweep(), "EMP sweep probe refuses a non-single pool");
        world.update(owner, params, muzzle_extent, ammo, {}, {});
        const auto requests = world.cue_requests();
        check(requests.size() == 3U && world.shots().empty(), "EMP sweep probe expires all three");
        if (requests.size() == 3U) {
            const std::array<float, 3U> expected{0.0F, -0.2F, 0.2F};
            for (std::size_t i = 0; i < 3U; ++i)
                check(requests[i].kind == FunProjectileCueKind::sweep &&
                          std::fabs(requests[i].position[1] - expected[i]) < 1e-5F,
                      "EMP sweep probe preserves original swap-and-recheck order");
        }
    }

    // Three independently placed shots cross the bound on tick 4. The original
    // swap-and-recheck sweep removes slots 0, 2, 1, distinguishable by their Y.
    {
        auto course = CourseCollisionWorld::flat_plane(2.0F);
        FunFrontProjectileWorld world(course);
        world.reset({6, 6, 6});
        auto owner = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto ammo = one_round();
        ammo.front[1] = {1U, 1U, 1U};
        ammo.front[2] = {1U, 1U, 1U};
        for (std::uint64_t t = 0; t <= 4U; ++t) {
            std::array<bool, 3U> fire{};
            if (t < 3U) {
                const double age = static_cast<double>(5U - t);
                const double displacement = age / 120.0 + (10.0 / 14400.0) * age * (age + 1.0) / 2.0;
                owner.pos_x = 2.002 - displacement - muzzle_extent;
                owner.pos_y = 0.2 * static_cast<double>(t);
                fire[t] = true;
            }
            world.update(owner, params, muzzle_extent, ammo, fire, fire);
            if (t < 4U) check(world.expired().empty(), "EMP bound setup: no early expiry");
            if (t == 4U) {
                const auto requests = world.cue_requests();
                check(requests.size() == 3U, "EMP bound sweep: three requests");
                if (requests.size() == 3U) {
                    const std::array<float, 3U> expected{0.0F, 0.4F, 0.2F};
                    for (std::size_t i = 0; i < 3U; ++i) {
                        check(requests[i].kind == FunProjectileCueKind::sweep &&
                                  std::fabs(requests[i].position[1] - expected[i]) < 1e-5F,
                              "EMP bound sweep: swap-and-recheck order 0, 2, 1");
                    }
                }
            }
        }
    }

    // Three simultaneous EMP impacts: all vehicle requests precede the removal
    // sweep, even though each shot leaves the pool on that same update.
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({6, 6, 6});
        auto owner = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto target = car_at(3.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        target.current_health = 500;
        const auto target_params = radius_params(1.0F);
        FunRefillState target_equipment{};
        const std::array<FunFrontProjectileWorld::Target, 1> targets{
            {{&target, &target_params, &target_equipment, 1U}}};
        auto ammo = one_round();
        ammo.front[1] = {1U, 1U, 1U};
        ammo.front[2] = {1U, 1U, 1U};
        bool saw_volley = false;
        for (std::uint64_t t = 0; t <= 200U; ++t) {
            const std::array<bool, 3U> fire{t == 0U, t == 0U, t == 0U};
            world.update(owner, params, muzzle_extent, ammo, fire, fire, targets);
            if (world.hits().empty()) continue;
            const auto requests = world.cue_requests();
            saw_volley = true;
            check(requests.size() == 6U, "EMP volley: three impacts and three sweep requests");
            if (requests.size() == 6U) {
                for (std::size_t i = 0; i < 3U; ++i) {
                    check(requests[i].kind == FunProjectileCueKind::vehicle,
                          "EMP volley: all vehicle impacts precede sweep");
                    check(requests[i + 3U].kind == FunProjectileCueKind::sweep,
                          "EMP volley: sweep requests follow impacts");
                }
            }
        }
        check(saw_volley, "EMP volley: synthetic target was hit");
    }

    // Terrain cue events: ground and edge in slot order, then one lifetime event for each
    // removed weapon-6 shot, whatever removed it. Silent rows stay silent in the sound lookup.
    {
        const std::array<FunProjectileExpiryEvent, 4> expired{{
            {0U, 0, {1.0F, 2.0F, 0.0F}, FunProjectileExpiry::ground},
            {1U, 6, {3.0F, 4.0F, 0.0F}, FunProjectileExpiry::other},
            {2U, 2, {5.0F, 6.0F, 0.0F}, FunProjectileExpiry::edge},
            {3U, 3, {7.0F, 8.0F, 0.0F}, FunProjectileExpiry::lifetime},
        }};
        CombatCueLog log;
        emit_terrain_expiry_cues(&log, expired, 42U);
        const auto events = log.events();
        check(events.size() == 3U, "cues: ground, edge and one weapon-6 lifetime event");
        if (events.size() == 3U) {
            check(events[0].cue == audio::CombatCue::terrain_impact &&
                      events[0].terrain_reason == audio::TerrainExpiry::ground &&
                      events[0].weapon_id == 0 && events[0].tick == 42U,
                  "cues: ground event first");
            check(events[1].terrain_reason == audio::TerrainExpiry::edge && events[1].weapon_id == 2,
                  "cues: edge event second");
            check(events[2].terrain_reason == audio::TerrainExpiry::lifetime &&
                      events[2].weapon_id == 6 && events[2].position[0] == 3.0F,
                  "cues: lifetime event for the removed weapon-6 shot");
        }
        const auto sound_edge_2 = audio::terrain_impact_sound_for_expiry(audio::TerrainExpiry::edge, 2);
        const auto sound_life_6 = audio::terrain_impact_sound_for_expiry(audio::TerrainExpiry::lifetime, 6);
        const auto sound_life_3 = audio::terrain_impact_sound_for_expiry(audio::TerrainExpiry::lifetime, 3);
        const auto sound_ground_0 = audio::terrain_impact_sound_for_expiry(audio::TerrainExpiry::ground, 0);
        check(sound_edge_2 && static_cast<std::uint16_t>(*sound_edge_2) == 397U,
              "cues: edge of Plasma plays key 397");
        check(sound_life_6 && static_cast<std::uint16_t>(*sound_life_6) == 397U,
              "cues: lifetime of EMP missile plays key 397");
        check(!sound_life_3 && !sound_ground_0, "cues: lifetime of ID 3 and ground of ID 0 are silent");
        CombatCueLog none;
        emit_terrain_expiry_cues(nullptr, expired, 0U);
        check(none.events().empty(), "cues: a null log records nothing");
    }

    // Muzzle orientation: the trigger spawns from the orientation of the previous update,
    // so a pitch set between two updates reaches the muzzle one tick later. Missile, flat
    // plane, car at the origin with pitch 0 then 0.1 (the trigger is on the second update).
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1});
        auto car = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        auto ammo = one_round();
        world.update(car, params, muzzle_extent, ammo, {false, false, false}, {false, false, false});
        car.pitch = 0.1;
        car.roll = 0.0;
        world.update(car, params, muzzle_extent, ammo, {true, false, false}, {true, false, false});
        const auto previous = fun_weapon_muzzle(car, muzzle_extent, FunMuzzleOrientation{0.0, 0.0, 0.0});
        const auto current = fun_weapon_muzzle(car, muzzle_extent);
        const float speed = 1.0F + 10.0F / fun_projectile_manager_rate;
        const double step = static_cast<double>(speed) / static_cast<double>(fun_projectile_manager_rate);
        const auto& shot = world.shots()[0].motion.position;
        const float expected_z = static_cast<float>(step * previous.direction.z + previous.origin.z);
        const float expected_y = static_cast<float>(step * previous.direction.y + previous.origin.y);
        check(std::fabs(shot.z - expected_z) < 1.0e-6F && std::fabs(shot.y - expected_y) < 1.0e-6F,
              "muzzle: the trigger uses the previous update's pitch");
        check(std::fabs(shot.z - current.origin.z) > 1.0e-3F,
              "muzzle: the current pitch alone would move the origin by more than 1 mm");
    }
    {
        // After reset() there is no earlier orientation and the current one is used.
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1});
        auto car = car_at(0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0);
        car.pitch = 0.1;
        auto ammo = one_round();
        world.update(car, params, muzzle_extent, ammo, {true, false, false}, {true, false, false});
        const auto current = fun_weapon_muzzle(car, muzzle_extent);
        const float speed = 1.0F + 10.0F / fun_projectile_manager_rate;
        const double step = static_cast<double>(speed) / static_cast<double>(fun_projectile_manager_rate);
        const float expected_z = static_cast<float>(step * current.direction.z + current.origin.z);
        check(std::fabs(world.shots()[0].motion.position.z - expected_z) < 1.0e-6F,
              "muzzle: the first update after reset uses the car's current pitch");
    }

    // Hard Versus seed 25743, tick 3084. Contact (5,3) changes both
    // position and yaw after movement publishes the rotation matrix.
    {
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({2, -1, -1}, 5);
        auto car = car_at(-0.09785398082749452, -1.9134591695477354, 0.,
                          1.4269535306033485, 0.14334727321693977, 0.9896724504912057, 0.);
        car.movement_rotation = original_vehicle_rotation_matrix(car);
        car.pos_x = -0.09843667047971394;
        car.pos_y = -1.912529380395739;
        car.yaw = 1.4262218857618165;
        auto ammo = one_round();
        world.update(car, params, muzzle_extent, ammo, {true, false, false}, {true, false, false});
        check(world.shots().size() == 1 &&
              world.shots()[0].motion.direction.x == 0.14334724843502045F &&
              world.shots()[0].motion.direction.y == 0.9896724820137024F &&
              world.shots()[0].motion.position.x == -0.08027258515357971F &&
              world.shots()[0].motion.position.y == -1.7871241569519043F,
              "launch uses the movement basis and the corrected position");
    }

    // Medium Versus, 1776. Rounding the products before fsqrt moves
    // both components by one ULP and changes the impulse at tick 1808.
    {
        const mcr::formats::AsphaltDuellCoursePoint forward{-0.9988764524459839F, -0.04738978296518326F, 0};
        const auto shots = spawn_fun_straight_projectiles({}, {}, forward, 0, 1, 1);
        check(shots.size() == 1 && shots[0].direction.x == forward.x && shots[0].direction.y == forward.y,
              "unit vector uses the stored norm after the full dot product");
    }

    // Pitched muzzle direction (FUN_0040aef0 0x40b0b9..0x40b0cb and FUN_00408590
    // 0x409404..0x40948c). The origin uses the car matrix at car+0x56c, and the
    // direction is its first column. That matrix is built as R_yaw R_pitch(-pitch)
    // R_roll (roll applied first, all rows zero in the translation column), so the
    // direction is (cos p cos y, cos p sin y, sin p) for stored pitch p and does not
    // depend on roll. dz is nonzero for a pitched car: observed in
    // mcr13-t-w47-ramp-fire-a (pitch 0.1655 rad at the fire tick, z trace matched).
    {
        const double pitch = 0.17, roll = 0.31, yaw = 0.4;
        const auto muzzle = fun_weapon_muzzle(car_at(0.0, 0.0, 0.0, yaw, std::cos(yaw), std::sin(yaw), 0.0),
                                              muzzle_extent,
                                              FunMuzzleOrientation{yaw, pitch, roll});
        const double length = std::sqrt(static_cast<double>(muzzle.direction.x) * muzzle.direction.x +
                                        static_cast<double>(muzzle.direction.y) * muzzle.direction.y +
                                        static_cast<double>(muzzle.direction.z) * muzzle.direction.z);
        check(std::fabs(length - 1.0) < 1.0e-6, "muzzle: direction is a unit vector when pitched");
        check(std::fabs(muzzle.direction.x - std::cos(pitch) * std::cos(yaw)) < 1.0e-6 &&
                  std::fabs(muzzle.direction.y - std::cos(pitch) * std::sin(yaw)) < 1.0e-6 &&
                  std::fabs(muzzle.direction.z - std::sin(pitch)) < 1.0e-6,
              "muzzle: pitched direction is (cos p cos y, cos p sin y, sin p)");
        const auto rolled = fun_weapon_muzzle(car_at(0.0, 0.0, 0.0, yaw, std::cos(yaw), std::sin(yaw), 0.0),
                                              muzzle_extent,
                                              FunMuzzleOrientation{yaw, pitch, 0.0});
        check(std::fabs(rolled.direction.z - muzzle.direction.z) < 1.0e-6F &&
                  std::fabs(rolled.direction.x - muzzle.direction.x) < 1.0e-6F,
              "muzzle: roll does not change the direction");
        // A straight Missile shot leaves the muzzle along that direction: its z advances by
        // step * dz per tick (the first advance after the trigger tick).
        auto course = CourseCollisionWorld::flat_plane(40.0F);
        FunFrontProjectileWorld world(course);
        world.reset({3, -1, -1});
        auto car = car_at(0.0, 0.0, 0.0, yaw, std::cos(yaw), std::sin(yaw), 0.0);
        car.pitch = pitch;
        car.roll = roll;
        auto ammo = one_round();
        world.update(car, params, muzzle_extent, ammo, {true, false, false}, {true, false, false});
        check(world.shots().size() == 1U, "muzzle: pitched trigger spawns one missile");
        if (world.shots().size() == 1U) {
            const float speed = 1.0F + 10.0F / fun_projectile_manager_rate;
            const double step = static_cast<double>(speed) / static_cast<double>(fun_projectile_manager_rate);
            const auto& shot = world.shots()[0];
            const float expected_z = static_cast<float>(step * shot.motion.direction.z + muzzle.origin.z);
            check(std::fabs(shot.motion.position.z - expected_z) < 1.0e-6F,
                  "muzzle: a pitched shot moves in z by step * dz");
            check(std::fabs(shot.motion.direction.z) > 0.1F,
                  "muzzle: the pitched missile keeps a nonzero dz");
        }
    }

    // Asset part: the four static-pose captures (World, weapon, car words at tick 503).
    const std::filesystem::path dat_path = argc >= 2 ? std::filesystem::path(argv[1])
                                                    : std::filesystem::path{};
    std::error_code error;
    if (failures != 0) return 1;
    if (dat_path.empty()) {
        std::cout << "asset part not requested (pass the DAT path to run it)\n";
        return 0;
    }
    if (!std::filesystem::exists(dat_path, error)) {
        std::cout << "SKIP: canonical DAT is absent (asset-free expiry checks passed)\n";
        return 77;
    }
    const auto model0 = load_model_params(dat_path.string(), 0U);
    if (!model0) {
        std::cerr << "FAIL: model 0 collision ellipse\n";
        return 1;
    }
    for (const auto& fixture : fixtures()) {
        std::vector<std::byte> storage;
        const auto course = decode_course(dat_path.string(), fixture.world, storage);
        if (!course) {
            std::cerr << "FAIL: course " << fixture.world << " for " << fixture.run << '\n';
            return 1;
        }
        const auto world_course = CourseCollisionWorld::from_course_payload(*course);
        FunFrontProjectileWorld world(world_course);
        world.reset({fixture.weapon_id, -1, -1});
        auto car = fixture.car;
        auto ammo = one_round();
        // The replay presses on tick 504 (fire tick 500 rounded up to the 6-tick poll) and
        // holds to 620; the comparison runs to tick 620. Terrain cues are taken per tick.
        std::vector<Expiry> events;
        CombatCueLog cues;
        for (std::uint64_t t = 0; t <= 620U; ++t) {
            const bool held = t >= 504U && t <= 620U;
            world.update(car, *model0, muzzle_extent, ammo, {held, false, false},
                         {t == 504U, false, false});
            for (const auto& event : world.expired())
                events.push_back({t, event.slot, event.weapon_id, event.reason});
            emit_terrain_expiry_cues(&cues, world.expired(), t);
        }
        std::vector<Expiry> ground_edge;
        for (const auto& event : events)
            if (event.reason == FunProjectileExpiry::ground || event.reason == FunProjectileExpiry::edge)
                ground_edge.push_back(event);
        bool same = ground_edge.size() == fixture.original.size();
        for (std::size_t i = 0; same && i < ground_edge.size(); ++i) {
            same = ground_edge[i].tick == fixture.original[i].tick &&
                   ground_edge[i].slot == fixture.original[i].slot &&
                   ground_edge[i].reason == fixture.original[i].reason;
        }
        const bool no_other = events.size() == ground_edge.size();
        if (!same || !no_other) {
            std::cerr << "FAIL: " << fixture.run << ": native expiries";
            for (const auto& event : events)
                std::cerr << " (" << event.tick << ", " << event.slot << ", " << reason_name(event.reason) << ')';
            std::cerr << '\n';
            ++failures;
        } else {
            std::cout << "ok: " << fixture.run << " matches " << fixture.original.size()
                      << " original expiries\n";
        }
        if (std::string(fixture.run) == "mcr13-w42-emp") {
            // The EMP missile's edge expiry is followed by the sweep's lifetime terrain event
            // on the same tick (FUN_004125c0 calls FUN_004128f0 for weapon 6).
            std::size_t terrain = 0U;
            bool sweep_same_tick = false;
            for (const auto& event : cues.events()) {
                if (event.cue != audio::CombatCue::terrain_impact) continue;
                ++terrain;
                if (event.terrain_reason == audio::TerrainExpiry::lifetime && event.tick == 546U)
                    sweep_same_tick = true;
            }
            check(terrain == 2U && sweep_same_tick,
                  "emp: edge terrain event and the weapon-6 sweep event on tick 546");
        }
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "fun-projectile-expiry: all checks passed\n";
    return 0;
}
