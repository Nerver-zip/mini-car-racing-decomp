#!/usr/bin/env python3
"""Compare original purchased-upgrade runs with native from_model_index (MCR-13).

Reads manifest.json of each run under analysis/raw/qa-harness/<run>/ (written by
fun_upgrade_runtime.py), builds the native dump tool when needed, and prints a
Markdown table of observed-versus-native bit patterns for top speed (+0x848),
drag (+0x850), roll (+0x858), acceleration (+0x868), max health (+0x904) and
nominal speed (+0xaa8). The native side is OriginalVehicleParameters::from_model_index
with the run's requested model and levels.

Usage:
  upgrade_runtime_compare.py RUN_DIR [RUN_DIR ...] [--json OUT]
"""

from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BIN = ROOT / "analysis/raw/qa-harness/bin/upgrade_native_dump"
SRC = HERE / "upgrade_native_dump.cpp"
RUN_ROOT = ROOT / "analysis/raw/qa-harness"


def build_native() -> None:
    if BIN.is_file() and BIN.stat().st_mtime >= SRC.stat().st_mtime:
        return
    BIN.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["c++", "-std=c++20", "-O1", "-I" + str(ROOT / "include"), "-o", str(BIN), str(SRC),
         str(ROOT / "build/dev/libmcr_vehicle_simulation.a"), str(ROOT / "build/dev/libmcr_core.a")],
        check=True,
    )


def native_row(model: int, engine: int, tire: int, armor: int) -> dict:
    out = subprocess.run([str(BIN)], input=f"{model} {engine} {tire} {armor}\n", text=True,
                         capture_output=True, check=True).stdout.split()
    return {
        "top_bits": out[4], "accel_bits": out[5], "max_health": int(out[6]),
        "nominal_bits": out[7], "drag_bits": out[8], "roll_bits": out[9],
    }


def observed_bits(obs: dict) -> dict:
    return {
        "top_bits": f"{struct.unpack('<Q', struct.pack('<d', obs['top_speed_848']))[0]:016x}",
        "accel_bits": f"{obs['accel_868_bits']:08x}",
        "max_health": obs["max_health_904"],
        "nominal_bits": f"{obs['nominal_aa8_bits']:08x}",
        "drag_bits": f"{struct.unpack('<Q', struct.pack('<d', obs['drag_850']))[0]:016x}",
        "roll_bits": f"{struct.unpack('<Q', struct.pack('<d', obs['roll_858']))[0]:016x}",
    }


FIELDS = ("top_bits", "accel_bits", "max_health", "nominal_bits", "drag_bits", "roll_bits")
# Time Trial has no garage. The observed car carries engine 2, tire 2, armor 0 in
# every captured Time Trial run (MCR-13-UPGRADE-FORMULAS.md, "Time Trial"). The
# requested model is not necessarily the model that was entered, so the observed
# bytes are matched against every model at this loadout.
TIME_TRIAL_LOADOUT = (2, 2, 0)


def compare_run(run_dir: Path) -> dict:
    manifest = json.loads((run_dir / "manifest.json").read_text(encoding="utf-8"))
    req = manifest["requested"]
    obs = manifest.get("observed")
    if obs is None:
        return {"run": run_dir.name, "status": manifest.get("status"), "fields": None}
    seen = observed_bits(obs)
    time_trial = manifest.get("mode") == "time_trial"
    model_hits: list[int] = []
    if time_trial:
        engine, tire, armor = TIME_TRIAL_LOADOUT
        model_hits = [m for m in range(8)
                      if all(native_row(m, engine, tire, armor)[k] == seen[k] for k in FIELDS)]
        # Compare against the single model that matches every field, else the request.
        model = model_hits[0] if len(model_hits) == 1 else req["model"]
        native = native_row(model, engine, tire, armor)
        loadout = {"model": model, "motor": engine, "tires": tire, "armor": armor}
    else:
        native = native_row(req["model"], req["motor"], req["tires"], req["armor"])
        loadout = req
    fields = {}
    for key in FIELDS:
        fields[key] = {"observed": seen[key], "native": native[key], "match": seen[key] == native[key]}
    result = {
        "run": run_dir.name,
        "mode": manifest.get("mode", "ctf_garage"),
        "requested": req,
        "compared_against": loadout,
        "status": "compared",
        "fields": fields,
        "all_match": all(f["match"] for f in fields.values()),
        "armor_level_ac0": obs["armor_level_ac0"],
        "divisor_8b8": obs["divisor_8b8"],
        "upgrade_car_sha256": manifest.get("upgrade_car_sha256"),
    }
    if time_trial:
        result["native_models_matching_observed"] = model_hits
        result["requested_model_matches"] = req["model"] in model_hits
    return result


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("runs", nargs="+")
    ap.add_argument("--json", default="")
    args = ap.parse_args()
    build_native()
    results = []
    for name in args.runs:
        path = Path(name)
        run_dir = path if path.is_dir() else RUN_ROOT / name
        results.append(compare_run(run_dir))
    print("| Run | Model | Motor/Tire/Armor | Top (obs = native) | Accel | Max health | Nominal | Drag | Roll | All match |")
    print("| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |")
    for r in results:
        if r["fields"] is None:
            print(f"| {r['run']} | - | - | not captured ({r['status']}) | | | | | | no |")
            continue
        q = r["compared_against"]
        f = r["fields"]
        if r["mode"] == "time_trial":
            model_cell = f"{r['requested']['model']} requested, native {q['model']} matched"
            levels_cell = "TT 2/2/0 (no garage)"
        else:
            model_cell = str(q["model"])
            levels_cell = f"{q['motor']}/{q['tires']}/{q['armor']}"
        print(f"| {r['run']} | {model_cell} | {levels_cell} | "
              f"{f['top_bits']['observed']} vs {f['top_bits']['native']} | "
              f"{f['accel_bits']['observed']} vs {f['accel_bits']['native']} | "
              f"{f['max_health']['observed']} vs {f['max_health']['native']} | "
              f"{f['nominal_bits']['observed']} vs {f['nominal_bits']['native']} | "
              f"{f['drag_bits']['observed']} vs {f['drag_bits']['native']} | "
              f"{f['roll_bits']['observed']} vs {f['roll_bits']['native']} | "
              f"{'yes' if r['all_match'] else 'no'} |")
    if args.json:
        Path(args.json).write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
