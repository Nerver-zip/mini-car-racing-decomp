#include "fun.hpp"

#include "mcr/audio/combat_cues.hpp"
#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill_world.hpp"
#include "mcr/simulation/fun_vehicle_collision_pass.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>

namespace mcr::app::drive {

bool FunRace::before_step() {
    bool run_physics = true;
    // Pool evictions from the previous tick decide which static course objects still act.
    if (session) course_objects.apply(race.context.collision_world, object_clock);
    if (lifecycle) {
        const bool was_active = race.state.car_active;
        run_physics = lifecycle->pre_step(race.state);
        if (!was_active && race.state.car_active) {
            combat->clear(kLocalParticipant);
        }
    }
    if (qa_participants) {
        const auto respawned = qa_participants->pre_step(*combat);
        if (respawned > 0U && log_telemetry)
            std::cout << "fun_qa_participant_respawn tick=" << session->ticks()
                      << " count=" << respawned << std::endl;
    }
    if (extra_front) extra_front->pre_step(*combat);
    return run_physics;
}

// Preserve coordinator order, especially the shared RNG and the relative
// order of pickup contact, damage attribution, destruction and scoring.
void FunRace::step(const simulation::OriginalVehicleInput &input, bool run_physics) {
    step_vehicles(input, run_physics);
    simulation::FunRearMineWorld::Update rear_update{};
    apply_extra();
    combat->observe_vehicle_self_damage(kLocalParticipant, race.state);
    step_rear(rear_update);
    step_front();
    const auto collected_pickups = resolve_pickups(rear_update);
    update_lifecycle();
    finish_tick(collected_pickups);
}

void FunRace::step_vehicles(const simulation::OriginalVehicleInput &input, bool run_physics) {
    vehicle_updates.clear();
    const auto body = race.options.fun_local_collision.value_or(simulation::FunCollisionInputs{});
    vehicle_updates.push_back(
        {{kLocalParticipant, &race.state, equipment ? &*equipment : nullptr, body},
         race.context.parameters,
         input,
         run_physics ? simulation::FunMotion::drive : simulation::FunMotion::inactive,
         &race.skidmarks,
         &race.smoke_pool,
         true});
    if (qa_participants) qa_participants->append_vehicle_updates(vehicle_updates, body);
    if (extra_front) {
        extra_front->set_inputs_enabled(!session->finished());
        extra_front->append_vehicle_updates(vehicle_updates);
    }
    const auto collisions =
        simulation::step_fun_vehicles(race.context.collision_world, vehicle_updates,
                                      race.options.fun_vehicle_collisions, *combat);
    if (qa_participants) qa_participants->refresh_targets();
    if (race.options.fun_vehicle_collisions) {
        if (race.callbacks.on_fun_combat_cues && !collisions.cues.empty()) {
            // One collision_barrier cue per pair with a positive max impulse
            // (the enqueue at FUN_0040d9b0 0x40e43e, key 368). The intensity
            // travels as the SetVolume byte of FUN_00443fc0 (0x40e46c).
            simulation::CombatCueLog spark_cues;
            for (const auto &cue : collisions.cues) {
                if (cue.kind == simulation::FunVehicleCollisionCue::Kind::shield)
                    simulation::emit_single_cue(&spark_cues, audio::CombatCue::shield_block,
                                                session->ticks(), cue.position);
                else
                    simulation::emit_collision_spark_cue(&spark_cues, session->ticks(),
                                                         cue.position, cue.intensity);
            }
            race.callbacks.on_fun_combat_cues(spark_cues.events());
        }
        if (log_telemetry)
            for (const auto &damage : collisions.damage)
                std::cout << "fun_qa_vehicle_collision tick=" << session->ticks()
                          << " victim=" << static_cast<unsigned>(damage.victim)
                          << " source=" << static_cast<unsigned>(damage.source)
                          << " amount=" << damage.amount << " blocked=" << (damage.blocked ? 1 : 0)
                          << std::endl;
    }
}

simulation::FunRefillWorld::Collected
FunRace::resolve_pickups(simulation::FunRearMineWorld::Update &rear_update) {
    simulation::FunRefillWorld::Collected collected_pickups{};
    const bool qa_repair = std::getenv("MCR_QA_FUN_REPAIR_FIXTURE") && session->ticks() == 499U;
    const bool qa_ammo = std::getenv("MCR_QA_FUN_AMMO_PICKUP_FIXTURE") && session->ticks() == 499U;
    const bool qa_extra_ammo =
        std::getenv("MCR_QA_FUN_EXTRA_AMMO_PICKUP_FIXTURE") && session->ticks() == 650U;
    if (refill && equipment) {
        if (qa_repair || qa_ammo || qa_extra_ammo) {
            const auto &objects = refill->objects();
            const auto item =
                std::find_if(objects.begin(), objects.end(), [qa_repair](const auto &obj) {
                    return obj.definition == (qa_repair ? 9U : 10U);
                });
            if (item != objects.end()) {
                const auto &p = item->placement.position;
                race.state.pos_x = p.x;
                race.state.pos_y = p.y;
                race.state.pos_z = p.z;
                race.state.wheel_positions_valid = false;
                if (qa_repair) {
                    race.state.current_health = 20;
                    std::cout << "fun_qa_repair_prepared before=20" << std::endl;
                } else if (qa_extra_ammo) {
                    std::cout << "fun_qa_extra_ammo_contact before=" << equipment->extra_remaining
                              << " capacity=" << equipment->extra_capacity << std::endl;
                } else {
                    // Keep the purchased loadout and the ammo
                    // produced by firing intact. The smoke fixture
                    // prepares contact only; it must prove that
                    // Ammo Up replenishes a real consumed round.
                    const auto &slot = equipment->front[0];
                    std::cout << "fun_qa_ammo_contact before=" << slot.remaining
                              << " capacity=" << slot.factor * slot.multiplier << std::endl;
                }
            }
        }
    }
    // The original projectile manager runs before the object contact and expiry pass.
    if (rear_mines && equipment) {
        std::vector<simulation::RearContactTarget> rear_targets;
        rear_targets.push_back(
            {kLocalParticipant, race.state, race.context.parameters, *equipment});
        if (qa_participants) qa_participants->append_rear_targets(rear_targets);
        if (extra_front) extra_front->append_rear_targets(rear_targets);
        // The ground flag and the static course objects join this pass (stage_update
        // tests the flag only without a pass; the vehicle pre-pass skips course records
        // registered here).
        const auto course_pass_entries = course_objects.pass_entries(
            object_clock, race.context.collision_world.world_half_extent());
        rear_mines->contact_pass(rear_targets, rear_update, refill ? &*refill : nullptr,
                                 refill ? &collected_pickups : nullptr,
                                 race.options.fun_world ? &*race.options.fun_world : nullptr,
                                 session ? &*session : nullptr, course_pass_entries);
        // Attribution: every unblocked rear cause, victim and deployer
        // (the local owner in the solo case, as before).
        for (const auto &contact : rear_update.contacts) {
            if (contact.damage_applied) combat->observe_attacker(contact.victim, contact.deployer);
        }
        // The course-object pass can supply a later self cause (0x40e566).
        for (const auto &target : rear_targets)
            combat->observe_vehicle_self_damage(target.participant, target.car);
        if (log_telemetry && (rear_update.charge_consumed || rear_update.owner_contacts))
            std::cout << "fun_qa_rear tick=" << session->ticks()
                      << " ammo=" << equipment->rear_remaining
                      << " mines=" << rear_mines->mines().size()
                      << " contacts=" << rear_update.owner_contacts
                      << " health=" << race.state.current_health
                      << " recovery=" << race.state.recovery_timer
                      << " glue=" << race.state.glue_active << " emp=" << race.state.emp.mask
                      << std::endl;
        if (race.callbacks.on_fun_rear_mines)
            race.callbacks.on_fun_rear_mines(*rear_mines, rear_update, race.state);
        // Object-pass effects: contact effects (slots 12, 13) and the cluster
        // expiry, then the EMP-mine attachment (slot 18).
        for (const auto &spawn : rear_update.impact_spawns)
            race.projectile_impacts.add_world(spawn.slot, spawn.position, spawn.layer);
        for (const auto &attachment : rear_update.emp_attachments)
            race.emp_impacts.add_mine_start(attachment.victim, attachment.layer);
        for (std::size_t i = 0; i < rear_update.cluster_expirations.size(); ++i) {
            const auto deployer = rear_update.cluster_deployers[i];
            const auto &position = rear_update.cluster_expirations[i];
            if (front) front->world().spawn_cluster(position, deployer);
        }
        if (log_telemetry && front && !rear_update.cluster_expirations.empty())
            std::cout << "fun_qa_cluster tick=" << session->ticks()
                      << " projectiles=" << front->world().shots().size() << std::endl;
    }
    if (front && race.callbacks.on_fun_projectiles)
        race.callbacks.on_fun_projectiles(front->world().shots());
    if (refill && equipment) {
        if (qa_repair && refill->armor_collected())
            std::cout << "fun_qa_repair after=" << race.state.current_health
                      << " max=" << race.state.max_health << std::endl;
        if (qa_ammo && collected_pickups.ammo)
            std::cout << "fun_qa_ammo after=" << equipment->front[0].remaining << std::endl;
        if (qa_extra_ammo && collected_pickups.ammo)
            std::cout << "fun_qa_extra_ammo after=" << equipment->extra_remaining << std::endl;
    }
    if (race.options.fun_world) {
        const auto vehicles = flag_vehicles();
        race.options.fun_world->stage_update(*session, vehicles);
    }
    return collected_pickups;
}

void FunRace::update_lifecycle() {
    // The tick index follows the cue convention below (state.tick is one ahead).
    const std::uint64_t coordinator_tick = race.state.tick ? race.state.tick - 1U : 0U;
    const bool was_active = race.state.car_active;
    lifecycle->post_step(race.state, equipment ? &equipment->special_remaining : nullptr);
    // FUN_004201b0 destroyed pass (0x420528..0x42059d): the burst on the shared
    // cosmetic LCG, then the explosion effect, at the previous tick's anchor.
    simulation::run_fun_destroyed_pass(was_active, race.state, race.context.parameters,
                                       local_render_anchor, coordinator_tick,
                                       &race.cosmetic_rng.state(), &race.projectile_impacts);
    if (was_active && !race.state.car_active) {
        // Prepared original solo destructions before and after green
        // had lap fields -1/0; broader lap guards remain open. A hosted
        // attacker's kill is credited under the finish lock alone, as
        // CombatScenario does for every other participant.
        const auto attacker = combat->source(kLocalParticipant);
        const bool eligible =
            attacker && *attacker != kLocalParticipant
                ? !race.state.finish_lock
                : combat->self_source_eligible(kLocalParticipant, race.state.finish_lock);
        combat->finalize_destruction(kLocalParticipant, race.state, *session, eligible);
        if (race.callbacks.on_fun_combat_cues) {
            // FUN_0040d380 enqueues key 364 with the driver position (MCR-13).
            simulation::CombatCueLog death_cues;
            simulation::emit_single_cue(
                &death_cues, audio::CombatCue::destruction,
                race.state.tick ? race.state.tick - 1U : 0U,
                std::array<float, 2U>{static_cast<float>(race.state.pos_x),
                                      static_cast<float>(race.state.pos_y)});
            race.callbacks.on_fun_combat_cues(death_cues.events());
        }
    }
    if (qa_participants) {
        const auto destroyed =
            qa_participants->post_step(*session, *combat, &race.cosmetic_rng.state(),
                                       coordinator_tick, &race.projectile_impacts);
        if (destroyed && log_telemetry)
            std::cout << "fun_qa_participant_destroyed tick=" << session->ticks()
                      << " owner_score=" << session->score(0)
                      << " combat_0_1=" << session->combat_result(0, 1) << std::endl;
    }
    if (extra_front)
        extra_front->post_step(*session, *combat, &race.cosmetic_rng.state(), coordinator_tick,
                               &race.projectile_impacts);
}

void FunRace::finish_tick(const simulation::FunRefillWorld::Collected &collected_pickups) {
    if (refill && equipment) {
        const auto positions = refill_car_positions();
        const auto spawned_pickups =
            refill->replace(positions, collected_pickups, gameplay_rng.state());
        // A replacement can evict a rear object from the shared pool.
        // Publish its pruned list without replaying the contact cues.
        if (!spawned_pickups.empty() && rear_mines && race.callbacks.on_fun_rear_mines)
            race.callbacks.on_fun_rear_mines(*rear_mines, {}, race.state);
        if (race.callbacks.on_fun_refill)
            race.callbacks.on_fun_refill(*refill, *equipment, collected_pickups, spawned_pickups);
    }
    if (race.options.fun_world) {
        const auto vehicles = flag_vehicles();
        const auto prior_carrier = session->carrier();
        const int prior_score = session->score(0);
        race.options.fun_world->update(*session, vehicles);
        if (race.options.fun_world->allocation_evicted()) {
            if (refill && race.callbacks.on_fun_refill_objects)
                race.callbacks.on_fun_refill_objects(*refill);
            if (rear_mines && race.callbacks.on_fun_rear_mines)
                race.callbacks.on_fun_rear_mines(*rear_mines, {}, race.state);
        }
        // A pass collection already reached the ordered cue list (via on_fun_rear_mines).
        const bool cue_sent_by_pass =
            race.options.fun_world->flag_collected_in_pass() && race.callbacks.on_fun_rear_mines;
        if (race.callbacks.on_fun_combat_cues && race.options.fun_world->flag_collected_by() &&
            !cue_sent_by_pass) {
            // FUN_0040fcd0 kind 23 (0x410083): the flag object is consumed and key 421 is
            // enqueued without a position (MCR-13 round 16).
            simulation::CombatCueLog flag_cues;
            simulation::emit_single_cue(&flag_cues, audio::CombatCue::flag_pickup,
                                        race.state.tick ? race.state.tick - 1U : 0U, std::nullopt);
            race.callbacks.on_fun_combat_cues(flag_cues.events());
        }
        if (qa_fun_objective &&
            (prior_carrier != session->carrier() || prior_score != session->score(0)))
            std::cout << "fun_qa_objective tick=" << session->ticks()
                      << " carrier=" << (session->carrier() ? 1 : 0)
                      << " score=" << session->score(0) << std::endl;
        if (race.callbacks.on_fun_world) race.callbacks.on_fun_world(*race.options.fun_world);
    }
    // Original effect update follows projectile creation in this step.
    race.laser_impacts.step();
    race.emp_impacts.step();
    race.projectile_impacts.step();
    session->tick();
    for (const auto event : session->take_score_events()) {
        if (race.callbacks.on_fun_score_event)
            race.callbacks.on_fun_score_event(event, session->ticks() - 1U);
    }
    if (qa_fun_fatal_flag && session->ticks() >= 370U && session->ticks() <= 371U)
        std::cout << "fun_qa_fatal tick=" << session->ticks()
                  << " active=" << (race.state.car_active ? 1 : 0)
                  << " carrier=" << (session->carrier() ? 1 : 0) << " score=" << session->score(0)
                  << " counter=" << session->keep_counter() << std::endl;
    if (session->finished()) race.state.finish_lock = true;
    if (log_telemetry && session->ticks() % 120U == 0U) log_pose();
    if (race.callbacks.on_fun_session) race.callbacks.on_fun_session(*session);
}

} // namespace mcr::app::drive
