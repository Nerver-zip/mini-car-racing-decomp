"""Terminal league contact observations, sampled alongside the circuit ledger."""
import math
import struct

from . import circuit_records as records
from .fun_capture import digest, require
from .state_oracle import Sample, compare

FLEET = records.MOON_DRIVER.size * 8
POSITION_Z = struct.Struct("<d")
POSITION_OFFSET = 34*4 + 2*8  # Ledger DRIVER stores 34 integers then XYZ.


def samples(stream, steps, *, barriers=None):
    for tick in range(steps):
        block = stream.read(FLEET)
        require(len(block) == FLEET, f"truncated Moon contacts at {tick}")
        values = []
        for i, row in enumerate(records.MOON_DRIVER.iter_unpack(block)):
            if barriers is not None and math.isnan(row[8]):
                values.extend(row[:8])
                values.extend(records.barrier_values(row[8:], barriers, tick, i, moon=True, native=False))
            else:
                values.extend(row)
        yield Sample(tick, dict(zip(records.MOON_NAMES, values, strict=True)))
    require(not stream.read(1), "extra Moon contacts")


def trajectory(contacts, ledger, courses, ends):
    """Measure complete airborne runs. Exclude respawns, disabled cars,
    flights already underway at green and unfinished flights at runout.
    """
    starts = 0
    for course, end in zip(courses, ends, strict=True):
        drivers = [dict(flights=0, airborne_ticks=0, pad_ticks=0, recovery_ticks=0,
                        longest=None) for _ in range(8)]
        previous = [None]*8
        flights = [None]*8
        for tick in range(end+1):
            frame = contacts.read(FLEET)
            if tick < 360:
                continue
            for i, row in enumerate(records.MOON_DRIVER.iter_unpack(frame)):
                contact, layer, face, surface, recovery, push = row[:6]
                base = (starts+tick)*records.STRIDE + records.HEADER.size + i*records.DRIVER.size
                active = struct.unpack_from("<i", ledger, base+3*4)[0]
                z, = POSITION_Z.unpack_from(ledger, base+POSITION_OFFSET)
                d = drivers[i]
                d["pad_ticks"] += push > 0
                d["recovery_ticks"] += recovery > 0
                if not active or recovery > 0:
                    previous[i] = flights[i] = None
                    continue
                if contact == 0:
                    d["airborne_ticks"] += 1
                    if previous[i] is not None and previous[i][0] != 0:
                        flights[i] = dict(takeoff=tick, start_z=previous[i][1], apex=tick, apex_z=z)
                    if flights[i] and z > flights[i]["apex_z"]:
                        flights[i].update(apex=tick, apex_z=z)
                elif flights[i]:
                    flight = flights[i]
                    flight.update(landing=tick, duration=tick-flight["takeoff"], end_z=z,
                                  layer=layer, face=face, surface=surface, contact=contact)
                    d["flights"] += 1
                    if not d["longest"] or flight["duration"] > d["longest"]["duration"]:
                        d["longest"] = flight
                    flights[i] = None
                previous[i] = contact, z
        starts += end+1
        yield dict(course=course, drivers=drivers)


def check(path, ledger, native, courses, ends):
    length = sum(ends)+len(ends)
    require(len(ledger) == length*records.STRIDE, "wrong Moon movement length")
    with path.open("rb") as contacts:
        original, candidate = [], []
        report = compare(records.MOON_FIELDS, samples(contacts, length, barriers=original),
                         records.native_samples(native, ends, courses, moon=True, barriers=candidate),
                         expected=length, strict=False)
        records.check_barriers(report, original, candidate)
        report["sha256"] = digest(path)
        if report["status"] == "PASS":
            contacts.seek(0)
            report["races"] = list(trajectory(contacts, ledger, courses, ends))
    return report
