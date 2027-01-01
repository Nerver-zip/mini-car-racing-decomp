#pragma once

#include "mcr/simulation/binding.hpp"
#include "mcr/simulation/deterministic_math.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_damage.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/fun_weapon_trigger.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

struct FunFrontWeaponDefinition {
    std::int32_t id;
    float spread;
    float maximum_speed;
    float acceleration;
    float impact_impulse;
    std::size_t projectile_count;
    std::int32_t damage;
    std::int32_t trigger_interval;
    std::int16_t lifetime;
    bool reflects_from_edges;
    bool removes_after_vehicle_hit;
    bool directional_spread;
    // Ground-following rows hold height above the course surface and start
    // with owner immunity 6 (others 1); homing rows steer toward the nearest
    // eligible participant each update.
    bool follows_ground;
    bool homing;
};

// The supported rows are taken from the initialized 56-byte original weapon
// records. Other IDs remain disabled until their targeting and hit behavior is
// reconstructed. Zero-cadence weapons use the edge-triggered path; ID 0's 0.2s
// cadence is 24 updates at the captured 120 Hz manager rate. Accelerating rows
// add one to the constructor's planar-speed input before their first update.
// IDs 3 and 8 use the captured non-homing acceleration branch; ID 8's row also
// leaves the projectile alive after a vehicle hit. Its hit-mask and persistence
// path match one prepared original ID-8 self-impact;
// see analysis/evidence/FUN-DISRUPTOR-PERSISTENCE.md.
[[nodiscard]] inline const FunFrontWeaponDefinition* fun_front_weapon_definition(
    std::int32_t weapon_id) noexcept {
    static constexpr std::array<FunFrontWeaponDefinition, 9U> definitions{{
        {0, 0.0F, 9.0F, 0.0F, 0.0F, 1U, 6, 24, 32767, false, true, false, false, false},
        {1, 0.0F, 4.5F, 4.5F, 0.5F, 1U, 40, -1, 32767, false, true, false, true, true},
        {2, 0.0F, 4.5F, 0.0F, 0.3F, 1U, 30, -1, 480, true, true, false, false, false},
        {3, 0.0F, 7.5F, 10.0F, 0.5F, 1U, 40, -1, 32767, false, true, false, true, false},
        {4, 0.06F, 6.0F, 0.0F, 0.0F, 2U, 20, -1, 32767, false, true, false, false, false},
        {5, 0.2F, 4.0F, 5.0F, 0.2F, 6U, 20, -1, 32767, false, true, true, true, false},
        {6, 0.0F, 7.0F, 10.0F, 0.5F, 1U, 10, -1, 32767, false, true, false, true, false},
        {7, 0.0F, 7.0F, 5.0F, 0.6F, 1U, 100, -1, 720, true, true, false, true, false},
        {8, 0.06F, 7.5F, 10.0F, 0.0F, 2U, 20, -1, 32767, false, false, false, false, false},
    }};
    for (const auto& definition : definitions)
        if (definition.id == weapon_id) return &definition;
    return nullptr;
}

// Why a front shot left the pool during an update. `ground` and `edge` are the two
// terrain expiries (FUN_00412190 at 0x412410, FUN_00412ad0 at 0x412e35). `lifetime` is
// the countdown reaching zero. `other` covers a vehicle hit with the removal rule (row
// byte +0x07) and leaving the course bounds. A shot has at most one reason: the first
// mechanism of the update that sets its lifetime negative.
enum class FunProjectileExpiry : std::uint8_t { ground, edge, lifetime, other };

struct FunProjectileExpiryEvent {
    // Pool index during the update that expired the shot (compaction runs after).
    std::uint32_t slot{};
    std::int32_t weapon_id{-1};
    formats::AsphaltDuellCoursePoint position{};
    FunProjectileExpiry reason{FunProjectileExpiry::other};
    // Course layer of the shot at expiry (projectile record +0x323, the terrain
    // impact's layer argument of FUN_004128f0).
    std::int8_t layer{};
};

// Presentation requests in original manager order: per-slot terrain/vehicle/shield cues,
// followed by weapon-6 sweep requests in swap-and-recheck order.
enum class FunProjectileCueKind : std::uint8_t { vehicle, shield, ground, edge, sweep };
struct FunProjectileCueRequest {
    FunProjectileCueKind kind{};
    std::int32_t weapon_id{-1};
    std::array<float, 2U> position{};
    bool blocked{};
    std::uint8_t owner{};
};

// This bounded solo world handles the local owner and explicit test targets.
// ID 6 includes statically recovered EMP state; original impact, precision,
// moving-target, sound and visual-effect comparisons remain open.
class FunFrontProjectileWorld {
public:
    struct Target {
        OriginalVehicleState* car;
        const OriginalVehicleParameters* params;
        FunRefillState* equipment;
        std::uint8_t participant;
    };
    struct Hit {
        std::uint8_t attacker;
        std::uint8_t victim;
        bool blocked;
        bool crossed_death_threshold;
        std::int32_t weapon_id{-1};
        std::array<float, 2U> position{};
        formats::AsphaltDuellCoursePoint local_impact{};
        std::uint8_t layer{};
        float impact_z{};
        bool emp_started{};
        // Victim health below zero after this accepted hit (FUN_0040c840 on +0x908 after
        // FUN_0040ef00). The machine-gun (ID 0) impact gate is its negation (arg4).
        bool destroyed_after_hit{};
    };

    explicit FunFrontProjectileWorld(const CourseCollisionWorld& course) : course_(&course) {}

    // `owner` is the participant index of the vehicle later passed as `car`
    // to update(). Trigger-fired shots are owned by it, and that vehicle is
    // the hit and homing identity for that slot. Participant 0 keeps the
    // original single-player behaviour.
    void reset(const std::array<std::int32_t, 3U>& weapon_ids, std::uint8_t owner = 0U) {
        shots_.clear();
        motion_steps_.clear();
        predicates_.clear();
        hits_.clear();
        expired_.clear();
        cue_requests_.clear();
        triggers_ = {};
        car_participant_ = owner;
        muzzle_orientation_known_ = false;
        for (std::size_t i = 0; i < triggers_.size(); ++i) {
            const auto* definition = fun_front_weapon_definition(weapon_ids[i]);
            triggers_[i].weapon_id = definition ? definition->id : -1;
            triggers_[i].interval = definition ? definition->trigger_interval : -1;
        }
    }

    // FUN_004101c0 calls the projectile constructor eight times when a
    // cluster mine expires. The object pass follows the projectile pass, so
    // callers publish these shots only after the current update has completed.
    // `owner` defaults to participant 0; pass it explicitly when reset() set a
    // different car participant.
    void spawn_cluster(const std::array<float, 3U>& position, std::uint8_t owner = 0U) {
        constexpr float angle_step = 0x1.921fb4p-1F;
        const formats::AsphaltDuellCoursePoint origin{position[0], position[1], position[2]};
        const auto layer = course_->track_studio_course()
            ? original_projectile_ground(*course_, origin, origin).layer.value_or(std::int8_t{})
            : std::int8_t{};
        for (int i = 0; i < 8 && shots_.size() < 500U; ++i) {
            const double angle = static_cast<double>(i) * static_cast<double>(angle_step);
            const FunProjectileMotion motion{
                {position[0], position[1], position[2]},
                {static_cast<float>(dmath::cos(angle)),
                 static_cast<float>(dmath::sin(angle)), 0.0F}, 0.2F};
            // Cluster fragments always follow the ground; their ID 9 has no
            // weapon-table row, so the flag is supplied here instead.
            shots_.push_back({motion, 360, layer, slot_memory_ground_[shots_.size()], 6U, 20, true, true, 0U,
                              0.2F, 0.0F, 9, 0.0F, owner, true, false});
        }
    }

    // QA-only preparation corresponding to FUN_PREPARE_EMP_SWEEP_TICK in the shim.
    // Clone one live EMP shot, offset clone Y by +/-0.2 and expire all three in
    // the next update. Returns false without mutation unless the fixture applies.
    bool probe_prepare_emp_sweep() {
        if (shots_.size() != 1U || shots_[0].weapon_id != 6 || shots_[0].lifetime <= 0)
            return false;
        const Shot original = shots_[0];
        shots_.push_back(original);
        shots_.push_back(original);
        shots_[1].motion.position.y += 0.2F;
        shots_[2].motion.position.y -= 0.2F;
        for (auto& shot : shots_) shot.lifetime = 0;
        slot_memory_ground_[1] = original.ground_height;
        slot_memory_ground_[2] = original.ground_height;
        return true;
    }

    // QA-only preparation for a same-update Plasma ground impact and EMP vehicle hit.
    // Starting record is an already constructed EMP; the original probe changes the
    // corresponding record ID and positions before the update.
    bool probe_prepare_mixed_impact() {
        if (shots_.size() != 1U || shots_[0].weapon_id != 6 || shots_[0].lifetime <= 0)
            return false;
        const Shot original = shots_[0];
        shots_.push_back(original);
        shots_[0].weapon_id = 2;
        shots_[0].motion.position.z = -0.1F;
        shots_[0].acceleration = 0.0F;
        shots_[0].maximum_speed = 4.5F;
        shots_[0].damage = 30;
        shots_[0].impact_impulse = 0.3F;
        shots_[0].reflects_from_edges = true;
        shots_[0].follows_ground = false;
        shots_[0].homing = false;
        shots_[1].motion.position.x = 4.9F;
        slot_memory_ground_[1] = original.ground_height;
        return true;
    }

    // QA-only: relocate an existing Missile as in FUN_PREPARE_PROJECTILE_MINE.
    bool probe_set_missile_position(float x, float y, float z) {
        if (shots_.size() != 1U || shots_[0].weapon_id != 3 || shots_[0].lifetime <= 0)
            return false;
        shots_[0].motion.position = {x, y, z};
        return true;
    }

    // The action pass reads the orientation published by movement before
    // pair contacts. Standalone fixtures without movement use the previous
    // pitch and roll with current yaw (MCR-13-TERRAIN-COVERAGE, round 52).
    void update(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                float half_extent, FunRefillState& equipment, const std::array<bool, 3U>& held,
                const std::array<bool, 3U>& pressed,
                std::span<const Target> extra_targets = {},
                OriginalSmokePool* smoke_pool = nullptr) {
        launch_into(*this, car, half_extent, equipment, held, pressed, smoke_pool);
        advance(car, params, equipment, extra_targets, smoke_pool);
    }

    // Each driver's trigger and previous orientation are independent. All
    // launches append to the same manager before its single traversal.
    void launch_into(FunFrontProjectileWorld& manager, const OriginalVehicleState& car,
                     float half_extent, FunRefillState& equipment,
                     const std::array<bool, 3U>& held, const std::array<bool, 3U>& pressed,
                     OriginalSmokePool* smoke_pool = nullptr) {
        const FunMuzzleOrientation muzzle_orientation = muzzle_orientation_known_
            ? FunMuzzleOrientation{car.yaw, muzzle_orientation_.pitch, muzzle_orientation_.roll}
            : FunMuzzleOrientation{car.yaw, car.pitch, car.roll};
        // FUN_0040aef0 returns before producing any action while +0xa1c
        // contains an active EMP effect.
        if (car.car_active && car.emp.mask == 0U) {
            for (std::size_t i = 0; i < triggers_.size(); ++i) {
                const auto weapon_id = triggers_[i].weapon_id;
                if (weapon_id < 0) continue;
                const auto* definition = fun_front_weapon_definition(weapon_id);
                if (!definition) continue;
                if (triggers_[i].update(held[i], pressed[i], equipment.front[i]) !=
                    FunWeaponTriggerResult::fired) continue;
                const auto muzzle = car.movement_rotation
                    ? fun_weapon_muzzle_from_matrix(car, half_extent, *car.movement_rotation)
                    : fun_weapon_muzzle(car, half_extent, muzzle_orientation);
                const float initial_speed = definition->acceleration == 0.0F
                    ? definition->maximum_speed
                    : static_cast<float>(dmath::sqrt(
                          car.vel_x * car.vel_x + car.vel_y * car.vel_y)) + 1.0F;
                const auto spawned = spawn_fun_straight_projectiles(
                    muzzle.origin, muzzle.lateral_reference, muzzle.direction,
                    definition->spread, initial_speed, definition->projectile_count,
                    definition->directional_spread);
                for (const auto& motion : spawned) {
                    if (manager.shots_.size() >= 500U) break;
                    const bool follows_ground = definition->follows_ground;
                    // FUN_00411390 (0x4116b4) starts every shot on layer 0. So on a bridge
                    // its first step can end at an edge of the road below. Shots on the
                    // courses of this port start on the road of their car.
                    const auto layer = static_cast<std::int8_t>(
                        manager.course_->track_studio_course() ? car.current_layer : 0);
                    manager.shots_.push_back({motion, definition->lifetime,
                                      layer, manager.slot_memory_ground_[manager.shots_.size()],
                                      static_cast<std::uint8_t>(follows_ground ? 6U : 1U),
                                      definition->damage, definition->reflects_from_edges,
                                      definition->removes_after_vehicle_hit, 0U,
                                      definition->maximum_speed, definition->acceleration,
                                      definition->id, definition->impact_impulse,
                                      car_participant_, follows_ground, definition->homing});
                    // FUN_00411390 allocates a trail only when definition byte
                    // +0x08 is nonnegative; the emitter belongs to the shot.
                    if (smoke_pool && (definition->id == 1 || definition->id == 3 ||
                                       definition->id == 5 || definition->id == 6)) {
                        if (const auto emitter = smoke_pool->allocate_dynamic())
                            manager.shots_.back().smoke_emitter = static_cast<std::int8_t>(*emitter);
                    }
                }
            }
        }
        muzzle_orientation_ = {car.yaw, car.pitch, car.roll};
        muzzle_orientation_known_ = true;
    }

    void advance(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                 FunRefillState& equipment, std::span<const Target> extra_targets,
                 OriginalSmokePool* smoke_pool = nullptr) {
        hits_.clear();
        expired_.clear();
        cue_requests_.clear();
        motion_steps_.clear();
        predicates_.clear();
        for (std::size_t slot = 0; slot < shots_.size(); ++slot) {
            const std::size_t first_hit = hits_.size();
            std::optional<std::array<float, 2U>> shield_position;
            auto& shot = shots_[slot];
            int selected = -1;
            if (shot.homing) {
                // Pinned FUN_00411b40 scans participants by ascending index,
                // excludes the shot's owner and selects the nearest active
                // target ahead. The `car` argument occupies car_participant_;
                // extra targets fill the remaining indices.
                const OriginalVehicleState* nearest = nullptr;
                float nearest_distance = 1.0e20F;
                const auto consider = [&](const OriginalVehicleState* candidate, std::uint8_t id) {
                    if (!candidate || !candidate->car_active) return;
                    const double dx = candidate->pos_x - shot.motion.position.x;
                    const double dy = candidate->pos_y - shot.motion.position.y;
                    if (dx * shot.motion.direction.x + dy * shot.motion.direction.y < 0.0) return;
                    const double distance = dx * dx + dy * dy;
                    if (distance < nearest_distance) {
                        nearest_distance = static_cast<float>(distance);
                        nearest = candidate;
                        selected = id;
                    }
                };
                for (std::uint8_t id = 0U; id < 8U; ++id) {
                    if (id == shot.owner) continue;
                    if (id == car_participant_) {
                        consider(&car, id);
                        continue;
                    }
                    for (const auto& target : extra_targets)
                        if (target.participant == id) consider(target.car, id);
                }
                if (nearest) steer_fun_homing_projectile(shot.motion, nearest->pos_x, nearest->pos_y);
            }
            if (shot.acceleration != 0.0F) {
                shot.motion.speed += shot.acceleration / fun_projectile_manager_rate;
                if (shot.maximum_speed < shot.motion.speed)
                    shot.motion.speed = shot.maximum_speed;
            }
            const auto previous = shot.motion.position;
            advance_fun_projectile(shot.motion);
            // The countdown is decremented once per tick after the shot's own passes
            // (see the end of this iteration), as FUN_004125c0 does; the ground routine
            // below is gated on the value before that decrement.
            std::optional<FunProjectileExpiry> cause;
            const auto& p = shot.motion.position;
            const bool outside = std::abs(p.x) > course_->world_half_extent() ||
                                 std::abs(p.y) > course_->world_half_extent();
            if (outside) shot.lifetime = -1;
            if (record_motion_) motion_steps_.push_back({selected, shot});
            if (outside) {
                expired_.push_back({static_cast<std::uint32_t>(slot), shot.weapon_id,
                                    shot.motion.position, FunProjectileExpiry::other, shot.layer});
                continue;
            }
            // The edge routine takes the segment from the advanced point along the
            // stored float step and the pre-reflection direction (FUN_00412ad0).
            const float edge_step = fun_projectile_step(shot.motion.speed);
            const auto hit = find_fun_projectile_edge_contact(*course_, previous, p,
                shot.motion.direction, edge_step, shot.layer);
            if (record_motion_ && hit) {
                motion_steps_.back().boundary_face = hit->face_index;
                motion_steps_.back().edge = hit->edge_index;
            }
            bool reflected = false;
            // 0x412cd2..0x412cf1: z - stored ground in double against the double 0.05.
            if (hit && ((hit->face_flags & 2U) != 0U ||
                        fun_projectile_height_gate_open(p.z, shot.ground_height))) {
                if (shot.reflects_from_edges && hit->face_index < course_->faces().size() &&
                    hit->edge_index < 3U) {
                    const auto& face = course_->faces()[hit->face_index];
                    const auto first = face.vertices[hit->edge_index];
                    const auto second = face.vertices[(hit->edge_index + 1U) % 3U];
                    if (first >= 0 && second >= 0 &&
                        static_cast<std::size_t>(first) < course_->vertices().size() &&
                        static_cast<std::size_t>(second) < course_->vertices().size()) {
                        const auto& a = course_->vertices()[static_cast<std::size_t>(first)];
                        const auto& b = course_->vertices()[static_cast<std::size_t>(second)];
                        // 0x412ba0..0x412bb5: e is stored as float.
                        const float edge_x = static_cast<float>(
                            static_cast<double>(b.x) - static_cast<double>(a.x));
                        const float edge_y = static_cast<float>(
                            static_cast<double>(b.y) - static_cast<double>(a.y));
                        const auto reflected_direction = fun_projectile_reflect_direction(
                            edge_x, edge_y, shot.motion.direction);
                        if (reflected_direction) {
                            // The original undoes the edge step (x = float(x + P.x), with the
                            // float segment of the pre-reflection direction), reflects, then
                            // advances one stored step in the reflected direction.
                            const auto segment = fun_projectile_edge_segment(edge_step,
                                shot.motion.direction);
                            shot.motion.position.x = static_cast<float>(
                                static_cast<double>(shot.motion.position.x) + segment[0]);
                            shot.motion.position.y = static_cast<float>(
                                static_cast<double>(shot.motion.position.y) + segment[1]);
                            shot.motion.direction.x = reflected_direction->x;
                            shot.motion.direction.y = reflected_direction->y;
                            shot.motion.position.x = static_cast<float>(
                                static_cast<double>(edge_step) * shot.motion.direction.x +
                                shot.motion.position.x);
                            shot.motion.position.y = static_cast<float>(
                                static_cast<double>(edge_step) * shot.motion.direction.y +
                                shot.motion.position.y);
                            reflected = true;
                        }
                    }
                }
                if (!reflected) {
                    shot.motion.position = hit->position;
                    shot.lifetime = -1;
                    cause = FunProjectileExpiry::edge;
                }
            }
            if (shot.lifetime >= 0 && (!hit || reflected ||
                ((hit->face_flags & 2U) == 0U &&
                 !fun_projectile_height_gate_open(p.z, shot.ground_height)))) {
                const auto ground = original_projectile_ground(*course_, previous, p);
                if (record_motion_) motion_steps_.back().ground_face = ground.face_index;
                shot.ground_height = ground.height;
                slot_memory_ground_[slot] = ground.height;
                if (ground.layer) shot.layer = *ground.layer;
                if (ground.layer && shot.follows_ground) {
                    // FUN_00412190: after the face query, ground-following
                    // projectiles approach ground + 0.03 at 0.4 * speed per
                    // second. Owner immunity blocks downward adjustment.
                    shot.motion.direction.z = 0.0F;
                    const float desired = ground.height + 0.03F - p.z;
                    const float limit = (0.4F / fun_projectile_manager_rate) * shot.motion.speed;
                    const float adjustment = std::clamp(desired, -limit, limit);
                    if (adjustment >= 0.0F || shot.owner_immunity == 0U) {
                        // FUN_00412190 stores the applied vertical step as a
                        // speed-normalized slope for the type-0 scene rotation.
                        const double desired_x87 = static_cast<double>(ground.height) - p.z +
                            static_cast<double>(0.03F);
                        const double limit_x87 = static_cast<double>(0.4F) /
                            fun_projectile_manager_rate * shot.motion.speed;
                        double applied = desired_x87;
                        if (std::abs(applied) > limit_x87)
                            applied = std::copysign(static_cast<double>(static_cast<float>(limit_x87)), applied);
                        if (shot.motion.speed > 0.0F)
                            shot.visual_ground_correction = static_cast<float>(
                                applied * fun_projectile_manager_rate / shot.motion.speed);
                        shot.motion.position.z += adjustment;
                    }
                    shot.motion.position.z = std::max(shot.motion.position.z, ground.height + 0.03F);
                }
                if (shot.motion.position.z < ground.height) {
                    shot.lifetime = -1;
                    if (!cause) cause = FunProjectileExpiry::ground;
                }
            }
            // The original proceeds to participant checks even when the edge
            // or ground routine has marked the projectile for removal.
            const auto hit_target = [&](const Target& target) {
                if (!target.car || !target.params || !target.equipment ||
                    target.participant >= 8U)
                    return false;
                formats::AsphaltDuellCoursePoint local_impact{};
                const bool contact = target.car->car_active && original_projectile_vehicle_contact(
                    *target.car, *target.params, previous, p, &local_impact);
                if (record_motion_) predicates_.push_back({slot, target.participant, contact, shot.owner,
                                                          shot.weapon_id, shot.owner_immunity, shot.hit_participant_mask});
                // The manager decrements immunity when the owner contact
                // predicate is false, including after the owner is destroyed.
                if (target.participant == shot.owner && shot.owner_immunity > 0U) {
                    if (!contact) --shot.owner_immunity;
                    return false;
                }
                if (!contact) return false;
                const auto participant_bit = static_cast<std::uint8_t>(
                    1U << target.participant);
                if ((shot.hit_participant_mask & participant_bit) != 0U) return false;
                const auto before = target.car->current_health;
                // Projectile requests are emitted in manager order below. Avoid also
                // setting the victim's local shield cue, which would play it twice.
                const bool applied = apply_fun_projectile_damage(
                    *target.car, *target.equipment, shot.damage, false);
                if (!applied)
                    shield_position = std::array<float, 2U>{
                        static_cast<float>(target.car->pos_x), static_cast<float>(target.car->pos_y)};
                if (applied) {
                    // FUN_0040ef00 writes the latch after every accepted hit.
                    record_fun_damage_penalty(*target.car, shot.owner, target.participant);
                }
                if (applied) apply_fun_impact_impulse(*target.car, p, shot.impact_impulse);
                bool emp_started = false;
                if (applied && shot.weapon_id == 6) {
                    // ID 6's separate electronics protection check runs after
                    // the common damage routine (FUN_00412650 -> FUN_0040e5a0).
                    if (target.equipment->special_remaining != 0U) {
                        target.equipment->special_remaining = 0U;
                        shield_position = std::array<float, 2U>{
                            static_cast<float>(target.car->pos_x), static_cast<float>(target.car->pos_y)};
                    } else if (const auto effect = fun_emp_effect_index(
                                   target.car->forward_x, target.car->vel_y)) {
                        emp_started = target.car->emp.activate(*effect, 360);
                    }
                }
                shot.hit_participant_mask = static_cast<std::uint8_t>(
                    shot.hit_participant_mask | participant_bit);
                hits_.push_back({shot.owner, target.participant, !applied,
                    applied && before >= 0 && target.car->current_health < 0,
                    shot.weapon_id, {p.x, p.y}, local_impact,
                    static_cast<std::uint8_t>(shot.layer), p.z, emp_started,
                    applied && target.car->current_health < 0});
                // FUN_004117c0 records one hit per participant in the shot's
                // mask. Definition byte +0x07 decides whether a vehicle hit
                // also expires the projectile; ID 8 clears that flag.
                if (shot.removes_after_vehicle_hit) {
                    shot.lifetime = -1;
                    if (!cause) cause = FunProjectileExpiry::other;
                }
                return true;
            };
            // Original walks participant IDs in ascending order; the `car`
            // argument occupies car_participant_ and extra targets are explicit
            // test fixtures that can arrive unsorted. The first accepted hit ends the walk.
            bool found = false;
            for (std::uint8_t id = 0U; id < 8U && !found; ++id) {
                if (id == car_participant_) {
                    found = hit_target({&car, &params, &equipment, id});
                    continue;
                }
                for (const auto& target : extra_targets) {
                    if (target.participant == id && hit_target(target)) {
                        found = true;
                        break;
                    }
                }
            }
            // FUN_004125c0: the countdown word is decremented once per tick; it turns
            // negative only from zero, and a shot already expired by another pass keeps
            // that reason.
            if (shot.lifetime >= 0 && --shot.lifetime < 0 && !cause)
                cause = FunProjectileExpiry::lifetime;
            if (cause)
                expired_.push_back({static_cast<std::uint32_t>(slot), shot.weapon_id,
                                    shot.motion.position, *cause, shot.layer});
            if (cause == FunProjectileExpiry::ground || cause == FunProjectileExpiry::edge) {
                cue_requests_.push_back({*cause == FunProjectileExpiry::ground
                                             ? FunProjectileCueKind::ground : FunProjectileCueKind::edge,
                                         shot.weapon_id, {p.x, p.y}, false, shot.owner});
            }
            for (std::size_t hit_index = first_hit; hit_index < hits_.size(); ++hit_index) {
                const auto& impact = hits_[hit_index];
                cue_requests_.push_back({FunProjectileCueKind::vehicle, impact.weapon_id,
                                         impact.position, impact.blocked, shot.owner});
            }
            if (shield_position)
                cue_requests_.push_back({FunProjectileCueKind::shield, shot.weapon_id,
                                         *shield_position, false, shot.owner});
        }
        // FUN_004117c0 emits surviving projectile trails after the movement
        // and impact pass, before swap-and-recheck pool compaction.
        if (smoke_pool) for (const auto& shot : shots_) {
            if (shot.smoke_emitter < 0 || shot.lifetime < 0) continue;
            const auto& d = shot.motion.direction;
            const double magnitude = dmath::sqrt(static_cast<double>(d.x) * d.x +
                                               static_cast<double>(d.y) * d.y);
            if (!(magnitude > 0.0)) continue;
            const auto kind = static_cast<std::uint8_t>(shot.weapon_id == 5 ? 3U : 0U);
            smoke_pool->emit_projectile(static_cast<std::size_t>(shot.smoke_emitter), OriginalSmokePuff{
                shot.motion.position.x, shot.motion.position.y, shot.motion.position.z,
                original_smoke_initial_lifetime(kind, 0), static_cast<std::uint8_t>(shot.layer),
                static_cast<float>(d.x / magnitude), static_cast<float>(d.y / magnitude),
                kind, 0U, car.tick});
        }
        // FUN_004125c0 compacts the pool by moving its last active record
        // into each expired slot, then examines that slot again.
        for (std::size_t i = 0; i < shots_.size();) {
            if (shots_[i].lifetime < 0) {
                if (shots_[i].weapon_id == 6) {
                    const auto& pos = shots_[i].motion.position;
                    cue_requests_.push_back({FunProjectileCueKind::sweep, 6, {pos.x, pos.y}, false, shots_[i].owner});
                }
                if (i + 1U != shots_.size()) {
                    // The record moves with its stored ground (48-byte copy); the vacated
                    // last slot keeps its bytes, which is what a later spawn there reads.
                    slot_memory_ground_[i] = shots_.back().ground_height;
                    shots_[i] = shots_.back();
                }
                shots_.pop_back();
            } else {
                ++i;
            }
        }
    }

    struct Shot {
        FunProjectileMotion motion;
        std::int16_t lifetime;
        std::int8_t layer;
        float ground_height;
        std::uint8_t owner_immunity;
        std::int32_t damage;
        bool reflects_from_edges;
        bool removes_after_vehicle_hit;
        std::uint8_t hit_participant_mask;
        float maximum_speed;
        float acceleration;
        std::int32_t weapon_id;
        float impact_impulse;
        std::uint8_t owner;
        bool follows_ground;
        bool homing;
        float visual_ground_correction{};
        std::int8_t smoke_emitter{-1};
    };
    struct MotionStep {
        int target;
        Shot shot;
        std::optional<std::uint32_t> boundary_face{};
        int edge{-1};
        std::optional<std::uint32_t> ground_face{};
    };
    struct Predicate {
        std::size_t slot;
        std::uint8_t participant;
        bool contact;
        std::uint8_t owner;
        std::int32_t weapon;
        std::uint8_t immunity;
        std::uint8_t mask;
    };
    [[nodiscard]] std::span<const Predicate> predicates() const noexcept { return predicates_; }
    // Ordered state immediately after movement, before terrain and victims.
    void record_motion(bool enabled) noexcept { record_motion_ = enabled; }
    [[nodiscard]] std::span<const MotionStep> motion_steps() const noexcept { return motion_steps_; }
    [[nodiscard]] std::span<const Shot> shots() const noexcept { return shots_; }
    [[nodiscard]] std::span<const Hit> hits() const noexcept { return hits_; }
    [[nodiscard]] std::span<const FunProjectileCueRequest> cue_requests() const noexcept {
        return cue_requests_;
    }
    // Shots that left the pool in the last update(), in slot order. Empty before the
    // first update and after reset(). The ground and edge expiries are the terrain
    // events of FUN_004128f0; see terrain_impact_sound_for_expiry for the sound policy.
    [[nodiscard]] std::span<const FunProjectileExpiryEvent> expired() const noexcept {
        return expired_;
    }

private:
    Binding<const CourseCollisionWorld> course_;
    std::array<FunWeaponTrigger, 3U> triggers_{};
    std::uint8_t car_participant_{0U};
    bool record_motion_{};
    std::vector<MotionStep> motion_steps_;
    std::vector<Predicate> predicates_;
    std::vector<Shot> shots_;
    // Pool memory of the stored ground (record +0x314, MCR-13-PROJECTILE-SLOT-STATE.md
    // sections 1 to 4). FUN_00411390 does not write it, so a new shot takes the value its
    // slot held: zero for a never-used index, else the last value stored there. Spawn and
    // reset do not clear it. Live records mirror it; a move copies the record's value.
    std::array<float, 500U> slot_memory_ground_{};
    std::vector<Hit> hits_;
    std::vector<FunProjectileExpiryEvent> expired_;
    std::vector<FunProjectileCueRequest> cue_requests_;
    FunMuzzleOrientation muzzle_orientation_{};
    bool muzzle_orientation_known_{false};
};

} // namespace mcr::simulation
