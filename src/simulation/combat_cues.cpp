#include "mcr/simulation/combat_cues.hpp"

#include "mcr/audio/original_volume.hpp"
#include "mcr/simulation/fun_gameplay_rng.hpp"
#include "mcr/simulation/vehicle_collision.hpp"

namespace mcr::simulation {
namespace {

void append(CombatCueLog* log, audio::CombatCue cue, std::int32_t weapon_id, std::uint64_t tick,
            bool has_position, std::array<float, 2U> position, std::uint8_t owner = 0U) noexcept {
    if (!log) return;
    CombatCueEvent event{cue, weapon_id, tick, has_position, position};
    event.source_participant = owner;
    log->push(event);
}

} // namespace

bool CombatCueLog::push(const CombatCueEvent& event) noexcept {
    if (count_ >= capacity) {
        ++dropped_;
        return false;
    }
    events_[count_++] = event;
    return true;
}

void CombatCueLog::clear() noexcept {
    count_ = 0U;
    dropped_ = 0U;
}

void emit_rear_cues(CombatCueLog* log, const FunRearMineWorld::Update& update,
                    std::optional<std::int32_t> created_definition,
                    std::array<float, 2U> car_position, std::uint64_t tick) noexcept {
    if (!log) return;
    if (update.mine_created && created_definition) {
        // Same selection as the drive loop: definitions 0 and >= 3 use the mine
        // drop, 1 the oil drop and 2 the glue drop.
        const auto definition = *created_definition;
        const auto cue = (definition == 0 || definition >= 3) ? audio::CombatCue::rear_drop_mine
                       : definition == 1                       ? audio::CombatCue::rear_drop_oil
                                                               : audio::CombatCue::rear_drop_glue;
        append(log, cue, definition, tick, true, car_position);
    }
    if (update.ordered_contact_pass) {
        for (const auto& contact : update.ordered_contact_cues) {
            using Kind = FunRearMineWorld::ContactCueKind;
            const auto cue = contact.kind == Kind::armor ? audio::CombatCue::armor_pickup
                : contact.kind == Kind::event_zero ? audio::CombatCue::versus_pickup
                : contact.kind == Kind::ammo ? audio::CombatCue::ammo_pickup
                : contact.kind == Kind::shield ? audio::CombatCue::shield_block
                : contact.kind == Kind::impact ? audio::CombatCue::rear_explode
                : contact.kind == Kind::oil ? audio::CombatCue::rear_contact_oil
                : contact.kind == Kind::flag ? audio::CombatCue::flag_pickup
                                           : audio::CombatCue::rear_contact_glue;
            append(log, cue, -1, tick, contact.has_position, contact.position);
        }
    } else {
        for (const auto& position : update.shield_positions)
            append(log, audio::CombatCue::shield_block, -1, tick, true, position);
        for (const auto& position : update.impact_positions)
            append(log, audio::CombatCue::rear_explode, -1, tick, true, position);
        for (const auto& position : update.cluster_expirations)
            append(log, audio::CombatCue::rear_explode, -1, tick, true, {position[0], position[1]});
        for (const auto& position : update.oil_contact_positions)
            append(log, audio::CombatCue::rear_contact_oil, -1, tick, true, position);
        for (const auto& position : update.glue_contact_positions)
            append(log, audio::CombatCue::rear_contact_glue, -1, tick, true, position);
    }
    if (update.ordered_contact_pass)
        for (const auto& position : update.cluster_expirations)
            append(log, audio::CombatCue::rear_explode, -1, tick, true, {position[0], position[1]});
}

void emit_projectile_hit_cues(CombatCueLog* log,
                              std::span<const FunFrontProjectileWorld::Hit> hits,
                              std::uint64_t tick) noexcept {
    if (!log) return;
    for (const auto& hit : hits) {
        // The vehicle-hit impact (FUN_00412650) is reached for accepted hits only.
        if (hit.blocked) continue;
        if (hit.weapon_id == 9) {
            append(log, audio::CombatCue::rear_explode, hit.weapon_id, tick, true, hit.position);
        } else if (hit.weapon_id >= 0 && hit.weapon_id <= 8) {
            // Weapon 0 is emitted too; its impact key is not wired (several variants).
            append(log, audio::CombatCue::front_impact, hit.weapon_id, tick, true, hit.position);
        }
    }
}

void emit_ordered_projectile_cues(CombatCueLog* log,
                                  std::span<const FunProjectileCueRequest> requests,
                                  std::uint64_t tick, bool include_hits) noexcept {
    if (!log) return;
    for (const auto& request : requests) {
        if (request.kind == FunProjectileCueKind::shield) {
            if (include_hits) append(log, audio::CombatCue::shield_block, request.weapon_id,
                                     tick, true, request.position, request.owner);
            continue;
        }
        if (request.kind == FunProjectileCueKind::vehicle) {
            if (!include_hits || request.blocked) continue;
            const auto cue = request.weapon_id == 9 ? audio::CombatCue::rear_explode
                                                     : audio::CombatCue::front_impact;
            if (request.weapon_id >= 0 && request.weapon_id <= 9)
                append(log, cue, request.weapon_id, tick, true, request.position, request.owner);
            continue;
        }
        CombatCueEvent event;
        event.cue = audio::CombatCue::terrain_impact;
        event.weapon_id = request.weapon_id;
        event.tick = tick;
        event.has_position = true;
        event.position = request.position;
        event.source_participant = request.owner;
        event.terrain_reason = request.kind == FunProjectileCueKind::ground ? audio::TerrainExpiry::ground
            : request.kind == FunProjectileCueKind::edge ? audio::TerrainExpiry::edge
                                                        : audio::TerrainExpiry::lifetime;
        log->push(event);
    }
}

void resolve_projectile_cue_sounds(CombatCueLog& log, std::uint32_t& rng,
                                   FunCosmeticObserver observer) noexcept {
    for (auto& event : log.mutable_events()) {
        const bool terrain = event.cue == audio::CombatCue::terrain_impact;
        const bool vehicle = event.cue == audio::CombatCue::front_impact ||
                             (event.cue == audio::CombatCue::rear_explode && event.weapon_id == 9);
        if (!terrain && !vehicle) continue;
        if (terrain && event.terrain_reason == audio::TerrainExpiry::lifetime && event.weapon_id != 6)
            continue;
        if (!(terrain ? audio::find_terrain_impact(event.weapon_id)
                      : audio::find_front_impact(event.weapon_id))) continue;
        const auto before = rng;
        const auto draw = next_fun_cosmetic_random(rng);
        observer.observe(terrain ? FunCosmeticDraw::projectile_terrain : FunCosmeticDraw::projectile_vehicle,
                         before, rng);
        event.resolved_sound = audio::projectile_impact_sound_for_draw(event.weapon_id, terrain, draw);
    }
}

void emit_terrain_expiry_cues(CombatCueLog* log,
                              std::span<const FunProjectileExpiryEvent> expired,
                              std::uint64_t tick) noexcept {
    if (!log) return;
    const auto terrain = [&](const FunProjectileExpiryEvent& shot, audio::TerrainExpiry reason) {
        CombatCueEvent event;
        event.cue = audio::CombatCue::terrain_impact;
        event.weapon_id = shot.weapon_id;
        event.tick = tick;
        event.has_position = true;
        event.position = {shot.position.x, shot.position.y};
        event.terrain_reason = reason;
        log->push(event);
    };
    for (const auto& shot : expired) {
        if (shot.reason == FunProjectileExpiry::ground)
            terrain(shot, audio::TerrainExpiry::ground);
        else if (shot.reason == FunProjectileExpiry::edge)
            terrain(shot, audio::TerrainExpiry::edge);
    }
    for (const auto& shot : expired)
        if (shot.weapon_id == 6) terrain(shot, audio::TerrainExpiry::lifetime);
}

void emit_refill_cues(CombatCueLog* log, std::span<const FunInitialPickup> collected,
                      std::span<const FunRefillPlacement> spawned,
                      std::uint64_t tick) noexcept {
    if (!log) return;
    for (const auto& pickup : collected) {
        const auto cue = pickup.definition == 9U ? audio::CombatCue::armor_pickup
                                                 : audio::CombatCue::ammo_pickup;
        append(log, cue, -1, tick, true, {pickup.placement.position.x, pickup.placement.position.y});
    }
    for (const auto& pickup : spawned)
        append(log, audio::CombatCue::pickup_spawn, -1, tick, true,
               {static_cast<float>(pickup.position.x), static_cast<float>(pickup.position.y)});
}

void emit_front_fire_cues(CombatCueLog* log, const std::array<FunRefillSlot, 3U>& before,
                          const std::array<FunRefillSlot, 3U>& after,
                          const std::array<std::int32_t, 3U>& weapon_ids,
                          std::uint64_t tick) noexcept {
    if (!log) return;
    for (std::size_t slot = 0; slot < before.size(); ++slot) {
        if (weapon_ids[slot] < 0 || after[slot].remaining >= before[slot].remaining) continue;
        const auto shots = before[slot].remaining - after[slot].remaining;
        for (std::uint32_t i = 0; i < shots; ++i)
            append(log, audio::CombatCue::front_fire, weapon_ids[slot], tick, false, {});
    }
}

void emit_single_cue(CombatCueLog* log, audio::CombatCue cue, std::uint64_t tick,
                     std::optional<std::array<float, 2U>> position) noexcept {
    if (!log) return;
    append(log, cue, -1, tick, position.has_value(), position.value_or(std::array<float, 2U>{}));
}

void emit_collision_spark_cue(CombatCueLog* log, std::uint64_t tick,
                              std::array<float, 2U> position, std::int32_t intensity) noexcept {
    if (!log) return;
    CombatCueEvent event{audio::CombatCue::collision_barrier, -1, tick, true, position};
    event.volume = original_spark_volume_byte(intensity);
    log->push(event);
}

std::optional<float> collision_spark_gain(const CombatCueEvent& event, unsigned master) noexcept {
    if (event.cue != audio::CombatCue::collision_barrier || !event.volume) return std::nullopt;
    return audio::original_race_voice_gain(*event.volume, master, event.has_position);
}

std::optional<audio::SoundId> sound_for_cue_event(const CombatCueEvent& event) noexcept {
    if (event.resolved_sound) return event.resolved_sound;
    if (event.cue == audio::CombatCue::terrain_impact)
        return audio::terrain_impact_sound_for_expiry(event.terrain_reason, event.weapon_id);
    return audio::wired_sound_for(event.cue, event.weapon_id);
}

void emit_segment_tracked_cue(CombatCueLog* log, std::uint64_t tick,
                              std::array<float, 2U> position, std::int32_t index,
                              std::int32_t count) noexcept {
    if (!log || count <= 1 || index >= count - 1) return;
    CombatCueEvent event{audio::CombatCue::segment_362, -1, tick, true, position};
    event.volume = audio::segment_tracked_volume_byte(index, count);
    log->push(event);
}

void route_cue_events_with_volume(std::span<const CombatCueEvent> events,
                                  const CueVolumePlayFn& play) {
    if (!play) return;
    for (const auto& event : events) {
        const auto id = sound_for_cue_event(event);
        if (!id) continue;
        play(*id, event.tick,
             event.has_position ? std::optional<std::array<float, 2U>>(event.position)
                                : std::nullopt,
             event.volume);
    }
}

void route_cue_events(std::span<const CombatCueEvent> events, const CuePlayFn& play) {
    if (!play) return;
    route_cue_events_with_volume(events, [&play](audio::SoundId id, std::uint64_t tick,
                                                 std::optional<std::array<float, 2U>> position,
                                                 std::optional<std::uint8_t>) {
        play(id, tick, position);
    });
}

} // namespace mcr::simulation
