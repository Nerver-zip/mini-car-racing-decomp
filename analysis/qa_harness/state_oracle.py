"""Typed, tick-aligned comparisons shared by QA producers. No game dependencies."""
from __future__ import annotations

import dataclasses
import itertools
import math
import struct
from collections.abc import Iterable
from typing import Literal

Kind = Literal["i32", "u32", "u8", "f32", "f64"]
FORMATS = {k: struct.Struct(">" + fmt) for k, fmt in
           {"i32": "i", "u32": "I", "u8": "B", "f32": "f", "f64": "d"}.items()}


INTEGER_LIMITS = {"i32": (-2**31, 2**31-1), "u32": (0, 2**32-1), "u8": (0, 255)}
MAX_F32 = float.fromhex("0x1.fffffep127")


@dataclasses.dataclass(frozen=True)
class Field:
    name: str
    source: str
    address: str
    kind: Kind
    atol: float = 0.0  # zero means identical bits, including signed zero
    entity: str = "vehicle[0]"

    def __post_init__(self):
        if self.kind not in FORMATS or not math.isfinite(self.atol) or self.atol < 0:
            raise ValueError(f"invalid rule for {self.name}")
        if self.atol and not self.kind.startswith("f"):
            raise ValueError("integer fields require exact comparison")


@dataclasses.dataclass(frozen=True)
class Sample:
    tick: int
    values: dict[str, int | float]
    pools: dict[str, list[dict[str, int | float]]] = dataclasses.field(default_factory=dict)


def compare(fields: tuple[Field, ...], reference: Iterable[Sample], candidate: Iterable[Sample],
            *, expected: int, strict: bool, start: int = 0,
            pools: dict[str, tuple[Field, ...]] | None = None) -> dict:
    """Require a complete checkpoint stream and explicit counts, even for empty pools."""
    pools = pools or {}
    names = {f.name for f in fields}
    if expected <= 0 or not names or len(names) != len(fields):
        raise ValueError("empty comparison or duplicate schema keys")
    stats = {}

    def prepare(schema, prefix=""):
        # Resolve the field metadata once per comparison. Pools with no
        # observations still publish their counts, never phantom statistics.
        prepared = []
        for field in schema:
            label = prefix + field.name
            if label in stats:
                raise ValueError("duplicate schema key")
            stat = stats[label] = dict(samples=0, bit_differences=0, failures=0,
                                       first_failure=None, max_abs=0, max_tick=None)
            prepared.append((field, stat, FORMATS[field.kind], INTEGER_LIMITS.get(field.kind)))
        return prepared

    values = prepare(fields)
    layouts = {}
    for pool, schema in pools.items():
        columns = {field.name for field in schema}
        labels = {f"{pool}.{name}" for name in columns | {"count"}}
        if (not pool or not columns or len(columns) != len(schema) or
                "count" in columns or labels & names):
            raise ValueError("invalid pool schema")
        size = Field(f"{pool}.count", "count", "active records", "u32", entity=pool)
        layouts[pool] = (size.name, prepare((size,)), columns, prepare(schema, pool+"."))
    first_bits = None
    first = None

    def observe(tick, schema, left, right, pool="", slot=None):
        nonlocal first_bits, first
        for field, stat, fmt, limits in schema:
            key = field.name
            a, b = left[key], right[key]
            stat["samples"] += 1
            if limits is None:
                if type(a) is not float or type(b) is not float or not (math.isfinite(a) and math.isfinite(b)):
                    raise ValueError(f"invalid float {key} at tick {tick}")
                # Preserve signed zero, f32 rounding and overflow checks.
                if a == b and a != 0.0 and (field.kind == "f64" or abs(a) <= MAX_F32):
                    continue
            else:
                if type(a) is not int or type(b) is not int:
                    raise ValueError(f"invalid integer {key} at tick {tick}")
                if a == b and limits[0] <= a <= limits[1]:
                    continue
            try:
                a_bits, b_bits = fmt.pack(a), fmt.pack(b)
            except (struct.error, OverflowError) as exc:
                raise ValueError(f"out of range {key} at tick {tick}") from exc
            if a_bits == b_bits:
                continue
            if field.kind == "f32":
                # A decimal producer may supply more digits than the target width.
                a, b = fmt.unpack(a_bits)[0], fmt.unpack(b_bits)[0]
            diff = abs(a - b)
            if not math.isfinite(diff):
                raise ValueError(f"unrepresentable difference {key} at tick {tick}")
            rule = 0.0 if strict else field.atol
            failed = not rule or diff > rule
            stat["bit_differences"] += 1
            if stat["max_tick"] is None or diff > stat["max_abs"]:
                stat.update(max_abs=diff, max_tick=tick)
            if failed:
                stat["failures"] += 1
                if stat["first_failure"] is None:
                    stat["first_failure"] = tick
            if first_bits is None or (failed and first is None):
                entity = f"{pool}[{slot}]" if pool else field.entity
                detail = dict(tick=tick, entity=entity, field=key, address=field.address,
                              expected=a, actual=b, expected_bits=a_bits.hex(), actual_bits=b_bits.hex(),
                              abs_diff=diff, atol=rule)
                if first_bits is None:
                    first_bits = detail
                if failed and first is None:
                    first = detail
    count = 0
    for tick, (left, right) in enumerate(itertools.zip_longest(reference, candidate), start):
        for side, row in (("reference", left), ("candidate", right)):
            if row is None or type(row.tick) is not int or row.tick != tick or count >= expected:
                raise ValueError(f"{side} missing, extra or misaligned at tick {tick}")
            if row.values.keys() != names or row.pools.keys() != pools.keys():
                raise ValueError(f"{side} schema mismatch at tick {tick}")
        count += 1
        observe(tick, values, left.values, right.values)
        for key, (label, size, columns, schema) in layouts.items():
            a, b = left.pools[key], right.pools[key]
            observe(tick, size, {label: len(a)}, {label: len(b)})
            for i, (x, y) in enumerate(itertools.zip_longest(a, b)):
                if ((i < len(a) and (not isinstance(x, dict) or x.keys() != columns)) or
                        (i < len(b) and (not isinstance(y, dict) or y.keys() != columns))):
                    raise ValueError(f"{key} slot schema mismatch at tick {tick}")
                if x is not None and y is not None:
                    observe(tick, schema, x, y, key, i)
                else:
                    # A count divergence must not hide corrupt evidence.
                    extra = x if y is None else y
                    if extra is None:
                        raise ValueError(f"invalid {key} slot at tick {tick}")
                    for field, _, fmt, limits in schema:
                        value = extra[field.name]
                        if (type(value) is not (float if limits is None else int)
                                or limits is None and not math.isfinite(value)):
                            raise ValueError(f"invalid extra {key} slot at tick {tick}")
                        try:
                            fmt.pack(value)
                        except (OverflowError, struct.error) as exc:
                            raise ValueError(f"out of range {key} slot at tick {tick}") from exc
    if count != expected:
        raise ValueError(f"expected {expected} checkpoints, got {count}")
    stats = {k: v for k, v in stats.items() if v["samples"]}
    return dict(status="DIVERGED" if first else "PASS", ticks=count, fields=len(stats),
                policy="strict" if strict else "bounded", first_divergence=first,
                first_bit_difference=first_bits, matching_prefix=first["tick"] - start if first else count,
                statistics=stats)
