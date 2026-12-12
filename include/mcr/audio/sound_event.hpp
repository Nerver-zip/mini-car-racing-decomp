#pragma once
#include <cstdint>

namespace mcr::audio {
// IDs are the observed DAT resource keys in the original event queue.
enum class SoundId : std::uint16_t {
    countdown = 360,
    green = 361,
    finish = 363,
    destruction = 364,
    skid_loop = 365,
    jumpjet = 366,
    barrier = 368,
    engine_loop = 370,
    segment_tracked = 362, // FUN_0040c9f0 positional tracked record (MCR-13 round 14).
    hazard_loop = 417,     // FUN_0040c150 persistent loop record played by FUN_0040c280.
    nitro_loop = 380,
    laser_fire = 398, // FUN_00411390 fire table entry 4 (ID-4 Laser); logged at 0x4117ab.
    mine_drop = 408,
    mine_explode = 409,
    oil_drop = 410,
    oil = 411,
    glue_drop = 412,
    glue = 413,
    empty_weapon = 414,
    emp_loop = 415,
    shield_block = 416,
    versus_pickup = 418,
    ammo_pickup = 419,
    armor_pickup = 420,
    flag_pickup = 421,     // Capture or Keep flag collected: FUN_0040fcd0 kind 23 branch (0x410083..0x4100f5).
    record_celebration = 422,
    flag_capture = 422,
    pickup_spawn = 423,
    keep_periodic = 424,
};
struct SoundEvent {
    SoundId id{};
    std::uint64_t tick{};
};
} // namespace mcr::audio
