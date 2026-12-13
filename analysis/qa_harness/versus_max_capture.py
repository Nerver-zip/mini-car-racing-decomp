"""Full-grid Easy replay of the first straight after garage purchases."""
import argparse
import hashlib
import json
from pathlib import Path

from . import fun_capture as fc, versus_capture as vc
from .drive_oracle import DEFAULT_DAT, verify_dat
from .state_oracle import compare
from .circuit_launch import decode_launch, FIELDS, native_rows, reference

NAME = "versus-forward-max"
END = 480
# Frozen from mcr_versus_tracks, seed 10000, model 0, upgrades 5/5/0.
SPANS = ((360, 378, 1), (378, 390, 5), (390, 408, 1), (408, 414, 5),
         (414, 426, 9), (426, 432, 1), (432, 438, 5), (438, 444, 1),
         (444, 450, 9), (450, 456, 1), (456, 462, 5), (462, 468, 1),
         (468, 474, 9), (474, 480, 1), (480, 486, 5))


def plan(_, shim):
    contract, config = vc.plan("cpu-gear", shim)
    route = contract["route"]
    del route[7]  # Keep the seven-computer default.
    del route[-2:]
    route.append([142, 170, 441])  # Upgrade
    route.extend([148 + 3*i, 203, 193] for i in range(5))
    route.extend([163 + 3*i, 184, 106] for i in range(5))
    route += [[179, 596, 456], [186, 55, 440], [194, 443, 449]]
    config = config[:config.index("FUN_TRACE=")]
    config = config.replace("MAX_SIM_TICKS=970", f"MAX_SIM_TICKS={END+10}")
    config = config.replace("FUN_ORACLE_END=960", f"FUN_ORACLE_END={END}")
    config += "".join(f"KEY={start}:{stop}:0x{mask:02x}\n" for start, stop, mask in SPANS)
    contract.update(schema="mcr.versus-forward-max.v1", end=END, computer_count=7,
                    menu_frames=[127, 177], config_sha256=hashlib.sha256(config.encode("ascii")).hexdigest())
    return contract, config


def load(root):
    m, io = vc.validate_observation(NAME, root, plan, (*vc.CHANNELS, "controller.bin"))
    frames, _ = decode_launch(io, END, SPANS, 0)
    return m, frames


def check(native, dat):
    verify_dat(dat)
    a, first = load(vc.DIRECTORY / NAME)
    b, other = load(vc.DIRECTORY / (NAME + "-repeat"))
    fc.require(a["evidence_dir"] != b["evidence_dir"] and
               a["plan_sha256"] == b["plan_sha256"], "expected independent identical plans")
    repeat = compare(FIELDS, reference(first), reference(other), expected=END+1, strict=True)
    options = ["--computers", "7", "--money", "162000", "--upgrade", "5", "--armor", "0"]
    live = compare(FIELDS, reference(first), native_rows(native, dat, options, END, SPANS),
                   expected=END+1, strict=False)
    return dict(schema="mcr.versus-forward-max.v1", original_repeat=repeat, live=live,
                status="PASS" if repeat["status"] == live["status"] == "PASS" else "DIVERGED")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("capture", "observe", "check"))
    parser.add_argument("--second", action="store_true")
    parser.add_argument("--local", action="store_true")
    parser.add_argument("--native", type=Path, default=Path("build/core/mcr_versus_tracks"))
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    args = parser.parse_args()
    if args.action == "check":
        if args.local and (not args.dat.is_file() or any(
                not (vc.DIRECTORY / (NAME + suffix) / "manifest.json").is_file()
                for suffix in ("", "-repeat"))):
            print("SKIP missing local DAT or full-grid captures")
            return 77
        report = check(args.native, args.dat)
        print(json.dumps(report, indent=2))
        return 0 if report["status"] == "PASS" else 1
    root = vc.DIRECTORY / (NAME + ("-repeat" if args.second else ""))
    if args.action == "capture":
        vc.capture_observation(root, *plan(NAME, fc.digest(vc.SHIM_DLL)), timeout=570)
    m, frames = load(root)
    frame = frames[453+2]
    print(json.dumps(dict(run=Path(m["evidence_dir"]).name, evidence_class="observation-only",
                          xyz=[frame.car(0, offset, "d") for offset in (0x6f8, 0x700, 0x708)],
                          crossing=frame.car(0, 0xad0, "B"), ticks=frame.car(0, 0xa18),
                          max_ticks=max(f.car(0, 0xa18) for f in frames[1:])), indent=2))


if __name__ == "__main__":
    raise SystemExit(main())
