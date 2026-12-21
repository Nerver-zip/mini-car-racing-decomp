#include "fun.hpp"

#include "mcr/simulation/combat_cues.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/fun_refill.hpp"

#include <array>
#include <cstdlib>
#include <iomanip>
#include <iostream>

namespace mcr::app::drive {

namespace {

// Restores stream flags and precision on scope exit. The QA traces use
// std::setprecision(17); without this guard that format sticks to std::cout.
class StreamFormatGuard {
  public:
    explicit StreamFormatGuard(std::ostream &stream)
        : stream_(stream), flags_(stream.flags()), precision_(stream.precision()) {}
    ~StreamFormatGuard() {
        stream_.flags(flags_);
        stream_.precision(precision_);
    }
    StreamFormatGuard(const StreamFormatGuard &) = delete;
    StreamFormatGuard &operator=(const StreamFormatGuard &) = delete;

  private:
    std::ostream &stream_;
    std::ios_base::fmtflags flags_;
    std::streamsize precision_;
};

} // namespace

void FunRace::apply_extra() {
    if (equipment) {
        // The QA traces below use std::setprecision(17); restore std::cout at block end.
        const StreamFormatGuard format_guard(std::cout);
        bool held = race.controls.extra ||
                    (race.gamepad_commands[0].active_actions &
                     gamepad_action_bit(GamepadAction::extra)) != 0U;
        if (!race.script.inputs.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr) {
            const unsigned mask = race.script.current_mask();
            held = (mask & 0x400U) != 0U;
        }
        if (session->finished()) held = false;
        const bool pressed = extra_sampler.step(session->ticks(), held, race.state.emp.mask != 0U);
        const bool jumpjet = simulation::activate_fun_jumpjet(
            race.state, *equipment, qa_prepared_nitro ? 1 : race.options.fun_extra_id, pressed);
        const bool nitro = simulation::activate_fun_nitro(
            race.state, *equipment, qa_prepared_nitro ? 1 : race.options.fun_extra_id, pressed);
        if (jumpjet && race.callbacks.on_fun_jumpjet) race.callbacks.on_fun_jumpjet(race.state);
        if (nitro && log_telemetry)
            std::cout << "fun_qa_nitro tick=" << session->ticks()
                      << " ammo=" << equipment->extra_remaining
                      << " timer=" << race.state.booster_timer << std::endl;
        if (qa_prepared_nitro && log_telemetry &&
            (session->ticks() == 402U || session->ticks() == 403U || session->ticks() == 408U ||
             session->ticks() == 414U || session->ticks() == 420U || session->ticks() == 438U ||
             session->ticks() == 462U || session->ticks() == 498U || session->ticks() == 548U ||
             session->ticks() == 570U || (session->ticks() >= 571U && session->ticks() <= 580U) ||
             session->ticks() == 590U || session->ticks() == 599U || session->ticks() == 600U))
            std::cout << "fun_qa_nitro_motion tick=" << session->ticks()
                      << " x=" << std::setprecision(17) << race.state.pos_x
                      << " y=" << race.state.pos_y << " vx=" << race.state.vel_x
                      << " vy=" << race.state.vel_y << " timer=" << race.state.booster_timer
                      << " ammo=" << equipment->extra_remaining
                      << " grip=" << static_cast<unsigned>(race.state.grip_state)
                      << " slip=" << race.state.slip_ratio << " lat=" << race.state.lat_accel
                      << " maxlat=" << race.context.parameters.max_lat_accel << std::endl;
        if (jumpjet && log_telemetry)
            std::cout << "fun_qa_jumpjet tick=" << session->ticks()
                      << " ammo=" << equipment->extra_remaining
                      << " vel_z=" << std::setprecision(17) << race.state.vel_z << std::endl;
        if (log_telemetry && std::getenv("MCR_QA_FUN_UPGRADED_MOTION_TRACE") &&
            (session->ticks() == 498U || session->ticks() == 500U || session->ticks() == 503U ||
             session->ticks() == 504U || session->ticks() == 505U || session->ticks() == 510U ||
             session->ticks() == 516U || session->ticks() == 522U || session->ticks() == 540U ||
             session->ticks() == 560U || session->ticks() == 580U || session->ticks() == 600U ||
             session->ticks() == 650U || session->ticks() == 680U))
            std::cout << "fun_qa_upgraded_motion tick=" << session->ticks()
                      << " x=" << std::setprecision(17) << race.state.pos_x
                      << " y=" << race.state.pos_y << " z=" << race.state.pos_z
                      << " vx=" << race.state.vel_x << " vy=" << race.state.vel_y
                      << " vz=" << race.state.vel_z << " pitch=" << race.state.pitch
                      << " air=" << static_cast<unsigned>(race.state.airborne_flag)
                      << " ammo=" << equipment->extra_remaining << std::endl;
        if (log_telemetry && std::getenv("MCR_QA_FUN_JUMPJET_TRACE") &&
            (session->ticks() == 403U || session->ticks() == 408U || session->ticks() == 420U ||
             session->ticks() == 438U))
            std::cout << "fun_qa_jumpjet_motion tick=" << session->ticks()
                      << " z=" << std::setprecision(17) << race.state.pos_z
                      << " vel_z=" << race.state.vel_z << std::endl;
    }
}

void FunRace::step_rear(simulation::FunRearMineWorld::Update &rear_update) {
    if (rear_mines && equipment) {
        if (std::getenv("MCR_QA_FUN_REAR_CONTACT") && !rear_mines->mines().empty() &&
            (session->ticks() == 425U || session->ticks() == 440U)) {
            const auto &mine = rear_mines->mines().front();
            // On world 43, moving +X from the starting mine leaves the
            // drivable mesh and destroys the car before its return.
            race.state.pos_x =
                static_cast<double>(mine.x) + (session->ticks() == 425U ? -0.2 : 0.0);
            race.state.pos_y = mine.y;
            race.state.pos_z = mine.z;
            race.state.wheel_positions_valid = false;
        }
        bool held = race.controls.rear ||
                    (race.gamepad_commands[0].active_actions &
                     gamepad_action_bit(GamepadAction::rear_weapon)) != 0U;
        if (!race.script.inputs.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr) {
            const unsigned mask = race.script.current_mask();
            held = (mask & 0x200U) != 0U;
        }
        if (session->finished()) held = false;
        const bool pressed = rear_sampler.step(session->ticks(), held, race.state.emp.mask != 0U);
        if (pressed && race.state.car_active && !session->finished() && race.state.emp.mask == 0U &&
            race.options.fun_rear_weapon_id >= 0 && equipment->rear_remaining <= 0 &&
            race.callbacks.on_fun_empty_weapon) {
            race.callbacks.on_fun_empty_weapon(race.state);
        }
        // Deploy before the projectile update; the object contact
        // and expiry pass runs after it.
        rear_update = rear_mines->deploy(race.state, *equipment, kLocalParticipant,
                                         race.options.fun_rear_weapon_id, pressed);
        if (extra_front) {
            // Hosted controls lock with the owner's after the finish.
            extra_front->set_inputs_enabled(!session->finished());
            extra_front->deploy_rear(*rear_mines, rear_update);
        }
    }
}

void FunRace::step_front() {
    if (front && equipment) {
        auto held = race.controls.front;
        for (std::size_t i = 0U; i < held.size(); ++i) {
            const auto action = static_cast<GamepadAction>(
                static_cast<unsigned>(GamepadAction::front_weapon_1) + static_cast<unsigned>(i));
            held[i] = held[i] ||
                      (race.gamepad_commands[0].active_actions & gamepad_action_bit(action)) != 0U;
        }
        if (!race.script.inputs.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr) {
            const unsigned mask = race.script.current_mask();
            for (std::size_t i = 0; i < held.size(); ++i) held[i] = (mask & (0x40U << i)) != 0U;
        } else {
            held = front->trigger().sample(session->ticks(), held);
        }
        auto pressed = front->trigger().advance(held);
        if (session->finished()) {
            held.fill(false);
            pressed.fill(false);
        }
        // QA-only prepared self-hit after a purchased Laser shot.
        if (std::getenv("MCR_QA_FUN_SHIELD_HIT") && session->ticks() == 416U &&
            !front->world().shots().empty()) {
            const auto shot = front->world().shots().front().motion.position;
            race.state.pos_x = static_cast<double>(shot.x) + 0.03;
            race.state.pos_y = static_cast<double>(shot.y) + 0.06;
        }
        if (std::getenv("MCR_QA_FUN_CLUSTER_HIT") && session->ticks() == 630U &&
            !front->world().shots().empty() && front->world().shots()[0].weapon_id == 9 &&
            front->world().shots()[0].owner_immunity == 0U) {
            const auto shot = front->world().shots()[0].motion.position;
            race.state.pos_x = static_cast<double>(shot.x) + 0.06;
            race.state.pos_y = shot.y;
        }
        const auto prior_front = equipment->front;
        if (race.state.car_active && !session->finished() && race.state.emp.mask == 0U &&
            race.callbacks.on_fun_empty_weapon) {
            for (std::size_t i = 0; i < pressed.size(); ++i) {
                if (pressed[i] && race.options.fun_front_weapon_ids[i] >= 0 &&
                    equipment->front[i].remaining <= 0) {
                    race.callbacks.on_fun_empty_weapon(race.state);
                }
            }
        }
        // All drivers launch before the shared manager visits slot zero.
        std::vector<simulation::FunFrontProjectileWorld::Target> local_shot_targets;
        if (qa_participants) {
            const auto fixtures = qa_participants->targets();
            local_shot_targets.insert(local_shot_targets.end(), fixtures.begin(), fixtures.end());
        }
        if (extra_front) extra_front->append_targets(local_shot_targets);
        auto &manager = front->world();
        manager.launch_into(manager, race.state, race.options.fun_model_half_extent, *equipment,
                            held, pressed, &race.smoke_pool);
        std::vector<std::array<simulation::FunRefillSlot, 3U>> hosted_front_before;
        if (extra_front) {
            extra_front->set_inputs_enabled(!session->finished());
            if (local_fire_index)
                extra_front->set_live_fire(*local_fire_index, race.controls.local);
            if (race.callbacks.on_fun_combat_cues) {
                hosted_front_before.reserve(extra_front->size());
                for (std::size_t i = 0; i < extra_front->size(); ++i)
                    hosted_front_before.push_back(extra_front->equipment(i).front);
            }
            extra_front->launch_into(manager, &race.smoke_pool);
        }
        manager.advance(race.state, race.context.parameters, *equipment, local_shot_targets,
                        &race.smoke_pool);
        if (log_telemetry && prior_front[0].remaining != equipment->front[0].remaining)
            std::cout << "fun_qa_fire tick=" << session->ticks()
                      << " ammo=" << equipment->front[0].remaining
                      << " projectiles=" << front->world().shots().size() << std::endl;
        if (log_telemetry)
            for (const auto &event : front->world().expired())
                std::cout << "fun_qa_expired tick=" << session->ticks() << " slot=" << event.slot
                          << " weapon=" << event.weapon_id
                          << " reason=" << static_cast<int>(event.reason)
                          << " position=" << event.position.x << ',' << event.position.y << ','
                          << event.position.z << std::endl;
        if (race.callbacks.on_fun_combat_cues) {
            // Read-only: one fire cue per unit of front ammunition removed this tick.
            simulation::CombatCueLog fire_cues;
            simulation::emit_front_fire_cues(&fire_cues, prior_front, equipment->front,
                                             race.options.fun_front_weapon_ids, session->ticks());
            if (!fire_cues.events().empty()) race.callbacks.on_fun_combat_cues(fire_cues.events());
        }
        if (extra_front && race.callbacks.on_fun_combat_cues) {
            for (std::size_t i = 0; i < extra_front->size(); ++i) {
                simulation::CombatCueLog fire_cues;
                simulation::emit_front_fire_cues(
                    &fire_cues, hosted_front_before[i], extra_front->equipment(i).front,
                    extra_front->spec(i).front_weapon_ids, session->ticks());
                for (auto &cue : fire_cues.mutable_events())
                    cue.source_participant = extra_front->spec(i).id;
                if (!fire_cues.events().empty())
                    race.callbacks.on_fun_combat_cues(fire_cues.events());
            }
        }
        combat->observe(front->world().hits());
        race.laser_impacts.add(front->world().hits());
        race.emp_impacts.add(front->world().hits());
        race.projectile_impacts.add(front->world().hits());
        race.projectile_impacts.add_terrain(front->world().expired());
        if (log_telemetry && qa_participants)
            for (const auto &hit : front->world().hits())
                if (hit.victim > 0U)
                    std::cout << "fun_qa_participant_hit tick=" << session->ticks()
                              << " victim=" << static_cast<unsigned>(hit.victim)
                              << " weapon=" << hit.weapon_id << " blocked=" << hit.blocked
                              << std::endl;
        if (log_telemetry && !front->world().hits().empty())
            for (const auto &hit : front->world().hits())
                if (hit.weapon_id == 9)
                    std::cout << "fun_qa_cluster_hit tick=" << session->ticks()
                              << " health=" << race.state.current_health
                              << " blocked=" << hit.blocked << std::endl;
        if (race.callbacks.on_fun_projectile_hits || race.callbacks.on_extra_front_hits) {
            if (!extra_front) {
                if (race.callbacks.on_fun_projectile_hits)
                    race.callbacks.on_fun_projectile_hits(manager.hits());
            } else {
                // Preserve the owner-scoped observer API. Attribution, effects
                // and audio above/below consume the global sequence directly.
                std::vector<simulation::FunFrontProjectileWorld::Hit> hits;
                const auto select = [&](std::uint8_t id) {
                    hits.clear();
                    for (const auto &hit : manager.hits())
                        if (hit.attacker == id) hits.push_back(hit);
                };
                if (race.callbacks.on_fun_projectile_hits) {
                    select(kLocalParticipant);
                    race.callbacks.on_fun_projectile_hits(hits);
                }
                if (race.callbacks.on_extra_front_hits)
                    for (std::size_t i = 0; i < extra_front->size(); ++i) {
                        select(extra_front->spec(i).id);
                        if (!hits.empty()) race.callbacks.on_extra_front_hits(i, hits);
                    }
            }
        }
        {
            simulation::CombatCueLog projectile_cues;
            simulation::emit_ordered_projectile_cues(
                &projectile_cues, front->world().cue_requests(), session->ticks());
            simulation::resolve_projectile_cue_sounds(projectile_cues, race.cosmetic_rng.state());
            if (race.callbacks.on_fun_combat_cues && !projectile_cues.events().empty())
                race.callbacks.on_fun_combat_cues(projectile_cues.events());
        }
    }
}

} // namespace mcr::app::drive
