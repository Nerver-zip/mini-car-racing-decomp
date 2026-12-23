#!/usr/bin/env python3
"""Compare physical Linux gamepad inputs against Mini Car Racing SDL/game telemetry.

Subcommands:
  run         Launch mini-car-racing with MCR_GAMEPAD_DIAG_LOG and monitor live.
  watch       Monitor an externally launched game writing MCR_GAMEPAD_DIAG_LOG.
  analyze     Analyze a recorded session.jsonl offline and print anomalies/timeline.
  stop-rumble Send a single DS4 USB output report 0x05 with rumble=(0, 0).
  list        List detected gamepad evdev/hidraw devices.
"""

from __future__ import annotations

import argparse
from collections import Counter, deque
from dataclasses import dataclass, field
import errno
import glob
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import threading
import time
from typing import Any, Iterator

# Canonical indices matching mcr::app::GamepadAxis / mcr::app::GamepadButton.
AXIS_NAMES = ("LX", "LY", "RX", "RY", "LT", "RT")
BUTTON_NAMES = (
    "south",
    "east",
    "west",
    "north",
    "back",
    "guide",
    "start",
    "lstick",
    "rstick",
    "lb",
    "rb",
    "up",
    "down",
    "left",
    "right",
)

# Linux evdev event code numbers (verified on hid-playstation DS4).
EV_KEY = 1
EV_ABS = 3
EV_SYN = 0
SYN_REPORT = 0

ABS_X = 0
ABS_Y = 1
ABS_Z = 2
ABS_RX = 3
ABS_RY = 4
ABS_RZ = 5
ABS_HAT0X = 16
ABS_HAT0Y = 17

# Verified against Sony DualShock 4 on Linux hid-playstation:
#   BTN_SOUTH (304) = Cross, BTN_EAST (305) = Circle,
#   BTN_NORTH / BTN_X (307) = Triangle, BTN_WEST / BTN_Y (308) = Square.
EVDEV_BUTTON_TO_BIT = {
    304: 0,   # BTN_SOUTH -> south (Cross)
    305: 1,   # BTN_EAST -> east (Circle)
    308: 2,   # BTN_WEST (BTN_Y) -> west (Square)
    307: 3,   # BTN_NORTH (BTN_X) -> north (Triangle)
    314: 4,   # BTN_SELECT -> back
    316: 5,   # BTN_MODE -> guide
    315: 6,   # BTN_START -> start
    317: 7,   # BTN_THUMBL -> left_stick
    318: 8,   # BTN_THUMBR -> right_stick
    310: 9,   # BTN_TL -> left_shoulder
    311: 10,  # BTN_TR -> right_shoulder
}

BIT_DPAD_UP = 1 << 11
BIT_DPAD_DOWN = 1 << 12
BIT_DPAD_LEFT = 1 << 13
BIT_DPAD_RIGHT = 1 << 14

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_RELEASE_DIAG_BIN = REPO_ROOT / "build" / "release-diag" / "mini-car-racing"
DEFAULT_RELEASE_BIN = REPO_ROOT / "build" / "release" / "mini-car-racing"
DEFAULT_DEV_BIN = REPO_ROOT / "build" / "dev" / "mini-car-racing"


def _default_game_bin() -> Path:
    for candidate in (DEFAULT_RELEASE_DIAG_BIN, DEFAULT_RELEASE_BIN, DEFAULT_DEV_BIN):
        if candidate.exists():
            return candidate
    return DEFAULT_RELEASE_DIAG_BIN


def _default_data_dir() -> Path | None:
    env_dir = os.environ.get("MCR_DATA_DIR")
    if env_dir and Path(env_dir).is_dir():
        return Path(env_dir)
    extracted = REPO_ROOT / "extracted" / "asphalt-duell"
    if extracted.is_dir():
        return extracted
    return None


def _fmt_buttons(mask: int) -> str:
    if not mask:
        return "-"
    names = [name for bit, name in enumerate(BUTTON_NAMES) if mask & (1 << bit)]
    return "+".join(names) if names else f"0x{mask:x}"


def _ns_to_ms(ns: int) -> float:
    return ns / 1_000_000.0


def _clamp(value: float, lo: float, hi: float) -> float:
    return lo if value < lo else (hi if value > hi else value)


class EvdevNormalizer:
    """Converts Linux evdev ABS/KEY events into canonical MCR gamepad state."""

    def __init__(self, abs_ranges: dict[int, tuple[int, int]] | None = None) -> None:
        defaults: dict[int, tuple[int, int]] = {
            ABS_X: (0, 255),
            ABS_Y: (0, 255),
            ABS_Z: (0, 255),
            ABS_RX: (0, 255),
            ABS_RY: (0, 255),
            ABS_RZ: (0, 255),
        }
        if abs_ranges:
            defaults.update(abs_ranges)
        self._ranges = defaults
        self.axes: list[float] = [0.0] * 6
        self.buttons: int = 0
        self._hat_x: int = 0
        self._hat_y: int = 0

    def _norm_stick(self, code: int, raw: int) -> float:
        lo, hi = self._ranges.get(code, (0, 255))
        if hi <= lo:
            return 0.0
        mid = (lo + hi) / 2.0
        half = (hi - lo) / 2.0
        if half <= 0.0:
            return 0.0
        # Slight center bias on 0..255 DS4 sticks (128 is rest in hid-playstation).
        if lo == 0 and hi == 255:
            mid = 128.0
            return _clamp((raw - 128) / (128.0 if raw < 128 else 127.0), -1.0, 1.0)
        return _clamp((raw - mid) / half, -1.0, 1.0)

    def _norm_trigger(self, code: int, raw: int) -> float:
        lo, hi = self._ranges.get(code, (0, 255))
        if hi <= lo:
            return 0.0
        return _clamp((raw - lo) / float(hi - lo), 0.0, 1.0)

    def seed(self, abs_values: dict[int, int], active_keys: set[int]) -> None:
        for code, val in abs_values.items():
            self.apply_event(EV_ABS, code, val)
        for key in active_keys:
            self.apply_event(EV_KEY, key, 1)

    def apply_event(self, ev_type: int, code: int, value: int) -> None:
        if ev_type == EV_ABS:
            if code == ABS_X:
                self.axes[0] = self._norm_stick(code, value)
            elif code == ABS_Y:
                self.axes[1] = self._norm_stick(code, value)
            elif code == ABS_RX:
                self.axes[2] = self._norm_stick(code, value)
            elif code == ABS_RY:
                self.axes[3] = self._norm_stick(code, value)
            elif code == ABS_Z:
                self.axes[4] = self._norm_trigger(code, value)
            elif code == ABS_RZ:
                self.axes[5] = self._norm_trigger(code, value)
            elif code == ABS_HAT0X:
                self._hat_x = value
                self.buttons &= ~(BIT_DPAD_LEFT | BIT_DPAD_RIGHT)
                if value < 0:
                    self.buttons |= BIT_DPAD_LEFT
                elif value > 0:
                    self.buttons |= BIT_DPAD_RIGHT
            elif code == ABS_HAT0Y:
                self._hat_y = value
                self.buttons &= ~(BIT_DPAD_UP | BIT_DPAD_DOWN)
                if value < 0:
                    self.buttons |= BIT_DPAD_UP
                elif value > 0:
                    self.buttons |= BIT_DPAD_DOWN
        elif ev_type == EV_KEY:
            bit = EVDEV_BUTTON_TO_BIT.get(code)
            if bit is not None:
                if value:
                    self.buttons |= 1 << bit
                else:
                    self.buttons &= ~(1 << bit)

    def snapshot(self) -> tuple[list[float], int]:
        return ([round(a, 4) for a in self.axes], self.buttons)


@dataclass
class Thresholds:
    axis_tol: float = 0.08
    mismatch_ms: float = 60.0
    poll_gap_ms: float = 400.0
    hidraw_gap_ms: float = 30.0
    hidraw_freeze_ms: float = 250.0
    rumble_grace_ms: float = 150.0


@dataclass
class Anomaly:
    t_ns: int
    code: str
    summary: str
    details: dict[str, Any] = field(default_factory=dict)


@dataclass
class CompareStats:
    phys_transitions: int = 0
    max_phys_to_sdl_ms: float = 0.0
    max_phys_to_game_ms: float = 0.0
    rumble_starts: int = 0
    rumble_stops: int = 0
    rumble_fails: int = 0
    max_hidraw_gap_ms: float = 0.0
    max_hidraw_dup_counter_ms: float = 0.0
    anomaly_counts: Counter[str] = field(default_factory=Counter)


class Comparator:
    """Pure state machine correlating physical, SDL, drive, hidraw, and rumble records."""

    def __init__(self, thresholds: Thresholds | None = None) -> None:
        self.cfg = thresholds or Thresholds()
        self.stats = CompareStats()
        self.anomalies: list[Anomaly] = []
        self.start_t_ns: int | None = None
        self.last_t_ns: int = 0

        self.phys: dict[str, Any] | None = None
        self.sdl: dict[str, Any] | None = None
        self.drive: dict[str, Any] | None = None
        self.holders: list[dict[str, Any]] = []
        self.in_race: bool = False

        self._last_phys_key: tuple[tuple[float, ...], int] | None = None
        self._last_phys_change_ns: int | None = None
        self._awaiting_sdl_change: bool = False
        self._awaiting_game_change: bool = False
        self._sdl_mismatch_since_ns: int | None = None
        self._sdl_mismatch_detail: str = ""
        self._sdl_mismatch_reported: bool = False
        self._lockout_reported_ns: int | None = None
        self._game_mismatch_since_ns: int | None = None
        self._game_mismatch_reported: bool = False
        self._last_sdl_poll_ns: int | None = None
        self._poll_gap_reported: bool = False
        self._last_holders_key: tuple[int, ...] = ()

        # Active non-zero rumble leases keyed by instance ID.
        self.active_rumble: dict[int, dict[str, Any]] = {}
        self.last_rumble: dict[str, Any] | None = None

    def _emit(self, t_ns: int, code: str, summary: str, **details: Any) -> Anomaly:
        anomaly = Anomaly(t_ns=t_ns, code=code, summary=summary, details=details)
        self.anomalies.append(anomaly)
        self.stats.anomaly_counts[code] += 1
        return anomaly

    def _diff_phys_sdl(self) -> list[str]:
        if not self.phys or not self.sdl:
            return []
        diffs: list[str] = []
        p_btn = int(self.phys.get("buttons", 0))
        s_btn = int(self.sdl.get("buttons", 0))
        if p_btn != s_btn:
            diffs.append(f"buttons phys={_fmt_buttons(p_btn)} sdl={_fmt_buttons(s_btn)}")
        p_axes = self.phys.get("axes", [])
        s_axes = self.sdl.get("axes", [])
        for i, name in enumerate(AXIS_NAMES):
            if i >= len(p_axes) or i >= len(s_axes):
                continue
            pv = float(p_axes[i])
            sv = float(s_axes[i])
            if abs(pv - sv) > self.cfg.axis_tol:
                diffs.append(f"{name} phys={pv:+.2f} sdl={sv:+.2f}")
        return diffs

    def _check_sdl_alignment(self, now_ns: int) -> list[Anomaly]:
        out: list[Anomaly] = []
        if not self.phys or not self.sdl or not self.sdl.get("connected", True):
            self._sdl_mismatch_since_ns = None
            self._sdl_mismatch_reported = False
            return out
        diffs = self._diff_phys_sdl()
        if not diffs:
            if self._awaiting_sdl_change and self._last_phys_change_ns is not None:
                latency = _ns_to_ms(max(0, now_ns - self._last_phys_change_ns))
                if latency > self.stats.max_phys_to_sdl_ms:
                    self.stats.max_phys_to_sdl_ms = latency
                self._awaiting_sdl_change = False
            self._sdl_mismatch_since_ns = None
            self._sdl_mismatch_reported = False
            return out

        detail = ", ".join(diffs)
        if self._sdl_mismatch_since_ns is None:
            self._sdl_mismatch_since_ns = now_ns
            self._sdl_mismatch_detail = detail
            self._sdl_mismatch_reported = False
        elif not self._sdl_mismatch_reported:
            elapsed_ms = _ns_to_ms(now_ns - self._sdl_mismatch_since_ns)
            if elapsed_ms >= self.cfg.mismatch_ms:
                out.append(
                    self._emit(
                        now_ns,
                        "INPUT_MISMATCH_SDL",
                        f"SDL diverged from physical input for {elapsed_ms:.0f} ms: {detail}",
                        elapsed_ms=round(elapsed_ms, 2),
                        detail=detail,
                    )
                )
                self._sdl_mismatch_reported = True
        return out

    def _check_drive_alignment(self, now_ns: int) -> list[Anomaly]:
        out: list[Anomaly] = []
        if not self.in_race or not self.phys or not self.sdl or not self.drive:
            self._game_mismatch_since_ns = None
            self._game_mismatch_reported = False
            return out
        # Only attribute to drive layer when SDL agrees with physical input.
        if self._diff_phys_sdl():
            self._game_mismatch_since_ns = None
            self._game_mismatch_reported = False
            return out

        p_axes = self.phys.get("axes", [0.0] * 6)
        p_btn = int(self.phys.get("buttons", 0))
        focused = bool(self.drive.get("focused", True))
        held_axes = int(self.drive.get("held_axes", 0))
        held_buttons = int(self.drive.get("held_buttons", 0))
        rt = float(p_axes[5]) if len(p_axes) > 5 else 0.0
        lt = float(p_axes[4]) if len(p_axes) > 4 else 0.0
        lx = float(p_axes[0]) if len(p_axes) > 0 else 0.0
        thr = float(self.drive.get("throttle", 0.0))
        brk = float(self.drive.get("brake", 0.0))
        steer = float(self.drive.get("steer", 0.0))
        active_input = (
            abs(lx) > 0.35
            or rt > 0.35
            or lt > 0.35
            or p_btn != 0
        )

        # Detect lockout masking an active physical control.
        masked_rt = rt > 0.35 and (held_axes & (1 << 5)) != 0
        masked_lt = lt > 0.35 and (held_axes & (1 << 4)) != 0
        masked_lx = abs(lx) > 0.35 and (held_axes & (1 << 0)) != 0
        masked_btn = (p_btn & held_buttons) != 0
        if active_input and (not focused or masked_rt or masked_lt or masked_lx or masked_btn):
            if self._lockout_reported_ns is None or _ns_to_ms(now_ns - self._lockout_reported_ns) >= 500.0:
                reasons = []
                if not focused:
                    reasons.append("unfocused")
                if masked_lx:
                    reasons.append("held_axes:LX")
                if masked_lt:
                    reasons.append("held_axes:LT")
                if masked_rt:
                    reasons.append("held_axes:RT")
                if masked_btn:
                    reasons.append(f"held_buttons:{_fmt_buttons(p_btn & held_buttons)}")
                out.append(
                    self._emit(
                        now_ns,
                        "INPUT_LOCKED_OUT",
                        f"Active input masked by drive lockout ({', '.join(reasons)})",
                        focused=focused,
                        held_axes=held_axes,
                        held_buttons=held_buttons,
                    )
                )
                self._lockout_reported_ns = now_ns
            self._game_mismatch_since_ns = None
            self._game_mismatch_reported = False
            return out

        if not focused or held_axes != 0 or held_buttons != 0:
            self._game_mismatch_since_ns = None
            self._game_mismatch_reported = False
            return out

        # Default DS4 bindings check: RT -> throttle, LT -> brake, LX -> steer.
        mismatch: list[str] = []
        if rt > 0.50 and thr < 0.05:
            mismatch.append(f"RT={rt:.2f} throttle={thr:.2f}")
        if lt > 0.50 and brk < 0.05:
            mismatch.append(f"LT={lt:.2f} brake={brk:.2f}")
        if abs(lx) > 0.50 and abs(steer) < 0.05:
            mismatch.append(f"LX={lx:+.2f} steer={steer:+.2f}")

        if not mismatch:
            if self._awaiting_game_change and self._last_phys_change_ns is not None:
                latency = _ns_to_ms(max(0, now_ns - self._last_phys_change_ns))
                if latency > self.stats.max_phys_to_game_ms:
                    self.stats.max_phys_to_game_ms = latency
                self._awaiting_game_change = False
            self._game_mismatch_since_ns = None
            self._game_mismatch_reported = False
        else:
            if self._game_mismatch_since_ns is None:
                self._game_mismatch_since_ns = now_ns
                self._game_mismatch_reported = False
            elif not self._game_mismatch_reported:
                elapsed_ms = _ns_to_ms(now_ns - self._game_mismatch_since_ns)
                if elapsed_ms >= self.cfg.mismatch_ms:
                    detail = ", ".join(mismatch)
                    out.append(
                        self._emit(
                            now_ns,
                            "INPUT_MISMATCH_GAME",
                            f"Drive command stayed zero despite active SDL input for {elapsed_ms:.0f} ms: {detail}",
                            elapsed_ms=round(elapsed_ms, 2),
                            detail=detail,
                        )
                    )
                    self._game_mismatch_reported = True
        return out

    def _check_rumble_timeouts(self, now_ns: int) -> list[Anomaly]:
        out: list[Anomaly] = []
        for inst, info in self.active_rumble.items():
            if info.get("reported"):
                continue
            dur_ms = float(info.get("duration_ms", 0))
            if dur_ms <= 0:
                continue
            elapsed_ms = _ns_to_ms(now_ns - int(info["t_ns"]))
            if elapsed_ms >= dur_ms + self.cfg.rumble_grace_ms:
                info["reported"] = True
                out.append(
                    self._emit(
                        now_ns,
                        "RUMBLE_UNSTOPPED",
                        f"Rumble on device {inst} (low={info['low']} high={info['high']} dur={info['duration_ms']}ms) "
                        f"not stopped after {elapsed_ms:.0f} ms",
                        instance=inst,
                        elapsed_ms=round(elapsed_ms, 2),
                        low=info["low"],
                        high=info["high"],
                        duration_ms=info["duration_ms"],
                    )
                )
        return out

    def _flag_unstopped_rumble(self, now_ns: int, reason: str) -> list[Anomaly]:
        out: list[Anomaly] = []
        for inst, info in self.active_rumble.items():
            if info.get("reported"):
                continue
            elapsed_ms = _ns_to_ms(now_ns - int(info["t_ns"]))
            info["reported"] = True
            out.append(
                self._emit(
                    now_ns,
                    "RUMBLE_UNSTOPPED",
                    f"Rumble on device {inst} still active at {reason} ({elapsed_ms:.0f} ms)",
                    instance=inst,
                    reason=reason,
                    elapsed_ms=round(elapsed_ms, 2),
                    low=info["low"],
                    high=info["high"],
                )
            )
        return out

    def check_timers(self, now_ns: int) -> list[Anomaly]:
        out: list[Anomaly] = []
        if self.in_race and self._last_sdl_poll_ns is not None and not self._poll_gap_reported:
            gap_ms = _ns_to_ms(now_ns - self._last_sdl_poll_ns)
            if gap_ms >= self.cfg.poll_gap_ms:
                self._poll_gap_reported = True
                out.append(
                    self._emit(
                        now_ns,
                        "POLL_GAP",
                        f"No sdl_poll received for {gap_ms:.0f} ms while racing",
                        gap_ms=round(gap_ms, 2),
                    )
                )
        out.extend(self._check_sdl_alignment(now_ns))
        out.extend(self._check_drive_alignment(now_ns))
        out.extend(self._check_rumble_timeouts(now_ns))
        return out

    def ingest(self, record: dict[str, Any]) -> list[Anomaly]:
        t_ns = int(record.get("t_ns", 0))
        if self.start_t_ns is None:
            self.start_t_ns = t_ns
        if t_ns > self.last_t_ns:
            self.last_t_ns = t_ns
        kind = record.get("kind", "")
        out: list[Anomaly] = []

        if kind == "phys_evdev":
            axes = tuple(round(float(v), 4) for v in record.get("axes", []))
            btn = int(record.get("buttons", 0))
            key = (axes, btn)
            if self._last_phys_key is not None and key != self._last_phys_key:
                self.stats.phys_transitions += 1
                self._last_phys_change_ns = t_ns
                self._awaiting_sdl_change = True
                self._awaiting_game_change = True
            self._last_phys_key = key
            self.phys = record
            out.extend(self._check_sdl_alignment(t_ns))
            out.extend(self._check_drive_alignment(t_ns))

        elif kind == "sdl_poll":
            if self.in_race and self._last_sdl_poll_ns is not None:
                gap_ms = _ns_to_ms(t_ns - self._last_sdl_poll_ns)
                if gap_ms >= self.cfg.poll_gap_ms and not self._poll_gap_reported:
                    out.append(
                        self._emit(
                            t_ns,
                            "POLL_GAP",
                            f"Gap of {gap_ms:.0f} ms between sdl_poll samples while racing",
                            gap_ms=round(gap_ms, 2),
                        )
                    )
            self._last_sdl_poll_ns = t_ns
            self._poll_gap_reported = False
            self.sdl = record
            out.extend(self._check_sdl_alignment(t_ns))
            out.extend(self._check_drive_alignment(t_ns))

        elif kind == "drive_poll":
            self.drive = record
            out.extend(self._check_drive_alignment(t_ns))

        elif kind == "rumble":
            self.last_rumble = record
            action = record.get("action", "")
            inst = int(record.get("instance", 0))
            ok = bool(record.get("ok", False))
            low = int(record.get("low", 0))
            high = int(record.get("high", 0))
            dur = int(record.get("duration_ms", 0))
            err = str(record.get("error", ""))
            if not ok:
                self.stats.rumble_fails += 1
                out.append(
                    self._emit(
                        t_ns,
                        "RUMBLE_FAIL",
                        f"Rumble {action} failed on device {inst}: {err or 'unknown error'}",
                        instance=inst,
                        action=action,
                        error=err,
                    )
                )
            elif action == "start" and (low > 0 or high > 0):
                self.stats.rumble_starts += 1
                self.active_rumble[inst] = {
                    "t_ns": t_ns,
                    "low": low,
                    "high": high,
                    "duration_ms": dur,
                    "reported": False,
                }
            elif action in ("stop", "close_stop") or (low == 0 and high == 0):
                self.stats.rumble_stops += 1
                self.active_rumble.pop(inst, None)

        elif kind == "hidraw_stat":
            max_gap = float(record.get("max_gap_ms", 0.0))
            dup_ms = float(record.get("dup_counter_ms", 0.0))
            if max_gap > self.stats.max_hidraw_gap_ms:
                self.stats.max_hidraw_gap_ms = max_gap
            if dup_ms > self.stats.max_hidraw_dup_counter_ms:
                self.stats.max_hidraw_dup_counter_ms = dup_ms
            if max_gap >= self.cfg.hidraw_gap_ms:
                out.append(
                    self._emit(
                        t_ns,
                        "HIDRAW_STALL",
                        f"Raw hidraw stall: max_gap={max_gap:.1f} ms dup_counter={dup_ms:.1f} ms",
                        max_gap_ms=round(max_gap, 2),
                        dup_counter_ms=round(dup_ms, 2),
                    )
                )
            elif dup_ms >= self.cfg.hidraw_freeze_ms:
                out.append(
                    self._emit(
                        t_ns,
                        "HIDRAW_COUNTER_FREEZE",
                        f"Controller packet counter frozen for {dup_ms:.1f} ms (max_gap={max_gap:.1f} ms)",
                        max_gap_ms=round(max_gap, 2),
                        dup_counter_ms=round(dup_ms, 2),
                    )
                )

        elif kind == "hidraw_holders":
            holders = list(record.get("holders", []))
            self.holders = holders
            key = tuple(sorted(int(h["pid"]) for h in holders))
            if len(key) > 1 and key != self._last_holders_key:
                desc = ", ".join(f"{h['pid']}:{h.get('comm', '?')}" for h in holders)
                out.append(
                    self._emit(
                        t_ns,
                        "HIDRAW_CONTENTION",
                        f"{len(holders)} processes hold {record.get('path', 'hidraw')} open: {desc}",
                        path=record.get("path", ""),
                        holders=holders,
                    )
                )
            self._last_holders_key = key

        elif kind == "event":
            ev = record.get("event", "")
            if ev == "drive_start":
                self.in_race = True
                self._last_sdl_poll_ns = None
                self._poll_gap_reported = False
            elif ev == "drive_end":
                out.extend(self._flag_unstopped_rumble(t_ns, "drive_end"))
                self.in_race = False
                self._last_sdl_poll_ns = None
                self._poll_gap_reported = False
            elif ev in ("focus_lost", "pause_enter"):
                out.extend(self._flag_unstopped_rumble(t_ns, ev))

        elif kind == "device":
            ev = record.get("event", "")
            inst = int(record.get("instance", 0))
            if ev in ("disconnected", "closed"):
                self.active_rumble.pop(inst, None)

        out.extend(self._check_rumble_timeouts(t_ns))
        return out


# ---------------------------------------------------------------------------
# Device discovery and DS4 stop-rumble helper
# ---------------------------------------------------------------------------


def _read_text(path: Path) -> str:
    try:
        return path.read_text(encoding="utf-8", errors="ignore").strip()
    except OSError:
        return ""


def find_hidraw_for_event(event_path: str) -> str | None:
    name = Path(event_path).name
    sys_event = Path("/sys/class/input") / name / "device"
    if not sys_event.exists():
        return None
    # Typical path: .../0003:054C:09CC.0007/input/input25 -> parent parent has hidraw/hidrawX
    for ancestor in (sys_event.resolve().parent, sys_event.resolve().parent.parent):
        hidraw_dir = ancestor / "hidraw"
        if hidraw_dir.is_dir():
            matches = sorted(p.name for p in hidraw_dir.iterdir() if p.name.startswith("hidraw"))
            if matches:
                return f"/dev/{matches[0]}"
    return None


def list_gamepad_devices() -> list[dict[str, Any]]:
    try:
        import evdev  # type: ignore[import-not-found]
    except ImportError:
        return []
    found: list[dict[str, Any]] = []
    for path in sorted(evdev.list_devices()):
        try:
            dev = evdev.InputDevice(path)
        except OSError:
            continue
        try:
            caps = dev.capabilities()
            keys = set(caps.get(EV_KEY, []))
            if 304 not in keys:  # BTN_SOUTH
                continue
            vid = f"{dev.info.vendor:04x}"
            pid = f"{dev.info.product:04x}"
            hidraw = find_hidraw_for_event(path)
            found.append(
                {
                    "event": path,
                    "hidraw": hidraw,
                    "name": dev.name,
                    "vendor": vid,
                    "product": pid,
                    "is_ds4": vid == "054c" and pid in ("05c4", "09cc"),
                }
            )
        finally:
            dev.close()
    found.sort(key=lambda d: (not d["is_ds4"], d["event"]))
    return found


def find_hidraw_holders(hidraw_path: str) -> list[dict[str, Any]]:
    holders: dict[int, str] = {}
    for entry in glob.glob("/proc/[0-9]*/fd/*"):
        try:
            target = os.readlink(entry)
        except OSError:
            continue
        if target != hidraw_path:
            continue
        parts = entry.split("/")
        if len(parts) < 3:
            continue
        try:
            pid = int(parts[2])
        except ValueError:
            continue
        if pid == os.getpid():
            continue
        if pid not in holders:
            holders[pid] = _read_text(Path(f"/proc/{pid}/comm")) or "?"
    return [{"pid": pid, "comm": holders[pid]} for pid in sorted(holders)]


def send_ds4_stop_rumble(hidraw_path: str) -> None:
    """Send a single DS4 USB output report 0x05 with rumble motors set to (0, 0)."""
    # Bit 0 of byte 1 enables rumble update only (leaves LED / flash untouched).
    report = bytearray(32)
    report[0] = 0x05
    report[1] = 0x01
    fd = os.open(hidraw_path, os.O_WRONLY)
    try:
        written = os.write(fd, report)
        if written != len(report):
            raise OSError(f"short write: {written}/{len(report)} bytes")
    finally:
        os.close(fd)


# ---------------------------------------------------------------------------
# Live capture session
# ---------------------------------------------------------------------------


class SessionRecorder:
    def __init__(
        self,
        session_path: Path,
        game_log_path: Path | None,
        event_path: str | None,
        hidraw_path: str | None,
        *,
        plain: bool = False,
        thresholds: Thresholds | None = None,
    ) -> None:
        self.session_path = session_path
        self.game_log_path = game_log_path
        self.event_path = event_path
        self.hidraw_path = hidraw_path
        self.plain = plain
        self.comparator = Comparator(thresholds)
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._out = session_path.open("a", encoding="utf-8")
        self._recent_anomalies: deque[Anomaly] = deque(maxlen=6)

    def close(self) -> None:
        self._stop.set()
        with self._lock:
            if not self._out.closed:
                self._out.flush()
                self._out.close()

    def _record(self, rec: dict[str, Any]) -> None:
        line = json.dumps(rec, separators=(",", ":"))
        with self._lock:
            if not self._out.closed:
                self._out.write(line + "\n")
                self._out.flush()
            anomalies = self.comparator.ingest(rec)
            for anomaly in anomalies:
                self._recent_anomalies.append(anomaly)
                if self.plain:
                    self._print_anomaly(anomaly)

    def _print_anomaly(self, anomaly: Anomaly) -> None:
        base = self.comparator.start_t_ns or anomaly.t_ns
        rel_s = (anomaly.t_ns - base) / 1_000_000_000.0
        print(f"[{rel_s:7.3f}s] {anomaly.code}: {anomaly.summary}", flush=True)

    def _evdev_loop(self) -> None:
        if not self.event_path:
            return
        try:
            import evdev  # type: ignore[import-not-found]
        except ImportError:
            self._record(
                {"t_ns": time.monotonic_ns(), "kind": "event", "event": "evdev_unavailable"}
            )
            return
        try:
            dev = evdev.InputDevice(self.event_path)
        except OSError as exc:
            self._record(
                {
                    "t_ns": time.monotonic_ns(),
                    "kind": "event",
                    "event": "evdev_open_failed",
                    "detail": str(exc),
                }
            )
            return
        try:
            abs_ranges: dict[int, tuple[int, int]] = {}
            abs_values: dict[int, int] = {}
            for code, info in dev.capabilities().get(EV_ABS, []):
                abs_ranges[code] = (info.min, info.max)
                abs_values[code] = info.value
            norm = EvdevNormalizer(abs_ranges)
            norm.seed(abs_values, set(dev.active_keys()))
            axes, btn = norm.snapshot()
            last_snap = (tuple(axes), btn)
            last_emit_ns = time.monotonic_ns()
            self._record(
                {"t_ns": last_emit_ns, "kind": "phys_evdev", "axes": axes, "buttons": btn}
            )
            while not self._stop.is_set():
                r, _, _ = select.select([dev.fd], [], [], 0.1)
                now_ns = time.monotonic_ns()
                if r:
                    try:
                        events = list(dev.read())
                    except OSError as exc:
                        if exc.errno in (errno.EAGAIN, errno.EWOULDBLOCK):
                            continue
                        self._record(
                            {
                                "t_ns": now_ns,
                                "kind": "event",
                                "event": "evdev_read_error",
                                "detail": str(exc),
                            }
                        )
                        break
                    for ev in events:
                        if ev.type in (EV_ABS, EV_KEY):
                            norm.apply_event(ev.type, ev.code, ev.value)
                        elif ev.type == EV_SYN and ev.code == SYN_REPORT:
                            axes, btn = norm.snapshot()
                            snap = (tuple(axes), btn)
                            if snap != last_snap or (now_ns - last_emit_ns) >= 250_000_000:
                                self._record(
                                    {
                                        "t_ns": time.monotonic_ns(),
                                        "kind": "phys_evdev",
                                        "axes": axes,
                                        "buttons": btn,
                                    }
                                )
                                last_snap = snap
                                last_emit_ns = time.monotonic_ns()
                elif (now_ns - last_emit_ns) >= 250_000_000:
                    axes, btn = norm.snapshot()
                    self._record({"t_ns": now_ns, "kind": "phys_evdev", "axes": axes, "buttons": btn})
                    last_emit_ns = now_ns
        finally:
            dev.close()

    def _hidraw_loop(self) -> None:
        if not self.hidraw_path:
            return
        try:
            fd = os.open(self.hidraw_path, os.O_RDONLY | os.O_NONBLOCK)
        except OSError as exc:
            self._record(
                {
                    "t_ns": time.monotonic_ns(),
                    "kind": "event",
                    "event": "hidraw_open_failed",
                    "detail": str(exc),
                }
            )
            return
        try:
            last_pkt_ns: int | None = None
            last_summary_ns = time.monotonic_ns()
            max_gap_ms = 0.0
            last_counter: int | None = None
            dup_since_ns: int | None = None
            max_dup_ms = 0.0
            packets = 0
            while not self._stop.is_set():
                r, _, _ = select.select([fd], [], [], 0.1)
                now_ns = time.monotonic_ns()
                if r:
                    read_error = False
                    for _ in range(64):
                        try:
                            data = os.read(fd, 64)
                        except OSError as exc:
                            if exc.errno in (errno.EAGAIN, errno.EWOULDBLOCK):
                                break
                            self._record(
                                {
                                    "t_ns": time.monotonic_ns(),
                                    "kind": "event",
                                    "event": "hidraw_read_error",
                                    "detail": str(exc),
                                }
                            )
                            read_error = True
                            break
                        if not data:
                            continue
                        pkt_ns = time.monotonic_ns()
                        packets += 1
                        if last_pkt_ns is not None:
                            gap_ms = _ns_to_ms(pkt_ns - last_pkt_ns)
                            if gap_ms > max_gap_ms:
                                max_gap_ms = gap_ms
                        last_pkt_ns = pkt_ns
                        # DS4 USB input report 0x01 carries a 6-bit packet counter in byte[7] >> 2.
                        if data[0] == 0x01 and len(data) >= 8:
                            counter = data[7] >> 2
                            if last_counter is not None and counter == last_counter:
                                if dup_since_ns is None:
                                    dup_since_ns = pkt_ns
                                else:
                                    dup_ms = _ns_to_ms(pkt_ns - dup_since_ns)
                                    if dup_ms > max_dup_ms:
                                        max_dup_ms = dup_ms
                            else:
                                last_counter = counter
                                dup_since_ns = None
                    if read_error:
                        break
                    now_ns = time.monotonic_ns()
                if (now_ns - last_summary_ns) >= 1_000_000_000:
                    self._record(
                        {
                            "t_ns": now_ns,
                            "kind": "hidraw_stat",
                            "path": self.hidraw_path,
                            "packets": packets,
                            "max_gap_ms": round(max_gap_ms, 2),
                            "dup_counter_ms": round(max_dup_ms, 2),
                        }
                    )
                    last_summary_ns = now_ns
                    max_gap_ms = 0.0
                    max_dup_ms = 0.0
                    packets = 0
        finally:
            os.close(fd)

    def _holders_loop(self) -> None:
        if not self.hidraw_path:
            return
        last_key: tuple[int, ...] | None = None
        while not self._stop.is_set():
            holders = find_hidraw_holders(self.hidraw_path)
            key = tuple(int(h["pid"]) for h in holders)
            if key != last_key:
                self._record(
                    {
                        "t_ns": time.monotonic_ns(),
                        "kind": "hidraw_holders",
                        "path": self.hidraw_path,
                        "holders": holders,
                    }
                )
                last_key = key
            self._stop.wait(1.0)

    def _game_log_loop(self) -> None:
        if not self.game_log_path:
            return
        offset = 0
        partial = ""
        while not self._stop.is_set():
            if not self.game_log_path.exists():
                self._stop.wait(0.05)
                continue
            try:
                with self.game_log_path.open("r", encoding="utf-8", errors="replace") as handle:
                    handle.seek(offset)
                    chunk = handle.read()
                    offset = handle.tell()
            except OSError:
                self._stop.wait(0.05)
                continue
            if not chunk:
                self._stop.wait(0.02)
                continue
            data = partial + chunk
            lines = data.split("\n")
            partial = lines.pop()
            for line in lines:
                line = line.strip()
                if not line:
                    continue
                try:
                    rec = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if isinstance(rec, dict):
                    self._record(rec)

    def _dashboard_line(self) -> str:
        with self._lock:
            now_ns = time.monotonic_ns()
            for anomaly in self.comparator.check_timers(now_ns):
                self._recent_anomalies.append(anomaly)
            c = self.comparator
            p_str = "waiting"
            if c.phys:
                ax = c.phys.get("axes", [0.0] * 6)
                p_str = (
                    f"LX={ax[0]:+.2f} LY={ax[1]:+.2f} LT={ax[4]:.2f} RT={ax[5]:.2f} "
                    f"BTN={_fmt_buttons(int(c.phys.get('buttons', 0)))}"
                )
            s_str = "waiting"
            if c.sdl:
                ax = c.sdl.get("axes", [0.0] * 6)
                age = _ns_to_ms(max(0, now_ns - int(c.sdl.get("t_ns", now_ns))))
                s_str = (
                    f"LX={ax[0]:+.2f} LY={ax[1]:+.2f} LT={ax[4]:.2f} RT={ax[5]:.2f} "
                    f"BTN={_fmt_buttons(int(c.sdl.get('buttons', 0)))} id={c.sdl.get('instance')} age={age:.0f}ms"
                )
            d_str = "waiting"
            if c.drive:
                d_str = (
                    f"steer={c.drive.get('steer', 0):+.2f} thr={c.drive.get('throttle', 0):.2f} "
                    f"brk={c.drive.get('brake', 0):.2f} focus={int(bool(c.drive.get('focused')))} "
                    f"held=0x{int(c.drive.get('held_axes', 0)):x}/0x{int(c.drive.get('held_buttons', 0)):x} "
                    f"car=({c.drive.get('ctrl_steer', 0):+.2f},{c.drive.get('ctrl_throttle', 0):.2f})"
                )
            rum_str = "idle"
            if c.active_rumble:
                inst, info = next(iter(c.active_rumble.items()))
                rum_str = f"ON id={inst} low={info['low']} high={info['high']} dur={info['duration_ms']}ms"
            elif c.last_rumble:
                lr = c.last_rumble
                rum_str = f"{lr.get('action')} ok={lr.get('ok')} low={lr.get('low')} high={lr.get('high')}"
            holders_str = ", ".join(f"{h['pid']}:{h.get('comm', '?')}" for h in c.holders) or "none"
            lines = [
                f"MCR Gamepad Monitor | session: {self.session_path}",
                f"  evdev ({self.event_path or '-'}): {p_str}",
                f"  SDL   (game): {s_str}",
                f"  Drive (game): {d_str}",
                f"  Rumble: {rum_str} | hidraw ({self.hidraw_path or '-'}) holders: {holders_str}",
                f"  Anomalies: {sum(c.stats.anomaly_counts.values())} {dict(c.stats.anomaly_counts)}",
            ]
            for a in self._recent_anomalies:
                base = c.start_t_ns or a.t_ns
                lines.append(f"    [{(a.t_ns - base) / 1e9:7.3f}s] {a.code}: {a.summary}")
            return "\n".join(lines)

    def start_threads(self) -> list[threading.Thread]:
        targets = [self._evdev_loop, self._hidraw_loop, self._holders_loop, self._game_log_loop]
        threads = [threading.Thread(target=fn, daemon=True) for fn in targets]
        for t in threads:
            t.start()
        return threads

    def render_loop(
        self,
        proc: subprocess.Popen[bytes] | None,
        duration_s: float | None,
        refresh_ms: int = 250,
    ) -> int:
        end_ns = int(time.monotonic_ns() + duration_s * 1e9) if duration_s is not None else None
        is_tty = sys.stdout.isatty() and not self.plain
        sleep_s = max(0.05, refresh_ms / 1000.0)
        try:
            while not self._stop.is_set():
                if proc is not None and proc.poll() is not None:
                    # Drain trailing game log records briefly.
                    time.sleep(0.2)
                    break
                if end_ns is not None and time.monotonic_ns() >= end_ns:
                    break
                if is_tty:
                    text = self._dashboard_line()
                    sys.stdout.write("\x1b[2J\x1b[H" + text + "\n")
                    sys.stdout.flush()
                else:
                    with self._lock:
                        for anomaly in self.comparator.check_timers(time.monotonic_ns()):
                            self._recent_anomalies.append(anomaly)
                            self._print_anomaly(anomaly)
                time.sleep(sleep_s)
        except KeyboardInterrupt:
            pass
        return proc.returncode if proc is not None and proc.returncode is not None else 0


def format_report(comparator: Comparator, max_timeline: int = 25) -> str:
    st = comparator.stats
    lines = [
        "=== Gamepad Comparison Summary ===",
        f"Physical transitions:   {st.phys_transitions}",
        f"Max phys->SDL latency:  {st.max_phys_to_sdl_ms:.2f} ms",
        f"Max phys->game latency: {st.max_phys_to_game_ms:.2f} ms",
        f"Max hidraw gap:         {st.max_hidraw_gap_ms:.2f} ms",
        f"Max hidraw dup counter: {st.max_hidraw_dup_counter_ms:.2f} ms",
        f"Rumble starts/stops/fail: {st.rumble_starts}/{st.rumble_stops}/{st.rumble_fails}",
        f"Total anomalies:        {sum(st.anomaly_counts.values())}",
    ]
    for code, count in sorted(st.anomaly_counts.items()):
        lines.append(f"  {code}: {count}")
    if comparator.anomalies:
        lines.append("--- Anomaly Timeline ---")
        base = comparator.start_t_ns or comparator.anomalies[0].t_ns
        for anomaly in comparator.anomalies[:max_timeline]:
            rel_s = (anomaly.t_ns - base) / 1_000_000_000.0
            lines.append(f"  [{rel_s:8.3f}s] {anomaly.code}: {anomaly.summary}")
        if len(comparator.anomalies) > max_timeline:
            lines.append(f"  ... ({len(comparator.anomalies) - max_timeline} more)")
    return "\n".join(lines)


def iter_jsonl(path: Path) -> Iterator[dict[str, Any]]:
    with path.open("r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            line = line.strip()
            if not line:
                continue
            try:
                rec = json.loads(line)
            except json.JSONDecodeError:
                continue
            if isinstance(rec, dict):
                yield rec


def _resolve_devices(args: argparse.Namespace) -> tuple[str | None, str | None]:
    event_path = getattr(args, "event", None)
    hidraw_path = getattr(args, "hidraw", None)
    if getattr(args, "no_hidraw", False):
        hidraw_path = None
    if not event_path:
        devices = list_gamepad_devices()
        if devices:
            event_path = devices[0]["event"]
            if not hidraw_path and not getattr(args, "no_hidraw", False):
                hidraw_path = devices[0]["hidraw"]
    elif not hidraw_path and not getattr(args, "no_hidraw", False):
        hidraw_path = find_hidraw_for_event(event_path)
    return event_path, hidraw_path


def _make_session_dir(out_dir: str | None) -> Path:
    if out_dir:
        path = Path(out_dir)
    else:
        stamp = time.strftime("%Y%m%d-%H%M%S")
        path = REPO_ROOT / "out" / "gamepad-diag" / stamp
    path.mkdir(parents=True, exist_ok=True)
    return path


def cmd_list(_: argparse.Namespace) -> int:
    devices = list_gamepad_devices()
    if not devices:
        print("No gamepad evdev devices found.")
        return 1
    for dev in devices:
        tag = " [DS4]" if dev["is_ds4"] else ""
        print(
            f"{dev['event']}  hidraw={dev['hidraw'] or '-'}  "
            f"{dev['vendor']}:{dev['product']}  {dev['name']}{tag}"
        )
    return 0


def cmd_stop_rumble(args: argparse.Namespace) -> int:
    hidraw_path = args.hidraw
    if not hidraw_path:
        devices = [d for d in list_gamepad_devices() if d["is_ds4"] and d["hidraw"]]
        if not devices:
            print("No DS4 hidraw device detected; pass --hidraw /dev/hidrawX.", file=sys.stderr)
            return 1
        hidraw_path = devices[0]["hidraw"]
    send_ds4_stop_rumble(hidraw_path)
    print(f"Sent DS4 stop-rumble report (0x05) to {hidraw_path}.")
    return 0


def cmd_analyze(args: argparse.Namespace) -> int:
    path = Path(args.session)
    if not path.is_file():
        print(f"Session file not found: {path}", file=sys.stderr)
        return 2
    comp = Comparator()
    records = list(iter_jsonl(path))
    records.sort(key=lambda r: int(r.get("t_ns", 0)))
    for rec in records:
        comp.ingest(rec)
    print(format_report(comp, max_timeline=args.max_events))
    return 0


def cmd_watch(args: argparse.Namespace) -> int:
    session_dir = _make_session_dir(args.out_dir)
    session_path = session_dir / "session.jsonl"
    game_log = Path(args.game_log) if args.game_log else None
    event_path, hidraw_path = _resolve_devices(args)
    recorder = SessionRecorder(
        session_path, game_log, event_path, hidraw_path, plain=args.plain
    )
    threads = recorder.start_threads()
    try:
        rc = recorder.render_loop(None, args.duration, refresh_ms=args.refresh_ms)
    finally:
        recorder.close()
        for t in threads:
            t.join(timeout=1.0)
    print(format_report(recorder.comparator))
    print(f"Session saved to {session_path}")
    return rc


def cmd_run(args: argparse.Namespace) -> int:
    game_bin = Path(args.game_bin) if args.game_bin else _default_game_bin()
    if not game_bin.exists():
        print(f"Game binary not found: {game_bin}", file=sys.stderr)
        print(
            'Build it first with: cmake --preset release -DMCR_ENABLE_GAMEPAD_DIAG=ON '
            '-B build/release-diag && cmake --build build/release-diag --target mini-car-racing',
            file=sys.stderr,
        )
        return 2
    session_dir = _make_session_dir(args.out_dir)
    session_path = session_dir / "session.jsonl"
    game_log = session_dir / "game.jsonl"
    event_path, hidraw_path = _resolve_devices(args)

    cmd = [str(game_bin)]
    extra = list(args.game_args or [])
    if extra and extra[0] == "--":
        extra = extra[1:]
    if not extra:
        data_dir = Path(args.data) if args.data else _default_data_dir()
        if data_dir and data_dir.is_dir():
            cmd.extend(["--data", str(data_dir)])
        cmd.extend(["--experience", "enhanced", "--progress", "classic"])
    else:
        cmd.extend(extra)

    env = os.environ.copy()
    env["MCR_GAMEPAD_DIAG_LOG"] = str(game_log)
    if args.no_hidapi:
        env["SDL_JOYSTICK_HIDAPI"] = "0"
    if args.no_ps4_hidapi:
        env["SDL_JOYSTICK_HIDAPI_PS4"] = "0"

    recorder = SessionRecorder(
        session_path, game_log, event_path, hidraw_path, plain=args.plain
    )
    threads = recorder.start_threads()
    proc: subprocess.Popen[bytes] | None = None
    try:
        proc = subprocess.Popen(cmd, env=env)
        rc = recorder.render_loop(proc, args.duration, refresh_ms=args.refresh_ms)
    finally:
        if proc is not None and proc.poll() is None:
            proc.send_signal(signal.SIGTERM)
            try:
                proc.wait(timeout=3.0)
            except subprocess.TimeoutExpired:
                proc.kill()
        recorder.close()
        for t in threads:
            t.join(timeout=1.0)
    print(format_report(recorder.comparator))
    print(f"Session saved to {session_path}")
    print(f"Game log saved to {game_log}")
    if not game_log.exists() or game_log.stat().st_size == 0:
        print(
            "Note: game.jsonl is empty; rebuild mini-car-racing with "
            "-DMCR_ENABLE_GAMEPAD_DIAG=ON to capture in-game SDL/drive telemetry."
        )
    return rc


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)

    p_list = sub.add_parser("list", help="List detected gamepad devices")
    p_list.set_defaults(func=cmd_list)

    p_stop = sub.add_parser("stop-rumble", help="Send DS4 stop-rumble report 0x05")
    p_stop.add_argument("--hidraw", help="Target /dev/hidrawX (auto-detected for DS4)")
    p_stop.set_defaults(func=cmd_stop_rumble)

    p_analyze = sub.add_parser("analyze", help="Analyze a recorded session.jsonl")
    p_analyze.add_argument("session", help="Path to session.jsonl")
    p_analyze.add_argument("--max-events", type=int, default=40, help="Max timeline lines to print")
    p_analyze.set_defaults(func=cmd_analyze)

    def add_monitor_args(p: argparse.ArgumentParser) -> None:
        p.add_argument("--event", help="Path to /dev/input/eventX (auto-detected)")
        p.add_argument("--hidraw", help="Path to /dev/hidrawX (auto-detected)")
        p.add_argument("--no-hidraw", action="store_true", help="Disable passive hidraw reader")
        p.add_argument("--out-dir", help="Output directory for session.jsonl")
        p.add_argument("--plain", action="store_true", help="Print anomalies as lines instead of live redraw")
        p.add_argument("--refresh-ms", type=int, default=250, help="Dashboard redraw / timer check interval in ms (default: 250)")
        p.add_argument("--duration", type=float, help="Stop after N seconds")

    p_watch = sub.add_parser("watch", help="Monitor physical input and an external MCR_GAMEPAD_DIAG_LOG")
    p_watch.add_argument("--game-log", help="Path to game.jsonl written via MCR_GAMEPAD_DIAG_LOG")
    add_monitor_args(p_watch)
    p_watch.set_defaults(func=cmd_watch)

    p_run = sub.add_parser("run", help="Launch mini-car-racing with diagnostics and monitor live")
    p_run.add_argument("--game-bin", help="Path to mini-car-racing binary (default: build/release-diag, build/release, or build/dev)")
    p_run.add_argument("--data", help="Path to original game data folder (optional; falls back to MCR_DATA_DIR or extracted/asphalt-duell)")
    p_run.add_argument("--no-hidapi", action="store_true", help="Set SDL_JOYSTICK_HIDAPI=0")
    p_run.add_argument("--no-ps4-hidapi", action="store_true", help="Set SDL_JOYSTICK_HIDAPI_PS4=0")
    add_monitor_args(p_run)
    p_run.add_argument("game_args", nargs=argparse.REMAINDER, help="Extra arguments passed after --")
    p_run.set_defaults(func=cmd_run)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    return int(args.func(args))


if __name__ == "__main__":
    raise SystemExit(main())
