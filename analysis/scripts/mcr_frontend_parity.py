#!/usr/bin/env python3
"""Compare cached original English frontend captures with cached native ones.

Reads analysis/qa_harness/frontend_references.json. Needs neither Wine nor the
native executable: native frames come from earlier mcr-frontend-scenario.py runs.
Frames are never masked, shifted, or scaled.
"""

import argparse
import hashlib
import json
from pathlib import Path
import sys

try:
    from PIL import Image
except ImportError:  # pragma: no cover - reported by main
    Image = None


ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / "analysis/qa_harness/frontend_references.json"
FRAME = (640, 480)


def load_manifest(path: Path) -> dict:
    manifest = json.loads(path.read_text())
    seen = set()
    for entry in manifest["entries"]:
        identifier = entry["id"]
        if identifier in seen or Path(identifier).name != identifier:
            raise ValueError(f"duplicate or unsafe entry id: {identifier}")
        seen.add(identifier)
        original = Path(entry["original"]["path"])
        if original.is_absolute() or ".." in original.parts or \
                original.parts[:2] != ("analysis", "raw"):
            raise ValueError(f"{identifier}: original must be under analysis/raw")
        crop = entry["original"]["crop"]
        if len(crop) != 4 or tuple(crop[2:]) != FRAME or min(crop[:2]) < 0:
            raise ValueError(f"{identifier}: crop must be [x, y, 640, 480]")
        if len(entry["original"]["sha256"]) != 64:
            raise ValueError(f"{identifier}: sha256 is required")
        for name, (x, y, width, height) in entry["regions"].items():
            if min(x, y) < 0 or min(width, height) <= 0 or \
                    x + width > FRAME[0] or y + height > FRAME[1]:
                raise ValueError(f"{identifier}: region {name} leaves the frame")
        if entry["native"] is None and not entry.get("unreachable_reason"):
            raise ValueError(f"{identifier}: unreachable entry needs a reason")
    return manifest


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def find_native(scenarios: Path, scenario: str, capture: str,
                expected_scenario: dict) -> Path | None:
    """Newest successful capture of a named scenario checkpoint."""
    runs = sorted((scenarios / scenario).glob(f"*/{capture}.bmp"),
                  key=lambda path: path.parent.name, reverse=True)
    for path in runs:
        # A capture can be written well before a later checkpoint fails.
        # Only a completed run with an intact capture is usable evidence.
        try:
            marker = json.loads((path.parent / "success.json").read_text())
            metadata_path = path.parent / "metadata.json"
            metadata = json.loads(metadata_path.read_text())
            if (metadata.get("scenario") == expected_scenario
                    and marker.get("schema") == 1 and marker.get("status") == "passed"
                    and marker.get("scenario") == scenario
                    and marker.get("metadata_sha256") == sha256(metadata_path)
                    and marker.get("captures", {}).get(path.name) == sha256(path)):
                return path
        except (OSError, ValueError, AttributeError, TypeError):
            continue
    return None


def load_original(path: Path, crop: list) -> "Image.Image":
    x, y, width, height = crop
    image = Image.open(path).convert("RGB")
    if x + width > image.width or y + height > image.height:
        raise ValueError(f"crop exceeds original capture: {path}")
    return image.crop((x, y, x + width, y + height))


def mismatch_percent(metrics: dict) -> float:
    return 100.0 * (metrics["pixels"] - metrics["exact_rgb565"]) / metrics["pixels"]


def evaluate(manifest: dict, root: Path, scenarios: Path, output: Path) -> dict:
    from compare_frontend_frames import compare_images, write_comparison_images
    results, skipped = [], []
    for entry in manifest["entries"]:
        identifier = entry["id"]

        def skip(reason):
            skipped.append({"id": identifier, "screen": entry["screen"],
                            "reason": reason})

        original_path = root / entry["original"]["path"]
        if not original_path.is_file():
            skip("original reference missing")
            continue
        if sha256(original_path) != entry["original"]["sha256"]:
            raise ValueError(f"{identifier}: original sha256 mismatch")
        if entry["native"] is None:
            skip("native unreachable: " + entry["unreachable_reason"])
            continue
        scenario_name = entry["native"]["scenario"]
        scenario_path = root / "analysis/qa_harness/scenarios" / (scenario_name + ".json")
        try:
            current_scenario = json.loads(scenario_path.read_text())
            if current_scenario.get("name") != scenario_name:
                raise ValueError("scenario name mismatch")
        except (OSError, ValueError, TypeError, AttributeError):
            skip("current scenario missing or invalid: " + scenario_name)
            continue
        native_path = find_native(scenarios, scenario_name,
                                  entry["native"]["capture"], current_scenario)
        if native_path is None:
            skip("no intact capture from a completed run of the current scenario; rerun " +
                 entry["native"]["scenario"])
            continue
        original = load_original(original_path, entry["original"]["crop"])
        native = Image.open(native_path).convert("RGB")
        if native.size != FRAME:
            skip(f"native capture is {native.size}, expected {FRAME}")
            continue
        destination = output / identifier
        write_comparison_images(original, native, destination)
        regions = {"full": compare_images(original, native)}
        for name, (x, y, width, height) in entry["regions"].items():
            box = (x, y, x + width, y + height)
            regions[name] = compare_images(original.crop(box), native.crop(box))
        metadata_path = native_path.parent / "metadata.json"
        metadata = json.loads(metadata_path.read_text()) if metadata_path.is_file() else {}
        results.append({
            "id": identifier, "screen": entry["screen"],
            "original": entry["original"]["path"],
            "native": str(native_path.relative_to(root))
            if native_path.is_relative_to(root) else str(native_path),
            "native_sha256": sha256(native_path),
            "native_executable_sha256": metadata.get("native_executable_sha256"),
            "fixed_preview_phase": metadata.get("fixed_preview_phase"),
            "phase": entry.get("phase"), "notes": entry.get("notes"),
            "regions": regions})
    results.sort(key=lambda item: (-mismatch_percent(item["regions"]["full"]),
                                   -item["regions"]["full"]["mean_absolute_rgb_error"],
                                   item["id"]))
    return {"results": results, "skipped": skipped}


def markdown(report: dict) -> str:
    lines = ["# Frontend parity (worst first)", "",
             "Mismatch is the share of pixels differing after RGB565 reduction; "
             "MAE is the mean absolute RGB error.", "",
             "| # | id | screen | full mismatch % | full MAE | regions (mismatch %) | phase |",
             "| - | - | - | - | - | - | - |"]
    for index, item in enumerate(report["results"], 1):
        full = item["regions"]["full"]
        regions = ", ".join(f"{name} {mismatch_percent(value):.1f}"
                            for name, value in item["regions"].items() if name != "full")
        lines.append(f"| {index} | {item['id']} | {item['screen']} | "
                     f"{mismatch_percent(full):.2f} | "
                     f"{full['mean_absolute_rgb_error']:.2f} | {regions} | "
                     f"{item['phase'] or ''} |")
    if report["skipped"]:
        lines += ["", "## Skipped", ""]
        lines += [f"- {item['id']} ({item['screen']}): {item['reason']}"
                  for item in report["skipped"]]
    return "\n".join(lines) + "\n"


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=MANIFEST)
    parser.add_argument("--scenario-runs", type=Path,
                        default=ROOT / "analysis/raw/qa-harness/frontend-scenarios")
    parser.add_argument("--output-dir", type=Path,
                        default=ROOT / "analysis/raw/qa-harness/frontend-parity")
    args = parser.parse_args(argv)
    if Image is None:
        print("SKIP: Pillow is not installed")
        return 0
    output = args.output_dir.resolve()
    if not output.is_relative_to((ROOT / "analysis/raw").resolve()):
        parser.error("output directory must be under ignored analysis/raw")
    manifest = load_manifest(args.manifest)
    if not any((ROOT / entry["original"]["path"]).is_file()
               for entry in manifest["entries"]):
        print("SKIP: no original frontend references under analysis/raw")
        return 0
    report = evaluate(manifest, ROOT, args.scenario_runs.resolve(), output)
    output.mkdir(parents=True, exist_ok=True)
    (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    (output / "report.md").write_text(markdown(report))
    for item in report["skipped"]:
        print(f"SKIP {item['id']}: {item['reason']}")
    print(f"compared {len(report['results'])}, skipped {len(report['skipped'])}: "
          f"{output / 'report.md'}")
    return 0


if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    try:
        raise SystemExit(main())
    except (OSError, KeyError, ValueError) as error:
        raise SystemExit(f"FAIL: {error}") from error
