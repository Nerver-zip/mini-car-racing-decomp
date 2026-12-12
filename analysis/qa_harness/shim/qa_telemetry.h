#ifndef MCR_QA_TELEMETRY_H
#define MCR_QA_TELEMETRY_H

#include <stdint.h>

#define QA_TELEM_MAGIC 0x3141514dU /* 'MQA1' little-endian */
#define QA_TELEM_VERSION 2U

#define QA_FLAG_COUNTDOWN_FROZEN (1U << 0)
#define QA_FLAG_ON_GROUND        (1U << 1)
#define QA_FLAG_ACTIVE_CAR       (1U << 2)
#define QA_FLAG_FRAME_CAPTURED   (1U << 3)
#define QA_FLAG_INTERACTIVE      (1U << 4)
#define QA_FLAG_SLIDING          (1U << 5)
#define QA_FLAG_FALSE_START      (1U << 6)

#define QA_KEY_UP    (1U << 0)
#define QA_KEY_DOWN  (1U << 1)
#define QA_KEY_LEFT  (1U << 2)
#define QA_KEY_RIGHT (1U << 3)
#define QA_KEY_SPACE (1U << 4)
#define QA_KEY_R     (1U << 5)
#define QA_KEY_FRONT1 (1U << 6)
#define QA_KEY_REAR   (1U << 7)

#pragma pack(push, 1)
typedef struct QaTelemetryRecord {
    uint32_t magic;             /* 0x00: 'MQA1' (0x3141514d) */
    uint16_t version;           /* 0x04: 2 */
    uint16_t flags;             /* 0x06: QA_FLAG_* bitmask */
    uint32_t game_tick;         /* 0x08: coord+0x16d4 */
    uint32_t virtual_ms;        /* 0x0c: synthetic 120Hz clock ms */
    int32_t  race_type;         /* 0x10: coord+0x16d8 */
    int32_t  countdown_stage;   /* 0x14: coord+0x41078 */
    uint32_t course_id;         /* 0x18: coord+0x414b0 */
    uint32_t participant_count; /* 0x1c: coord+0x41000 */
    uint32_t rng_state;         /* 0x20: *(uint32_t*)0x00470c4c */
    int32_t  ground_face_idx;   /* 0x24: car+0xb64 */
    int32_t  recovery_timer;    /* 0x28: car+0x878 */
    int32_t  inv_hz;            /* 0x2c: car+0x8b8 */
    double   pos_x;             /* 0x30: car+0x6f8 */
    double   pos_y;             /* 0x38: car+0x700 */
    double   pos_z;             /* 0x40: car+0x708 */
    /* 0x48/0x50: the +0x710/+0x718 seed triple decays from spawn values and is
     * never the motion velocity; keep for lineage. */
    double   vel_x;             /* 0x48: car+0x710 (seed/aux, not motion) */
    double   vel_y;             /* 0x50: car+0x718 (seed/aux, not motion) */
    /* The vertical velocity the gravity block (0x408dbb FSUBR) and the
     * landing transform (0x40a439/0x40a4c4) read and write. Formerly (and
     * still in pre-semantics-2 captures) this slot read car+0x720, a member
     * of the decaying seed triple. */
    double   vel_z;             /* 0x58: car+0x748 (dynamics vertical velocity) */
    double   planar_vx;         /* 0x60: car+0x738 */
    double   planar_vy;         /* 0x68: car+0x740 */
    double   fwd_x;             /* 0x70: car+0x750 */
    double   fwd_y;             /* 0x78: car+0x758 */
    double   fwd_z;             /* 0x80: car+0x760 */
    double   yaw;               /* 0x88: car+0x770 */
    double   pitch;             /* 0x90: car+0x780 */
    double   roll;              /* 0x98: car+0x788 */
    double   ground_z;          /* 0xa0: car+0x7b0 */
    float    speed;             /* 0xa8: car+0x730 */
    float    visual_steer;      /* 0xac: car+0x778 */
    float    wheel_spin;        /* 0xb0: car+0x790 */
    float    steer_smoothed;    /* 0xb4: car+0x894 */
    float    throttle_smoothed; /* 0xb8: car+0x898 */
    float    steer_target;      /* 0xbc: car+0x8a8 */
    float    throttle_target;   /* 0xc0: car+0xb78 */
    float    camera_center;     /* 0xc4: car+0x7dc */
    float    half_extent;       /* 0xc8: car+0x80c */
    int32_t  driver_buttons;    /* 0xcc: car+0x89c */
    int8_t   driver_steer_i8;   /* 0xd0: input_mgr+0x10 */
    int8_t   driver_throt_i8;   /* 0xd1: input_mgr+0x11 */
    int8_t   surface_layer;     /* 0xd2: (int8_t)(*(int32_t*)(car+0x7b8)) */
    int8_t   sliding;           /* 0xd3: legacy low byte of slope azimuth */
    uint8_t  grip_state;        /* 0xd4: car+0x8b4 */
    uint8_t  grip_prev;         /* 0xd5: car+0x8b5 */
    uint8_t  skid_phases[4];    /* 0xd6: car+0xb31..0xb34 */
    uint8_t  input_mask;        /* 0xda: active QA_KEY_* mask */
    uint8_t  reserved0;         /* 0xdb: driver lap total car+0xac8 (clamped) */
    int32_t  camera_x;          /* 0xdc: engine_root+0xbfb8+0x3d8 */
    int32_t  camera_y;          /* 0xe0: engine_root+0xbfb8+0x3e8 */
    uint32_t sim_tick_index;    /* 0xe4: unfrozen driving tick index (UINT32_MAX during countdown) */
    uint32_t call_seq;          /* 0xe8: monotonic 120Hz step call counter */
    int32_t  current_health;    /* 0xec: car+0x908 */
    int32_t  driver_race_ticks; /* 0xf0: car+0xae8 (elapsed 120Hz race ticks) */
    uint8_t  completed_laps;    /* 0xf4: car+0xac4 clamped 0..255 */
    uint8_t  oil_spin_active;   /* 0xf5: car+0x888 */
    uint8_t  crossed_start;     /* 0xf6: car+0xad1 */
    int8_t   current_layer;     /* 0xf7: legacy clamped face ID, see 0x1a0 */
    int16_t  booster_timer;     /* 0xf8: car+0x874 */
    int16_t  max_health;        /* 0xfa: car+0x904 */
    int16_t  oil_spin_timer;    /* 0xfc: car+0x890 */
    /* 0xfe: green/red arrow booster push counter car+0xa54 (FUN_0040e480 arms
     * 120, 0x4086af decrements). Formerly the coordinator lap total
     * (+0x41420); that value stays observable via the driver copy in
     * reserved0 (car+0xac8). */
    int16_t  push_ticks;        /* 0xfe: car+0xa54 clamped -32768..32767 */
    /* ---- v2 diagnostic extension (record grows to 512 bytes): the per-tick
     * movement/slope inputs FUN_00408590 reads, streamed losslessly so a
     * native divergence can be attributed to an exact driver field. The v1
     * 256-byte prefix is unchanged; v1 readers reject v2 records by version. */
    float    slope_magnitude;    /* 0x100: car+0x8ac selected-face slope tan */
    float    slope_azimuth;      /* 0x104: car+0x8b0 */
    float    gravity_factor;     /* 0x108: car+0x8c0 */
    float    mass_factor;       /* 0x10c: car+0x8bc */
    float    base_accel_f;      /* 0x110: car+0x868 */
    float    lat_threshold_f;    /* 0x114: car+0x860 */
    float    k_drag_f;          /* 0x118: car+0x850 */
    float    k_roll_f;          /* 0x11c: car+0x858 */
    float    top_speed_f;       /* 0x120: car+0x848 */
    float    steer_sens_f;      /* 0x124: car+0x86c */
    float    nominal_f;         /* 0x128: car+0xaa8 */
    float    dt_scale_f;        /* 0x12c: car+0x8a4 */
    float    mini_push_amp;     /* 0x130: car+0x870 */
    float    slip_ratio_f;      /* 0x134: car+0xa00 */
    float    lat_accel_f;       /* 0x138: car+0xb88 */
    float    wall_drag_timer;   /* 0x13c: car+0x8f8 */
    int32_t  surface_index;     /* 0x140: car+0x7c8 */
    int32_t  mini_push_counter; /* 0x144: car+0x874 */
    int32_t  skid_mode;         /* 0x148: car+0x970 */
    int32_t  skid_counter;      /* 0x14c: car+0x978 */
    /* ORC1 in the previously zero-filled tail of v2. Semantics 4 also
     * corrects the four legacy *_f channels at 0x114..0x120 to rounded
     * projections of the QWORDs below. Old low words are not floats. */
    uint32_t oracle_magic;       /* 0x150: ORC1 */
    int32_t  hazard_cooldown;    /* 0x154: car+0x7a8 */
    double   speed_f64;          /* 0x158: car+0x730, signed */
    double   drive_power;        /* 0x160: car+0x848 */
    double   drag;               /* 0x168: car+0x850 */
    double   rolling;            /* 0x170: car+0x858 */
    double   lat_threshold;      /* 0x178: car+0x860 */
    int32_t  smoke_ticks;        /* 0x180: car+0xa08 */
    int32_t  barrier_cooldown;   /* 0x184: car+0xab8 */
    int32_t  respawn_timer;      /* 0x188: car+0x90c */
    int32_t  finish_lock;        /* 0x18c: byte car+0xad3 */
    int32_t  glue_active;        /* 0x190: byte car+0x7a6 */
    int32_t  health_limit;       /* 0x194: car+0x904 */
    int32_t  push_remaining;     /* 0x198: car+0xa54 */
    int32_t  spin_remaining;     /* 0x19c: car+0x890 */
    int32_t  face_id;        /* 0x1a0: car+0xb60 */
    /* RTE1, Time Trial only. No pointer values leave the process. */
    uint32_t route_magic;       /* 0x1a4 */
    int32_t  signed_lap;        /* 0x1a8: car+0xac4, -1 before first crossing */
    int32_t  checkpoint;        /* 0x1ac: car+0xad4 */
    int32_t  required;          /* 0x1b0: car+0xad8 */
    int32_t  lap_ticks;         /* 0x1b4: car+0xadc */
    int32_t  crossing_flag;     /* 0x1b8: car+0xad0 */
    int32_t  segment_index;     /* 0x1bc: signed word at last segment+0x24 */
    int32_t  segment_kind;      /* 0x1c0: byte at last segment+0x26 */
    uint8_t  reserved2[512 - 0x1c4];
} QaTelemetryRecord;
#pragma pack(pop)

_Static_assert(sizeof(QaTelemetryRecord) == 512, "QaTelemetryRecord must be 512 bytes");

#endif /* MCR_QA_TELEMETRY_H */
