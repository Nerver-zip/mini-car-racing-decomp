"""Record completed frontend scenario captures for cached comparison."""

import hashlib
import json
from pathlib import Path


def record_versus_seed(scenario: dict, environment: dict[str, str]) -> None:
    """Include the seed actually passed to the game in the comparison key."""
    # An inherited QA seed affects the roster and pickup positions just like
    # an explicit scenario setting. Unseeded runs retain their original key.
    key = "MCR_QA_VERSUS_SEED"
    if key in environment:
        scenario.setdefault("env", {})[key] = environment[key]


def record_success(directory: Path, scenario: dict) -> None:
    """Atomically mark a fully validated, cleaned-up scenario run."""
    metadata_path = directory / "metadata.json"
    metadata = json.loads(metadata_path.read_text())
    if metadata.get("scenario") != scenario:
        raise RuntimeError("run metadata does not match scenario")
    metadata_hash = hashlib.sha256(metadata_path.read_bytes()).hexdigest()
    captures = {}
    for step in scenario["steps"]:
        if step.get("expect") == "exit":
            continue  # quitting leaves no frame
        name = step["capture"] + ".bmp"
        path = directory / name
        if not path.is_file():
            raise RuntimeError("completed scenario is missing capture " + name)
        captures[name] = hashlib.sha256(path.read_bytes()).hexdigest()
    marker = {"schema": 1, "status": "passed", "scenario": scenario["name"],
              "metadata_sha256": metadata_hash, "captures": captures}
    temporary = directory / "success.json.tmp"
    try:
        temporary.write_text(json.dumps(marker, sort_keys=True) + "\n")
        temporary.replace(directory / "success.json")
    finally:
        temporary.unlink(missing_ok=True)
