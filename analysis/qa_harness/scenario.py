"""Scenario definitions, shim config compiler, .mcrtrace emitter, and menu clicks."""

from __future__ import annotations

import dataclasses
import json
from pathlib import Path

from .telemetry import (
    KEY_BITS,
    compute_original_initial_state_and_digest,
    compute_original_vehicle_parameters,
    mask_to_names,
    mask_to_original_input,
    mask_to_vehicle_input,
    names_to_mask,
    serialize_mcrtrace,
    serialize_original_replay,
)


@dataclasses.dataclass(frozen=True, slots=True)
class KeySpan:
    start_tick: int
    end_tick: int  # exclusive
    mask: int


@dataclasses.dataclass(frozen=True, slots=True)
class Scenario:
    name: str
    description: str
    max_sim_ticks: int
    spans: tuple[KeySpan, ...]
    capture_ticks: tuple[int, ...] = ()
    capture_every: int = 0
    render_stride: int = 1
    course: int = 0
    model: int = 2
    variant: int = 8
    allow_false_start: bool = False
    scene_dump: bool = False
    audio_trace: bool = False


PRESETS: dict[str, Scenario] = {
    "idle_start": Scenario(
        name="idle_start",
        description="Zero input at starting grid for 120 ticks (1.0s) to inspect spawn alignment and idle gravity/damping.",
        max_sim_ticks=120,
        spans=(),
        capture_ticks=(0, 60, 119),
    ),
    "straight_launch": Scenario(
        name="straight_launch",
        description="Full throttle straight ahead for 240 ticks (2.0s) to compare forward acceleration and speed curve.",
        max_sim_ticks=240,
        spans=(KeySpan(0, 240, names_to_mask("up")),),
        capture_ticks=(0, 60, 120, 180, 239),
    ),
    "left_turn": Scenario(
        name="left_turn",
        description="Launch straight 1.0s, steer left under throttle 1.0s, straighten 1.0s (360 ticks total).",
        max_sim_ticks=360,
        spans=(
            KeySpan(0, 120, names_to_mask("up")),
            KeySpan(120, 240, names_to_mask("up,left")),
            KeySpan(240, 360, names_to_mask("up")),
        ),
        capture_ticks=(0, 119, 180, 240, 359),
    ),
    "chicane": Scenario(
        name="chicane",
        description="Straight launch (90t) -> left turn (72t) -> right turn (72t) -> straight exit (90t).",
        max_sim_ticks=324,
        spans=(
            KeySpan(0, 90, names_to_mask("up")),
            KeySpan(90, 162, names_to_mask("up,left")),
            KeySpan(162, 234, names_to_mask("up,right")),
            KeySpan(234, 324, names_to_mask("up")),
        ),
        capture_ticks=(0, 89, 161, 233, 323),
    ),
    "brake_reverse": Scenario(
        name="brake_reverse",
        description="Accelerate straight 1.0s then full brake/reverse 1.5s to verify deceleration and reverse engagement.",
        max_sim_ticks=300,
        spans=(
            KeySpan(0, 120, names_to_mask("up")),
            KeySpan(120, 300, names_to_mask("down")),
        ),
        capture_ticks=(0, 119, 180, 299),
    ),
    "wall_hit": Scenario(
        name="wall_hit",
        description="Launch 0.5s then hold throttle+left for 2.5s to drive into the left barrier and exercise collision damage (360 ticks).",
        max_sim_ticks=360,
        spans=(
            KeySpan(0, 60, names_to_mask("up")),
            KeySpan(60, 360, names_to_mask("up,left")),
        ),
        capture_ticks=(0, 120, 239, 359),
    ),
    "false_start_long": Scenario(
        name="false_start_long",
        description="Throttle for 1.0s through the pre-green start line, then release for 7s to observe destruction, the pinned respawn timer and the post-green respawn (ALLOW_FALSE_START=1).",
        max_sim_ticks=720,
        spans=(KeySpan(0, 120, names_to_mask("up")),),
        capture_ticks=(0, 119, 480, 719),
        allow_false_start=True,
    ),
    "false_start": Scenario(
        name="false_start",
        description="Intentional pre-green throttle false-start probe (ALLOW_FALSE_START=1) to verify jump-start penalty.",
        max_sim_ticks=120,
        spans=(KeySpan(0, 120, names_to_mask("up")),),
        capture_ticks=(0, 36, 119),
        allow_false_start=True,
    ),
}


def load_scenario_file(path: Path) -> Scenario:
    raw = json.loads(path.read_text(encoding="utf-8"))
    spans = tuple(
        KeySpan(
            start_tick=int(item["start_tick"]),
            end_tick=int(item["end_tick"]),
            mask=names_to_mask(item.get("keys", [])),
        )
        for item in raw.get("spans", [])
    )
    return Scenario(
        name=str(raw["name"]),
        description=str(raw.get("description", "")),
        max_sim_ticks=int(raw["max_sim_ticks"]),
        spans=spans,
        capture_ticks=tuple(int(t) for t in raw.get("capture_ticks", [])),
        capture_every=int(raw.get("capture_every", 0)),
        render_stride=int(raw.get("render_stride", 1)),
        course=int(raw.get("course", 0)),
        model=int(raw.get("model", 2)),
        variant=int(raw.get("variant", 8)),
        allow_false_start=bool(raw.get("allow_false_start", False)),
        scene_dump=bool(raw.get("scene_dump", False)),
        audio_trace=bool(raw.get("audio_trace", False)),
    )


def resolve_scenario(
    name_or_path: str,
    course: int | None = None,
    model: int | None = None,
    variant: int | None = None,
    render_stride: int | None = None,
) -> Scenario:
    candidate = Path(name_or_path)
    if candidate.is_file():
        base = load_scenario_file(candidate)
    elif name_or_path in PRESETS:
        base = PRESETS[name_or_path]
    else:
        raise KeyError(
            f"Unknown scenario '{name_or_path}'. Presets: {sorted(PRESETS)}"
        )
    return dataclasses.replace(
        base,
        course=base.course if course is None else course,
        model=base.model if model is None else model,
        variant=base.variant if variant is None else variant,
        render_stride=base.render_stride if render_stride is None else render_stride,
    )


def write_shim_config(
    out_path: Path,
    scenario: Scenario | None = None,
    *,
    mode: str = "batch",
    render_stride: int = 1,
    max_total_steps: int = 8000,
    pause_at_start: bool = True,
) -> None:
    effective_total = max(
        max_total_steps,
        (scenario.max_sim_ticks + 1000) if scenario is not None else max_total_steps,
    )
    lines = [
        f"MODE={mode}",
        f"MAX_TOTAL_STEPS={effective_total}",
        "EXIT_ON_DONE=1",
    ]
    if scenario is not None and mode == "batch":
        effective_stride = render_stride if render_stride > 1 else scenario.render_stride
        lines.append(f"MAX_SIM_TICKS={scenario.max_sim_ticks}")
        lines.append(f"RENDER_STRIDE={effective_stride}")
        if scenario.allow_false_start:
            lines.append("ALLOW_FALSE_START=1")
        if scenario.scene_dump:
            lines.append("SCENE_DUMP=1")
        if scenario.audio_trace:
            lines.append("AUDIO_TRACE=1")
        if scenario.capture_every > 0:
            lines.append(f"CAPTURE_EVERY={scenario.capture_every}")
        for t in scenario.capture_ticks:
            lines.append(f"CAPTURE={t}")
        for span in scenario.spans:
            lines.append(f"KEY={span.start_tick}:{span.end_tick}:0x{span.mask:02x}")
    else:
        lines.append(f"RENDER_STRIDE={render_stride}")
        lines.append(f"PAUSE_AT_START={1 if pause_at_start else 0}")
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def _build_scenario_masks(scenario: Scenario, step_limit: int | None = None) -> list[int]:
    steps = scenario.max_sim_ticks if step_limit is None else min(step_limit, scenario.max_sim_ticks)
    if steps <= 0:
        return []
    masks = [0] * steps
    for span in scenario.spans:
        for t in range(max(0, span.start_tick), min(steps, span.end_tick)):
            masks[t] |= span.mask
    return masks


def scenario_to_mcrtrace(scenario: Scenario, step_limit: int | None = None) -> str:
    masks = _build_scenario_masks(scenario, step_limit)
    steps = len(masks)
    if steps == 0:
        return serialize_mcrtrace(0, [])
    resets: list[int] = []
    transitions: list[tuple[int, float, float, float]] = []
    prev_input: tuple[float, float, float] | None = None
    for t, mask in enumerate(masks):
        if mask & KEY_BITS["r"]:
            if not resets or resets[-1] != t:
                resets.append(t)
        cur = mask_to_vehicle_input(mask)
        if prev_input is None or cur != prev_input:
            transitions.append((t, cur[0], cur[1], cur[2]))
            prev_input = cur
    return serialize_mcrtrace(steps, transitions, resets=resets)


def scenario_to_original_replay(
    scenario: Scenario,
    *,
    dat_source: Path | bytes | bytearray | memoryview,
    step_limit: int | None = None,
) -> str:
    """Serialize a QA Scenario directly into MCR-ORIGINAL-REPLAY 1 1 for MCR-10."""
    masks = _build_scenario_masks(scenario, step_limit)
    steps = len(masks)
    state_info, digest = compute_original_initial_state_and_digest(
        dat_source, scenario.course, scenario.model, scenario.variant
    )
    params = compute_original_vehicle_parameters(
        scenario.model,
        collision=(state_info["collision_radius"], state_info["collision_aspect"],
                   state_info["wheel_radius"]))
    resets: list[int] = []
    transitions: list[tuple[int, float, float, int]] = []
    prev_input: tuple[float, float, int] | None = None
    for t, mask in enumerate(masks):
        if mask & KEY_BITS["r"]:
            if not resets or resets[-1] != t:
                resets.append(t)
        cur = mask_to_original_input(mask)
        if prev_input is None or cur != prev_input:
            transitions.append((t, cur[0], cur[1], cur[2]))
            prev_input = cur
    return serialize_original_replay(
        course=scenario.course,
        vehicle_resource_id=int(state_info["vehicle_resource_id"]),
        model=scenario.model,
        variant=scenario.variant,
        params=params,
        initial_state_digest=digest,
        step_count=steps,
        transitions=transitions,
        resets=resets,
    )


def build_zeitfahren_clicks(course: int, model: int) -> tuple[list[tuple[int, int, int]], int]:
    """Build deterministic Zeitfahren menu click schedule matching AsphaltDuell.exe UI."""
    if not (0 <= course <= 34):
        raise ValueError(f"course must be in 0..34, got {course}")
    if not (0 <= model <= 7):
        raise ValueError(f"model must be in 0..7, got {model}")

    clicks: list[tuple[int, int, int]] = [
        (76, 82, 110),   # Single Player
        (80, 82, 110),   # Confirm menu focus
        (86, 82, 398),   # Rennmodus
        (94, 530, 410),  # Zeitfahren
        (100, 443, 449), # Confirm mode -> vehicle selector
    ]
    last_model_click = 100
    for index in range(model):
        last_model_click = 110 + index * 3
        clicks.append((last_model_click, 530, 373))  # '>' next car model
    enter_course_sec = max(120, last_model_click + 7 if model else 120)
    clicks.append((enter_course_sec, 438, 432))  # Auto kaufen -> course selector

    t = enter_course_sec + 6
    for _ in range(course // 5):
        clicks.append((t, 580, 238))  # '>>' button (+5 courses)
        t += 2
    for _ in range(course % 5):
        clicks.append((t, 513, 238))  # '>' button (+1 course)
        t += 2
    start_sec = max(enter_course_sec + 12, t + 6)
    clicks.append((start_sec, 443, 449))  # Start race
    return clicks, start_sec


def summary_dict(scenario: Scenario) -> dict:
    return {
        "name": scenario.name,
        "description": scenario.description,
        "max_sim_ticks": scenario.max_sim_ticks,
        "course": scenario.course,
        "model": scenario.model,
        "variant": scenario.variant,
        "allow_false_start": scenario.allow_false_start,
        "capture_ticks": list(scenario.capture_ticks),
        "spans": [
            {
                "start_tick": s.start_tick,
                "end_tick": s.end_tick,
                "keys": mask_to_names(s.mask),
                "mask_hex": f"0x{s.mask:02x}",
            }
            for s in scenario.spans
        ],
    }
