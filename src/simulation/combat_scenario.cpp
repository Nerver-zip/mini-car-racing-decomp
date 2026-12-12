#include "mcr/simulation/combat_scenario.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iomanip>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>

#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_destruction_effects.hpp"
#include "mcr/simulation/fun_extra.hpp"

namespace mcr::simulation {
namespace {

// Rear IDs accepted by FunRearMineWorld::step (0..4 place objects).
constexpr std::int32_t kMaxRearWeaponId = 4;

const CombatScriptInput& input_at(const std::vector<CombatScriptInput>& script, std::uint64_t tick) {
    static const CombatScriptInput neutral{};
    return tick < script.size() ? script[static_cast<std::size_t>(tick)] : neutral;
}

const FunFrontWeaponDefinition* front_definition(std::int32_t weapon_id) {
    return weapon_id < 0 ? nullptr : fun_front_weapon_definition(weapon_id);
}

std::int32_t nominal_damage(std::int32_t weapon_id) {
    const auto* definition = front_definition(weapon_id);
    return definition ? definition->damage : -1;
}

// Unknown rows (cluster fragments) are non-removing, matching spawn_cluster.
bool removes_on_vehicle_hit(std::int32_t weapon_id) {
    const auto* definition = front_definition(weapon_id);
    return definition ? definition->removes_after_vehicle_hit : false;
}

CombatParticipantSample sample_participant(std::uint8_t id, const OriginalVehicleState& car,
                                          const FunRefillState& equipment) {
    CombatParticipantSample sample;
    sample.id = id;
    sample.active = car.car_active;
    sample.health = car.current_health;
    sample.max_health = car.max_health;
    sample.protection = equipment.special_remaining;
    sample.emp_mask = car.emp.mask;
    sample.respawn_timer = car.respawn_timer;
    sample.position = {car.pos_x, car.pos_y, car.pos_z};
    sample.velocity = {car.vel_x, car.vel_y, car.vel_z};
    sample.forward = {car.forward_x, car.forward_y};
    sample.face_id = car.face_id;
    sample.contact_state = static_cast<std::uint8_t>(car.contact_state);
    return sample;
}

CombatProjectileSample sample_projectile(std::size_t index, const FunFrontProjectileWorld::Shot& shot) {
    CombatProjectileSample sample;
    sample.owner = shot.owner;
    sample.weapon_id = shot.weapon_id;
    sample.pool_index = index;
    sample.position = {shot.motion.position.x, shot.motion.position.y, shot.motion.position.z};
    sample.direction = {shot.motion.direction.x, shot.motion.direction.y, shot.motion.direction.z};
    sample.speed = shot.motion.speed;
    sample.acceleration = shot.acceleration;
    sample.lifetime = shot.lifetime;
    sample.layer = shot.layer;
    sample.ground_height = shot.ground_height;
    sample.hit_mask = shot.hit_participant_mask;
    sample.homing = shot.homing;
    sample.follows_ground = shot.follows_ground;
    return sample;
}

FunModeSessionConfig session_config(FunModeSessionConfig config, std::size_t participants) {
    config.participants = participants;
    return config;
}

const char* event_kind_name(CombatEventKind kind) {
    switch (kind) {
    case CombatEventKind::respawned: return "respawned";
    case CombatEventKind::destroyed: return "destroyed";
    case CombatEventKind::rear_charge: return "rear_charge";
    case CombatEventKind::rear_contact: return "rear_contact";
    case CombatEventKind::cluster_expired: return "cluster_expired";
    case CombatEventKind::rear_contact_other: return "rear_contact_other";
    case CombatEventKind::vehicle_collision: return "vehicle_collision";
    case CombatEventKind::pickup: return "pickup";
    }
    return "unknown";
}

void write_float(std::ostream& out, double value) {
    if (!std::isfinite(value)) {
        out << "null";
        return;
    }
    out << std::setprecision(17) << value;
}

void write_float_f(std::ostream& out, float value) {
    if (!std::isfinite(value)) {
        out << "null";
        return;
    }
    out << std::setprecision(9) << value;
}

template <typename T>
void write_list(std::ostream& out, std::initializer_list<T> values, bool as_double) {
    out << '[';
    bool first = true;
    for (const auto value : values) {
        if (!first) out << ',';
        first = false;
        if (as_double) write_float(out, static_cast<double>(value));
        else write_float_f(out, static_cast<float>(value));
    }
    out << ']';
}

} // namespace

std::optional<CombatCollisionEllipse> combat_collision_ellipse(
    const formats::AsphaltDuellMeshPayloadView& model) noexcept {
    OriginalVehicleParameters params;  // only the three ellipse fields are read
    if (!apply_original_model_collision_ellipse(params, model)) return std::nullopt;
    CombatCollisionEllipse ellipse{params.bounding_radius, params.aspect_scale, params.wheel_radius};
    ellipse.contact_anchors = original_model_contact_anchors(model);
    return ellipse;
}

CombatParticipantSpec production_participant(std::uint8_t id, std::size_t model_index,
                                             const formats::AsphaltDuellMeshPayloadView& model) {
    const auto ellipse = combat_collision_ellipse(model);
    if (!ellipse)
        throw std::invalid_argument("combat scenario: model has no recoverable collision ellipse");
    CombatParticipantSpec spec;
    spec.id = id;
    spec.model_index = model_index;
    const auto params = OriginalVehicleParameters::from_model_index(
        model_index, spec.engine_upgrade_level, spec.tire_upgrade_level, spec.armor_upgrade_level);
    spec.initial.max_health = params.max_health;
    spec.initial.current_health = params.max_health;
    spec.initial.fun_self_index = static_cast<std::int32_t>(id);  // original +0xaa4
    spec.collision_ellipse = *ellipse;
    return spec;
}

CombatScenario::Participant::Participant(const CombatParticipantSpec& source,
                                         const CourseCollisionWorld& course)
    : spec(source),
      params(OriginalVehicleParameters::from_model_index(source.model_index,
                                                        source.engine_upgrade_level,
                                                        source.tire_upgrade_level,
                                                        source.armor_upgrade_level)),
      car(source.initial),
      equipment(source.equipment),
      lifecycle(source.initial, course),
      front(course),
      rear_sampler(),
      extra_sampler() {
    car.fun_self_index = spec.id;
    // build_participants has checked the ellipse. Replace the fallback circle
    // (0.135 radius, 1.5 stretch) with the participant's model ellipse.
    const auto& ellipse = *source.collision_ellipse;
    params.bounding_radius = ellipse.bounding_radius;
    params.aspect_scale = ellipse.aspect_scale;
    params.wheel_radius = ellipse.wheel_radius;
    params.model_contact_anchors = ellipse.contact_anchors;
    // The caller's Ram-Booster input becomes the vehicle's source flag. Only
    // the pair pass reads it; the physics steps do not.
    if (source.ram_booster) car.fun_ram_booster_source = true;
    front.reset(source.front_weapon_ids, source.id);
}

std::vector<CombatScenario::Participant> CombatScenario::build_participants(
    const CourseCollisionWorld& course, const std::vector<CombatParticipantSpec>& specs,
    bool vehicle_collisions) {
    if (specs.empty() || specs.size() > combat_scenario_max_participants)
        throw std::invalid_argument("combat scenario: participant count must be in 1..8");

    std::vector<std::size_t> order(specs.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](std::size_t a, std::size_t b) { return specs[a].id < specs[b].id; });
    for (std::size_t i = 0; i < order.size(); ++i) {
        if (specs[order[i]].id != i)
            throw std::invalid_argument("combat scenario: participant ids must be exactly 0..n-1");
    }

    std::vector<Participant> participants;
    participants.reserve(specs.size());
    for (const auto index : order) {
        const auto& spec = specs[index];
        bool any_front = false;
        for (const auto weapon_id : spec.front_weapon_ids) {
            if (weapon_id < 0) continue;
            if (!fun_front_weapon_definition(weapon_id))
                throw std::invalid_argument("combat scenario: unknown front weapon id");
            any_front = true;
        }
        if (spec.rear_weapon_id < -1 || spec.rear_weapon_id > kMaxRearWeaponId)
            throw std::invalid_argument("combat scenario: rear weapon id out of range");
        if (!spec.collision_ellipse)
            throw std::invalid_argument("combat scenario: collision ellipse is required (see combat_collision_ellipse)");
        const auto& ellipse = *spec.collision_ellipse;
        if (!(ellipse.bounding_radius > 0.0F) || !(ellipse.aspect_scale > 0.0F) ||
            !(ellipse.wheel_radius > 0.0F) || !std::isfinite(ellipse.bounding_radius) ||
            !std::isfinite(ellipse.aspect_scale) || !std::isfinite(ellipse.wheel_radius))
            throw std::invalid_argument("combat scenario: collision ellipse values must be finite and positive");
        if (any_front && !(spec.muzzle_half_extent > 0.0F))
            throw std::invalid_argument("combat scenario: muzzle_half_extent must be set for shooters");
        if (vehicle_collisions) {
            if (!(spec.collision_mass > 0.0F))
                throw std::invalid_argument("combat scenario: collision_mass must be set for vehicle collisions");
            const auto& e = spec.collision_extents;
            if (!(e[0] < e[1]) || !(e[2] < e[3]))
                throw std::invalid_argument("combat scenario: collision_extents need min < max on both axes");
        }
        participants.emplace_back(spec, course);
    }
    return participants;
}

CombatScenario::CombatScenario(const CourseCollisionWorld& course, CombatScenarioConfig config)
    : course_(course),
      participants_(build_participants(course, config.participants, config.vehicle_collisions)),
      rear_(course.world_half_extent()),
      combat_(participants_.size()),
      session_(session_config(config.session, participants_.size())),
      keep_telemetry_(config.keep_telemetry),
      vehicle_collisions_(config.vehicle_collisions),
      vehicle_collision_first_tick_(config.vehicle_collision_first_tick) {}

const CombatScenario::Participant& CombatScenario::at(std::uint8_t id) const {
    if (id >= participants_.size()) throw std::out_of_range("combat scenario: unknown participant");
    return participants_[id];
}

CombatScenario::Participant& CombatScenario::at(std::uint8_t id) {
    if (id >= participants_.size()) throw std::out_of_range("combat scenario: unknown participant");
    return participants_[id];
}

const OriginalVehicleState& CombatScenario::car(std::uint8_t id) const { return at(id).car; }
const OriginalVehicleParameters& CombatScenario::params(std::uint8_t id) const { return at(id).params; }
const FunRefillState& CombatScenario::equipment(std::uint8_t id) const { return at(id).equipment; }
void CombatScenario::probe_set_front_remaining(std::uint8_t id, std::size_t slot,
                                              std::uint32_t remaining) {
    auto& participant = at(id);
    if (slot >= participant.equipment.front.size())
        throw std::out_of_range("combat scenario: front slot out of range");
    participant.equipment.front[slot].remaining = remaining;
}
void CombatScenario::probe_set_car_pose(std::uint8_t id, double x, double y, double z,
                                        double heading, double vx, double vy) {
    auto& car = at(id).car;
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = z;
    car.ground_z = z;
    car.prev_ground_z = z;
    car.yaw = heading;
    car.forward_x = std::cos(heading);
    car.forward_y = std::sin(heading);
    car.vel_x = vx;
    car.vel_y = vy;
    car.vel_z = 0.0;
    car.speed = std::sqrt(vx * vx + vy * vy);
    car.wheel_positions_valid = false;
}
void CombatScenario::probe_set_car_position(std::uint8_t id, double x, double y, double z) {
    auto& car = at(id).car;
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = z;
    car.wheel_positions_valid = false;
}
bool CombatScenario::probe_prepare_emp_sweep(std::uint8_t id) {
    (void)at(id);
    return global_shots().size() == 1U && global_shots()[0].owner == id &&
           participants_.front().front.world().probe_prepare_emp_sweep();
}
bool CombatScenario::probe_prepare_mixed_impact(std::uint8_t id) {
    (void)at(id);
    return global_shots().size() == 1U && global_shots()[0].owner == id &&
           participants_.front().front.world().probe_prepare_mixed_impact();
}
bool CombatScenario::probe_set_missile_position(std::uint8_t id, float x, float y, float z) {
    (void)at(id);
    return global_shots().size() == 1U && global_shots()[0].owner == id &&
           participants_.front().front.world().probe_set_missile_position(x, y, z);
}
void CombatScenario::probe_set_health(std::uint8_t id, std::int32_t health) {
    at(id).car.current_health = health;
}
void CombatScenario::probe_set_deathmatch_point(std::uint8_t id) {
    session_.probe_set_deathmatch_point(id);
}
std::vector<formats::AsphaltDuellCoursePoint> CombatScenario::car_positions() const {
    std::vector<formats::AsphaltDuellCoursePoint> positions;
    positions.reserve(participants_.size());
    for (const auto& p : participants_)
        positions.push_back({static_cast<float>(p.car.pos_x), static_cast<float>(p.car.pos_y),
                             static_cast<float>(p.car.pos_z)});
    return positions;
}

void CombatScenario::initialize_objects(CourseCollisionWorld& course, FunGameplayRng& gameplay,
                                        FunCosmeticRng& cosmetic, PickupObserver observer,
                                        FunCosmeticObserver cosmetics) {
    if (&course != &course_ || tick_ || pickups_ || !gameplay.seeded())
        throw std::invalid_argument("object setup requires the initial course and a seeded RNG");
    auto& clock = rear_.object_clock();
    object_course_ = &course;
    gameplay_ = &gameplay;
    pickup_observer_ = observer;
    cosmetic_observer_ = cosmetics;
    set_cosmetic_trace(&cosmetic.state(), nullptr);
    pickups_.emplace(course_, &clock);
    pickups_->initialize_original(car_positions(), gameplay.state(), session_.mode() == FunMode::keep_flag,
                                  observer);
    if (!course_objects_.allocate(course_.hazards(), clock, cosmetic.state(), cosmetics))
        throw std::runtime_error("course object pool exhausted at setup");
    course_objects_.apply(course, clock);
    if (session_.mode() == FunMode::keep_flag) {
        objective_.emplace(build_fun_objective_candidates(course_), std::nullopt, 0U);
        objective_->use_shared_rng(gameplay.state(), observer);
        objective_->use_shared_object_clock(&clock);
        update_objective(false);
    }
    // The neutral initialization pass ages the initial Keep flag too.
    clock.pool.tick([](auto, auto) {});
}

void CombatScenario::update_objective(bool stage) {
    if (!objective_) return;
    std::array<FunFlagVehicle, combat_scenario_max_participants> vehicles{};
    for (const auto& p : participants_)
        vehicles[p.spec.id] = {&p.car, &p.params, p.spec.muzzle_half_extent};
    const auto grid = std::span{vehicles}.first(participants_.size());
    if (stage) objective_->stage_update(session_, grid);
    else objective_->update(session_, grid);
}

void CombatScenario::probe_set_pickups(std::vector<FunInitialPickup> pickups) {
    if (!pickups_) pickups_.emplace(course_, &rear_.object_clock());
    pickups_->probe_set_objects(std::move(pickups));
}
void CombatScenario::probe_set_protection(std::uint8_t id, std::uint8_t remaining) {
    at(id).equipment.special_remaining = remaining;
}
std::uint32_t CombatScenario::sampled_buttons(std::uint8_t id) const {
    const auto& p = at(id);
    const auto levels = p.front.trigger().previous();
    return (levels[0] ? 1U : 0U) | (levels[1] ? 2U : 0U) | (levels[2] ? 4U : 0U) |
           (p.extra_sampler.latched() ? 8U : 0U) | (p.rear_sampler.latched() ? 16U : 0U);
}
bool CombatScenario::low_health_latched(std::uint8_t id) const { return at(id).low_health.latched(); }
std::span<const FunFrontProjectileWorld::Shot> CombatScenario::shots(std::uint8_t id) const {
    return at(id).owned_shots;
}
std::span<const FunProjectileCueRequest> CombatScenario::projectile_cue_requests(std::uint8_t id) const {
    return at(id).owned_cues;
}
std::span<const FunProjectileImpactEffect> CombatScenario::projectile_impact_effects() const noexcept {
    return impact_effects_.effects();
}
std::vector<FunRearMineWorld::Mine> CombatScenario::rear_objects(std::uint8_t id) const {
    (void)at(id);
    std::vector<FunRearMineWorld::Mine> owned;
    for (const auto& mine : rear_.mines()) {
        if (mine.deployer == id) owned.push_back(mine);
    }
    return owned;
}
const std::vector<CombatHitSample>& CombatScenario::hits_dealt(std::uint8_t id) const {
    return at(id).hits_dealt;
}
const std::vector<CombatHitSample>& CombatScenario::hits_received(std::uint8_t id) const {
    return at(id).hits_received;
}

std::uint64_t CombatScenario::run_until(const std::function<bool(const CombatScenario&)>& stop,
                                        std::uint64_t max_ticks) {
    std::uint64_t ran = 0;
    while (ran < max_ticks && !(stop && stop(*this))) {
        (void)step();
        ++ran;
    }
    return ran;
}

const CombatTickRecord& CombatScenario::step(FunVehicleObserver observer, void* context) {
    CombatTickRecord record;
    record.tick = tick_;

    // 1. Respawn before physics, as in the drive loop (FunVehicleLifecycle::pre_step).
    for (auto& p : participants_) {
        const bool was_active = p.car.car_active;
        (void)p.lifecycle.pre_step(p.car, p.spec.respawns);
        if (!was_active && p.car.car_active) {
            combat_.clear(p.spec.id);
            p.low_health.clear();  // +0xa14 at 0x40ab56
            record.events.push_back({CombatEventKind::respawned, p.spec.id});
        }
    }

    if (object_course_) course_objects_.apply(*object_course_, rear_.object_clock());
    vehicle_updates_.clear();
    for (auto& p : participants_) {
        const auto& spec = p.spec;
        vehicle_updates_.push_back({
            {spec.id, &p.car, &p.equipment, {spec.collision_extents, spec.collision_mass}},
            p.params, input_at(spec.script, tick_).vehicle,
            p.car.car_active ? FunMotion::drive : FunMotion::inactive, nullptr, nullptr, true});
    }
    const auto collisions = step_fun_vehicles(course_, vehicle_updates_,
        vehicle_collisions_ && tick_ >= vehicle_collision_first_tick_, combat_, observer, context,
        object_course_ ? cosmetic_rng_ : nullptr, cosmetic_observer_);
    for (const auto& request : collisions.damage) {
        CombatEvent event{CombatEventKind::vehicle_collision, request.victim};
        event.source = request.source;
        event.count = static_cast<std::uint32_t>(request.amount);
        event.blocked = request.blocked ? 1U : 0U;
        record.events.push_back(event);
    }
    for (const auto& cue : collisions.cues) {
        if (cue.kind == FunVehicleCollisionCue::Kind::shield)
            emit_single_cue(cue_sink_, audio::CombatCue::shield_block, tick_, cue.position);
        else
            emit_collision_spark_cue(cue_sink_, tick_, cue.position, cue.intensity);
    }
    for (auto& p : participants_)
        combat_.observe_vehicle_self_damage(p.spec.id, p.car);

    // 2d. Extra action (Jumpjets, Nitro). The drive loop samples the extra key after the
    //     vehicle step and the car-to-car pass (native_original_drive_loop.cpp, the
    //     activate_fun_jumpjet / activate_fun_nitro pair), so the same order is kept here.
    for (auto& p : participants_) {
        // RVA 0x47f50 samples all bindings, even when an empty slot
        // rejects the request later at RVA 0xaef0.
        const auto& input = input_at(p.spec.script, tick_);
        const bool pressed = p.extra_sampler.step(tick_, input.extra_held, p.car.emp.mask != 0U);
        if (p.spec.extra_id < 0) continue;
        // Each activation checks the extra id, so only the one matching spec.extra_id acts.
        (void)activate_fun_jumpjet(p.car, p.equipment, p.spec.extra_id, pressed);
        (void)activate_fun_nitro(p.car, p.equipment, p.spec.extra_id, pressed);
    }

    // 3. Rear deployments in ascending id order (FUN_0040aef0 -> FUN_0040f630).
    //    The shared object contact pass follows the projectile update below.
    std::vector<RearContactTarget> rear_targets;
    rear_targets.reserve(participants_.size());
    for (auto& p : participants_) rear_targets.push_back({p.spec.id, p.car, p.params, p.equipment, &p.low_health});
    for (auto& p : participants_) {
        const auto& input = input_at(p.spec.script, tick_);
        const bool pressed = p.rear_sampler.step(tick_, input.rear_held, p.car.emp.mask != 0U);
        const auto deploy = rear_.deploy(p.car, p.equipment, p.spec.id, p.spec.rear_weapon_id,
                                         pressed, true);
        if (deploy.charge_consumed) {
            CombatEvent event{CombatEventKind::rear_charge, p.spec.id, p.spec.rear_weapon_id};
            event.count = deploy.mine_created ? 1U : 0U;
            record.events.push_back(event);
        }
    }
    // 4. The race has one manager. Trigger state stays with each driver.
    // Append every launch before processing the first slot (RVA 0x117c0).
    auto& primary = participants_.front();
    auto& manager = primary.front.world();
    std::array<CombatShooterSample, 8> shooters{};
    std::vector<FunFrontProjectileWorld::Target> targets;
    for (const auto& shot : manager.shots()) ++shooters[shot.owner].live_before;
    for (auto& p : participants_) {
        const auto id = p.spec.id;
        auto& stats = shooters[id];
        stats.participant = id;
        p.owned_cues.clear();
        if (id != primary.spec.id && p.car.car_active)
            targets.push_back({&p.car, &p.params, &p.equipment, id});
        const auto& request = input_at(p.spec.script, tick_);
        const auto held = request.raw_front_input
            ? p.front.trigger().sample(tick_, request.fire_held) : request.fire_held;
        const auto before = p.equipment.front;
        const auto live = manager.shots().size();
        p.front.world().launch_into(manager, p.car, p.spec.muzzle_half_extent, p.equipment,
                                    held, p.front.trigger().advance(held));
        stats.spawned = manager.shots().size() - live;
        for (std::size_t i = 0; i < before.size(); ++i) {
            stats.ammo_remaining[i] = p.equipment.front[i].remaining;
            if (stats.ammo_remaining[i] < before[i].remaining)
                stats.fired_mask = static_cast<std::uint8_t>(stats.fired_mask | (1U << i));
        }
    }
    manager.advance(primary.car, primary.params, primary.equipment, targets);
    for (const auto& cue : manager.cue_requests()) at(cue.owner).owned_cues.push_back(cue);
    if (cosmetic_rng_) {
        CombatCueLog sounds;
        emit_ordered_projectile_cues(&sounds, manager.cue_requests(), tick_);
        resolve_projectile_cue_sounds(sounds, *cosmetic_rng_, cosmetic_observer_);
        if (projectile_sound_sink_)
            for (const auto& cue : sounds.events()) projectile_sound_sink_->push(cue);
    }
    emit_ordered_projectile_cues(cue_sink_, manager.cue_requests(), tick_, false);
    const auto hits = manager.hits();
    combat_.observe(hits);
    impact_effects_.add(hits);
    impact_effects_.add_terrain(manager.expired());
    for (const auto& hit : hits) {
        if (removes_on_vehicle_hit(hit.weapon_id)) ++shooters[hit.attacker].expired_vehicle_hit;
        const auto& victim = at(hit.victim);
        CombatHitSample sample;
        sample.tick = tick_;
        sample.attacker = hit.attacker;
        sample.victim = hit.victim;
        sample.weapon_id = hit.weapon_id;
        sample.blocked = hit.blocked;
        sample.crossed_death_threshold = hit.crossed_death_threshold;
        sample.nominal_damage = nominal_damage(hit.weapon_id);
        sample.position = hit.position;
        sample.victim_position = {victim.car.pos_x, victim.car.pos_y};
        sample.victim_health_after = victim.car.current_health;
        sample.victim_protection_after = victim.equipment.special_remaining;
        record.hits.push_back(sample);
        at(hit.victim).hits_received.push_back(sample);
        at(hit.attacker).hits_dealt.push_back(sample);
    }
    for (const auto& shot : manager.shots()) ++shooters[shot.owner].live_after;
    for (const auto& p : participants_) {
        auto& stats = shooters[p.spec.id];
        const auto total = stats.live_before + stats.spawned;
        if (total < stats.live_after + stats.expired_vehicle_hit)
            throw std::logic_error("combat scenario: projectile pool accounting mismatch");
        stats.expired_unclassified = total - stats.live_after - stats.expired_vehicle_hit;
        const bool equipped = std::any_of(p.spec.front_weapon_ids.begin(), p.spec.front_weapon_ids.end(),
                                          [](std::int32_t id) { return id >= 0; });
        if (equipped || total || stats.fired_mask) record.shooters.push_back(stats);
    }

    // Object contacts and cluster expiry follow the projectile manager (0x4204e1..0x4204ec).
    FunRearMineWorld::Update rear_update{};
    FunRefillWorld::Collected collected;
    const auto entries = course_objects_.pass_entries(rear_.object_clock(), course_.world_half_extent());
    rear_.contact_pass(rear_targets, rear_update, pickups_ ? &*pickups_ : nullptr,
                       pickups_ ? &collected : nullptr, objective_ ? &*objective_ : nullptr, &session_, entries);
    for (std::size_t i = 0; i < collected.contacts.size(); ++i) {
        const auto& pickup = collected.contacts[i];
        CombatEvent event{CombatEventKind::pickup, collected.participants.at(i), pickup.definition};
        event.count = static_cast<std::uint32_t>(pickup.pool_slot);
        record.events.push_back(event);
    }
    // The contact pass has already released expired mines and dispatched
    // fragments. Age the allocation metadata for each surviving generation.
    if (object_course_) rear_.object_clock().pool.tick([](auto, auto) {});
    // Contact effects and the cluster expiry are world effects of this pass (after the
    // projectile hits of this tick, which were added above).
    for (const auto& spawn : rear_update.impact_spawns)
        impact_effects_.add_world(spawn.slot, spawn.position, spawn.layer);
    for (const auto& attachment : rear_update.emp_attachments)
        impact_effects_.add_emp_attachment(attachment.victim, attachment.layer);
    emit_rear_cues(cue_sink_, rear_update, std::nullopt, {}, tick_);
    for (const auto& contact : rear_update.contacts) {
        if (contact.damage_applied) {
            combat_.observe_attacker(contact.victim, contact.deployer);
        }
    }
    // One event per (victim, deployer) pair, in first-contact order. The owner
    // pair keeps the historic rear_contact shape.
    std::vector<std::pair<std::uint8_t, std::uint8_t>> pairs;
    for (const auto& contact : rear_update.contacts) {
        const auto key = std::make_pair(contact.victim, contact.deployer);
        if (std::find(pairs.begin(), pairs.end(), key) == pairs.end()) pairs.push_back(key);
    }
    for (const auto& [victim, deployer] : pairs) {
        std::uint32_t hits = 0U;
        std::uint32_t blocked = 0U;
        for (const auto& contact : rear_update.contacts) {
            if (contact.victim != victim || contact.deployer != deployer) continue;
            if (contact.damage_applied) ++hits;
            if (contact.blocked) ++blocked;
        }
        const auto& deployer_spec = at(deployer).spec;
        if (victim == deployer) {
            CombatEvent event{CombatEventKind::rear_contact, victim, deployer_spec.rear_weapon_id};
            event.count = hits;
            event.blocked = blocked;
            record.events.push_back(event);
        } else {
            CombatEvent event{CombatEventKind::rear_contact_other, victim, deployer_spec.rear_weapon_id};
            event.source = deployer;
            event.count = hits;
            event.blocked = blocked;
            record.events.push_back(event);
        }
    }
    for (std::size_t k = 0; k < rear_update.cluster_expirations.size(); ++k) {
        manager.spawn_cluster(
            rear_update.cluster_expirations[k], rear_update.cluster_deployers[k]);
    }
    // Cluster fragments come from rear ID 4 (FunRearMineWorld definition 4).
    for (const auto& p : participants_) {
        std::uint32_t expired = 0U;
        for (const auto deployer : rear_update.cluster_deployers) expired += deployer == p.spec.id;
        if (expired == 0U) continue;
        CombatEvent event{CombatEventKind::cluster_expired, p.spec.id, 4};
        event.count = expired;
        record.events.push_back(event);
    }

    update_objective(true);

    // 5. Destruction and attribution (FunVehicleLifecycle::post_step, then the
    //    coordinator's destroyed pass). The finish lock is the only guard, as in
    //    the QA fixture.
    for (auto& p : participants_) {
        const bool was_active = p.car.car_active;
        p.lifecycle.post_step(p.car, &p.equipment.special_remaining);
        if (was_active && !p.car.car_active) {
            // FUN_004201b0 destroyed pass (0x420528..0x42059d): the burst draws on the
            // shared cosmetic LCG, then the slot 14/24 explosion world effect.
            auto& rng = cosmetic_rng_ ? *cosmetic_rng_ : local_cosmetic_rng_;
            const auto anchor = p.render_anchor ? *p.render_anchor : fun_render_anchor(p.car, p.params);
            spawn_fun_destruction(rng, tick_,
                                  FunDestructionPose{anchor[0], anchor[1], anchor[2],
                                                     p.car.vel_x, p.car.vel_y, p.car.vel_z,
                                                     static_cast<std::uint8_t>(p.car.current_layer)},
                                  impact_effects_, cosmetic_observer_);
            const auto source_index = combat_.source(p.spec.id);
            const bool eligible = !p.car.finish_lock;
            combat_.finalize_destruction(p.spec.id, p.car, session_, eligible);
            CombatEvent event{CombatEventKind::destroyed, p.spec.id};
            if (source_index) event.source = static_cast<std::uint8_t>(*source_index);
            event.credited = eligible && source_index.has_value();
            record.events.push_back(event);
        }
        if (session_.finished()) p.car.finish_lock = true;
    }
    // 0x420714 runs after the destruction pass for the entire grid.
    // 0x40b4c8 suppresses skid emission from newly destroyed cars.
    for (auto& p : participants_) {
        if (observer) observer(context, FunVehiclePhase::finalize, p.spec.id, p.car);
        p.low_health.tick(p.car.current_health, p.car.car_active, cosmetic_rng_,
                          static_cast<std::uint8_t>(p.car.current_layer), cosmetic_observer_);
    }

    if (gameplay_ && collected.total())
        pickups_->replace(car_positions(), collected, gameplay_->state(), pickup_observer_);

    // 6. Mode session tick, then end-of-tick observations.
    update_objective(false);
    session_.tick();
    // Preserve the v1 grouped reporting API without reordering the manager.
    for (auto& p : participants_) p.owned_shots.clear();
    for (const auto& shot : manager.shots()) at(shot.owner).owned_shots.push_back(shot);
    for (const auto& p : participants_) {
        record.participants.push_back(sample_participant(p.spec.id, p.car, p.equipment));
        const auto& shots = p.owned_shots;
        for (std::size_t i = 0; i < shots.size(); ++i)
            record.projectiles.push_back(sample_projectile(i, shots[i]));
    }

    // Render anchors of this tick's end pose, read by the destroyed pass of the next tick.
    for (auto& p : participants_) p.render_anchor = fun_render_anchor(p.car, p.params);

    // Effect update (FUN_00407950) after every participant's spawns of this tick.
    impact_effects_.step();
    ++tick_;
    last_ = std::move(record);
    if (keep_telemetry_) telemetry_.push_back(last_);
    return last_;
}

void write_combat_record_jsonl(std::ostream& out, const CombatTickRecord& record) {
    const auto saved_precision = out.precision();
    out << "{\"schema\":\"mcr.combat_scenario.v1\",\"tick\":" << record.tick << ",\"participants\":[";
    for (std::size_t i = 0; i < record.participants.size(); ++i) {
        const auto& p = record.participants[i];
        if (i) out << ',';
        out << "{\"id\":" << static_cast<unsigned>(p.id) << ",\"active\":" << (p.active ? "true" : "false")
            << ",\"health\":" << p.health << ",\"max_health\":" << p.max_health
            << ",\"protection\":" << static_cast<unsigned>(p.protection)
            << ",\"emp\":" << p.emp_mask << ",\"respawn_timer\":" << p.respawn_timer << ",\"pos\":";
        write_list(out, {p.position[0], p.position[1], p.position[2]}, true);
        out << ",\"vel\":";
        write_list(out, {p.velocity[0], p.velocity[1], p.velocity[2]}, true);
        out << ",\"forward\":";
        write_list(out, {p.forward[0], p.forward[1]}, true);
        out << ",\"face_id\":" << p.face_id << ",\"contact\":" << static_cast<unsigned>(p.contact_state) << '}';
    }
    out << "],\"shooters\":[";
    for (std::size_t i = 0; i < record.shooters.size(); ++i) {
        const auto& s = record.shooters[i];
        if (i) out << ',';
        out << "{\"id\":" << static_cast<unsigned>(s.participant)
            << ",\"fired\":" << static_cast<unsigned>(s.fired_mask) << ",\"ammo\":[" << s.ammo_remaining[0]
            << ',' << s.ammo_remaining[1] << ',' << s.ammo_remaining[2] << "],\"live_before\":" << s.live_before
            << ",\"spawned\":" << s.spawned << ",\"live_after\":" << s.live_after
            << ",\"expired_vehicle_hit\":" << s.expired_vehicle_hit
            << ",\"expired_unclassified\":" << s.expired_unclassified << '}';
    }
    out << "],\"projectiles\":[";
    for (std::size_t i = 0; i < record.projectiles.size(); ++i) {
        const auto& s = record.projectiles[i];
        if (i) out << ',';
        out << "{\"owner\":" << static_cast<unsigned>(s.owner) << ",\"weapon\":" << s.weapon_id
            << ",\"index\":" << s.pool_index << ",\"pos\":";
        write_list(out, {s.position[0], s.position[1], s.position[2]}, false);
        out << ",\"dir\":";
        write_list(out, {s.direction[0], s.direction[1], s.direction[2]}, false);
        out << ",\"speed\":";
        write_float_f(out, s.speed);
        out << ",\"accel\":";
        write_float_f(out, s.acceleration);
        out << ",\"lifetime\":" << s.lifetime << ",\"layer\":" << static_cast<int>(s.layer)
            << ",\"ground\":";
        write_float_f(out, s.ground_height);
        out << ",\"hit_mask\":" << static_cast<unsigned>(s.hit_mask)
            << ",\"homing\":" << (s.homing ? "true" : "false")
            << ",\"follows_ground\":" << (s.follows_ground ? "true" : "false") << '}';
    }
    out << "],\"hits\":[";
    for (std::size_t i = 0; i < record.hits.size(); ++i) {
        const auto& h = record.hits[i];
        if (i) out << ',';
        out << "{\"attacker\":" << static_cast<unsigned>(h.attacker)
            << ",\"victim\":" << static_cast<unsigned>(h.victim) << ",\"weapon\":" << h.weapon_id
            << ",\"blocked\":" << (h.blocked ? "true" : "false")
            << ",\"crossed_death\":" << (h.crossed_death_threshold ? "true" : "false")
            << ",\"nominal_damage\":" << h.nominal_damage << ",\"pos\":";
        write_list(out, {h.position[0], h.position[1]}, false);
        out << ",\"victim_pos\":";
        write_list(out, {h.victim_position[0], h.victim_position[1]}, true);
        out << ",\"victim_health\":" << h.victim_health_after
            << ",\"victim_protection\":" << static_cast<unsigned>(h.victim_protection_after) << '}';
    }
    out << "],\"events\":[";
    for (std::size_t i = 0; i < record.events.size(); ++i) {
        const auto& e = record.events[i];
        if (i) out << ',';
        out << "{\"kind\":\"" << event_kind_name(e.kind) << "\",\"participant\":"
            << static_cast<unsigned>(e.participant) << ",\"weapon\":" << e.weapon_id << ",\"source\":";
        if (e.source) out << static_cast<unsigned>(*e.source);
        else out << "null";
        out << ",\"credited\":" << (e.credited ? "true" : "false") << ",\"count\":" << e.count
            << ",\"blocked\":" << e.blocked << '}';
    }
    out << "]}\n";
    out.precision(saved_precision);
}

void CombatScenario::write_telemetry_jsonl(std::ostream& out) const {
    for (const auto& record : telemetry_) write_combat_record_jsonl(out, record);
}

} // namespace mcr::simulation
