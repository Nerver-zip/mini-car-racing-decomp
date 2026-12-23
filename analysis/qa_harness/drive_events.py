"""Required original maneuvers, in driving ticks after the frozen countdown."""
from __future__ import annotations

from .telemetry import ROUTE_MAGIC

BOUNDARIES = ("c24_reverse", "c4_bounce_recovery", "c3_drift_recovery", "c21_ice_slide")
# Shortcuts, refused laps and driving against the course (ROUTE-PROGRESS.md).
SHORTCUTS = ("route-c6_checkpoint_skip", "route-c34_checkpoint_skip", "route-c15_jump_over_road",
             "route-c18_neighbour_lines", "route-c5_reverse_neighbour", "route-c30_wrong_way_recovery")
ROUTES = ("route-c0_start_return", "route-lap_c0_finish_full", "route-bridge_c10_round_trip", *SHORTCUTS)


def observe_shortcut(case, rows, start, find):
    """What each drive is for, by what the original itself recorded."""
    away = find("away", start + 1, lambda r: r.segment_kind != 2)
    if case in ("route-c6_checkpoint_skip", "route-c34_checkpoint_skip"):
        refused = find("refused_finish", away, lambda r: r.segment_kind == 2)
        row = rows[refused]
        if not row.crossing_flag or row.signed_lap or row.checkpoint >= row.required:
            raise ValueError(f"{case} did not reach the finish with a checkpoint missing")
        if case == "route-c6_checkpoint_skip":
            find("late_checkpoint", refused + 1, lambda r: r.checkpoint == row.checkpoint + 1)
        if any(r.signed_lap > 0 for r in rows):
            raise ValueError(f"{case} completed a lap")
    elif case in ("route-c15_jump_over_road", "route-c18_neighbour_lines"):
        if case == "route-c15_jump_over_road":
            find("airborne", away, lambda r: not r.is_on_ground)
        lap = find("lap", away, lambda r: r.signed_lap == 1)
        if rows[lap - 1].checkpoint != rows[lap].required:
            raise ValueError(f"{case} completed a lap with a checkpoint missing")
    elif case == "route-c5_reverse_neighbour":
        wrong = find("backwards", away, lambda r: not r.crossing_flag)
        find("forwards", wrong + 1, lambda r: r.crossing_flag)
    else:
        wrong = find("backwards", away, lambda r: not r.crossing_flag)
        lost = find("destroyed", wrong + 1, lambda r: not r.is_active_car)
        back = find("recovered", lost + 1, lambda r: r.is_active_car)
        before, after = rows[lost], rows[back]
        if back != lost + 120 or (before.signed_lap, before.checkpoint, before.crossing_flag) != (
                after.signed_lap, after.checkpoint, after.crossing_flag):
            raise ValueError(f"{case} changed the route state while the car was away")


def observe(case, rows):
    """Reject a vacuous reference even when its native replay is identical."""
    if case in ROUTES and (not rows or rows[0].route_magic != ROUTE_MAGIC):
        raise ValueError(f"{case} requires the RTE1 route extension")
    events = {}

    def witness(label, tick, valid):
        if not valid:
            raise ValueError(f"{case} missing {label} at driving tick {tick}")
        events[label] = tick

    def find(label, start, predicate):
        for tick in range(start, len(rows)):
            if predicate(rows[tick]):
                events[label] = tick
                return tick
        raise ValueError(f"{case} missing {label} from driving tick {start}")

    if case == "c24_reverse":
        r = rows[223]
        witness("reverse", 223, r.speed_f64 < 0 and r.throttle_target == r.throttle_smoothed == 1
                and r.grip_state and r.steer_target == -1)
        find("forward", 224, lambda r: r.speed_f64 > 0 and r.grip_state)
    elif case == "c4_bounce_recovery":
        find("damage", 0, lambda r: 0 < r.current_health < r.health_limit and r.barrier_cooldown > 0)
        witness("turn", 823, rows[823].grip_state and rows[823].steer_target != 0)
        airborne = find("airborne", 824, lambda r: not r.is_on_ground)
        find("landing", airborne + 1, lambda r: r.is_on_ground)
        destroyed = find("inactive", airborne + 1, lambda r: not r.is_active_car and r.current_health < 0)
        find("inactive_poll", destroyed + 1, lambda r: not r.is_active_car and r.throttle_smoothed == 1)
        active = find("reactivated", destroyed + 1, lambda r: r.is_active_car)
        witness("health_restored", active, active == destroyed + 120
                and rows[active].current_health == rows[active].health_limit)
        find("controllable", active + 1, lambda r: r.is_active_car and r.throttle_smoothed == 1)
    elif case == "c3_drift_recovery":
        slide = find("slide", 1320, lambda r: not r.grip_state and r.barrier_cooldown > 0)
        find("grip", slide + 1, lambda r: r.grip_state)
    elif case == "c21_ice_slide":
        spin = find("spin", 0, lambda r: r.oil_spin_active)
        ice = find("ice_slide", spin + 1, lambda r: r.surface_index == 1 and not r.grip_state
                   and r.steer_target and r.lat_accel_f)
        find("ice_grip", ice + 1, lambda r: r.surface_index == 1 and r.grip_state)
        slide = find("slide", 1632, lambda r: not r.grip_state)
        find("grip", slide + 1, lambda r: r.grip_state)
    elif case in ROUTES:
        start = find("start", 0, lambda r: r.signed_lap == 0 and r.checkpoint == 0
                     and r.segment_kind == 2 and r.crossing_flag)
        if case == "route-c0_start_return":
            find("return", start + 1, lambda r: r.segment_kind == 2 and not r.crossing_flag)
            for tick in range(start, len(rows)):
                r = rows[tick]
                if r.signed_lap or r.checkpoint or r.finish_lock:
                    raise ValueError(f"unexpected lap advance at driving tick {tick}")
        elif case == "route-lap_c0_finish_full":
            tick = start
            for index in range(1, 5):
                tick = find(f"checkpoint_{index}", tick + 1,
                            lambda r: r.required == 4 and r.checkpoint == index and r.signed_lap == 0)
            lap = find("lap", tick + 1, lambda r: r.signed_lap == 1 and r.checkpoint == 0)
            find("finish_lock", lap + 1, lambda r: r.finish_lock)
        elif case in SHORTCUTS:
            observe_shortcut(case, rows, start, find)
        else:
            upper = find("bridge", start + 1, lambda r: r.surface_layer == 1)
            lower = find("underpass", upper + 1, lambda r: r.surface_layer == 0)
            find("checkpoint", start + 1, lambda r: r.required == r.checkpoint == 1)
            back = find("bridge_return", lower + 1, lambda r: r.surface_layer == 1)
            find("exit", back + 1, lambda r: r.surface_layer == 0)
    else:
        raise ValueError(f"unknown driving maneuver {case}")
    return events
