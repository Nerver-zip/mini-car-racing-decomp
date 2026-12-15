"""The full-grid forward launch that triggered the retired nearest-line rule."""
import argparse
from pathlib import Path
import subprocess

from .drive_oracle import DEFAULT_DAT, verify_dat
from .fun_capture import require


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", type=Path, required=True)
    parser.add_argument("--dat", type=Path, default=DEFAULT_DAT)
    parser.add_argument("--local", action="store_true")
    args = parser.parse_args()
    if args.local and not args.dat.is_file():
        print("Missing local DAT for the full-grid launch")
        return 77
    verify_dat(args.dat)
    for money, armor in ((160000, 0), (162000, 0), (162000, 5)):
        result = subprocess.run([
            args.native, args.dat, "--course", "0", "--computers", "7", "--money", str(money),
            "--upgrade", "5", "--armor", str(armor), "--sample-direction", "453",
        ], text=True, capture_output=True, timeout=120, check=True)
        sample, = (line for line in result.stderr.splitlines() if " tick=453 driver=0 " in line)
        row = dict(pair.split("=") for pair in sample.split())
        for key, expected in dict(tick=453, driver=0, segment=2, lap=0, cp=0,
                                  keys=1, flag=1, count=0).items():
            require(int(row[key]) == expected, f"{money} {armor} {key}: {row}")
        require(float(row["along"]) > 3.0, f"lost forward motion: {row}")
        print(f"PASS money={money} armor={armor}", sample)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
