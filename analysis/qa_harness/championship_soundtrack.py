"""Measure Championship movie audio from two private 48 kHz stereo monitors.

The original plays a completed League H. Native uses a prepared winner to
exercise the same frontend player. Measurements describe audio at the sink,
independently of decoding and the simulation repeat policy.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import contextlib
import json
from pathlib import Path
import tempfile
import threading

from analysis.scripts import mcr_frontend_audio_compare as sound
from . import circuit_records as records
from .drive_oracle import verify_dat
from .fun_capture import digest, require


@contextlib.contextmanager
def original_recording(root):
    """Start the null sink before Wine. Record only the last rating and film."""
    require(not root.exists(), "expected a fresh film observation")
    done = threading.Event()
    rating = root / "qa-io/circuit_rating.bin"

    def record(runtime):
        while not done.wait(0.1):
            if rating.is_file() and rating.stat().st_size == 10 * records.RATING.size:
                with sound.recording(runtime, root / "ending.s16"):
                    require(done.wait(300), "movie recording did not terminate")
                return
        raise ValueError("never reached final Overall Rating")

    with sound.private_audio_server(timeout=5700) as runtime:
        with tempfile.TemporaryDirectory(dir=root.parent) as scratch:
            unity = sound.calibrate(runtime, Path(scratch))
        with ThreadPoolExecutor(max_workers=1) as pool:
            recording = pool.submit(record, runtime)
            try:
                yield runtime
            finally:
                done.set()
            recording.result()
        (root / "calibration.json").write_text(json.dumps(dict(unity=unity)))


def measure(folder, reference):
    path = folder / "ending.s16"
    calibration = json.loads((folder / "calibration.json").read_text())
    unity = calibration["unity"]
    require(0.99 <= unity <= 1.01, "null sink failed unity calibration")
    require(path.stat().st_size % 4 == 0 and path.stat().st_size >= 100 * sound.RATE * 4,
            "incomplete stereo recording")
    capture = sound.load_capture(path)
    result = sound.find_soundtrack(capture, reference, complete=True)
    # Keep the same interior interval across recordings, away from the two fades.
    start = round(result["start"] * sound.RATE)
    begin, end = start + 4 * sound.RATE, start + 100 * sound.RATE
    interior = sound.stereo_silence(capture[begin:end]) if 0 <= begin < end <= len(capture) else None
    return dict(result, sha256=digest(path), unity=unity, seconds=len(capture) / sound.RATE,
                requested_audio_driver=calibration.get("driver"),
                graph_quantum=calibration.get("quantum"), interior_silence=interior)


def playback_volume(profile):
    data = profile.read_bytes()
    require(len(data) == 0x1a54 and data[sound.VOLUME_OFFSET] <= 100,
            "invalid ending playback profile")
    return data[sound.VOLUME_OFFSET]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native", type=Path, required=True, help="native ending smoke directory")
    parser.add_argument("--original", type=Path, help="paired Moon win observation directory")
    args = parser.parse_args()
    verify_dat(sound.DAT)
    reference = sound.soundtrack(359)
    require(len(reference) == sound.RATE * 104, "unexpected ending PCM length")
    from .championship_smoke import verify_ending
    metadata = json.loads((args.native / "metadata.json").read_text())
    require(metadata["route"] == "ending" and metadata["dat_sha256"] == sound.DAT_SHA256,
            "expected an ending smoke run on the pinned DAT")
    volume = playback_volume(args.native / "profile.ini")
    playback = verify_ending(args.native / "timing.log")
    report = dict(schema="mcr.ending-audio.v1", rate=sound.RATE, volume=volume,
                  source_seconds=104, native=measure(args.native, reference),
                  native_sha256=metadata["native_executable_sha256"], playback=playback)
    if args.original:
        from . import championship_league as league, versus_capture as capture
        root = args.original
        manifest, plan = capture.observation_metadata(root)
        profile = root / "promotion.ini"
        require(plan["journal_sha256"] == league.CASES["moon-win"][2] and
                plan["profile_sha256"] == digest(profile) == league.FINALS["moon-win"][1] and
                playback_volume(profile) == volume,
                "wrong Moon victory route")
        terminal = root / "qa-io/circuit_terminal.bin"
        require(digest(terminal) == manifest["outputs"][terminal.name]["sha256"],
                "changed film events")
        events = terminal.read_bytes()
        league.verify_terminal(events, "winner")
        start, end, dispatch = [row[-1] for row in league.TERMINAL.iter_unpack(events)]
        report.update(run=Path(manifest["evidence_dir"]).name, original=measure(root, reference),
                      film_ms=(end - start) & 0xffffffff, dispatch_ms=(dispatch - end) & 0xffffffff)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
