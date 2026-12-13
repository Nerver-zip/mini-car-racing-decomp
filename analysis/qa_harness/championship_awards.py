#!/usr/bin/env python3
"""Prepared offline x86 checks for the Championship row builder and Cancel order.

This runs the pinned EXE's FUN_004231b0/FUN_0041b1c0 bodies in Unicorn with
constructed coordinator state. It compares their output against the portable
helpers through a tiny C ABI test wrapper. It is a static instruction fixture,
not an original gameplay capture or a Championship parity claim.
"""

from __future__ import annotations

import argparse
import ctypes
import hashlib
import json
import struct
import subprocess
import tempfile
from pathlib import Path
from typing import Any

from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_ALL
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP


ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "original/asphalt-duell/AsphaltDuell.exe"
CPP_WRAPPER = ROOT / "tests/championship/championship_awards_c_api.cpp"
FIXTURE = ROOT / "tests/championship/championship_awards_x86_fixture.json"
EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"

CAPACITY = 8
STRIDE = 0xBB8
PARTICIPANT_STRIDE = 0x6C

OWNER = 0x50000000
RACE_STATE = 0x60000000
STACK = 0x70000000
STACK_SIZE = 0x10000
STACK_TOP = STACK + STACK_SIZE - 0x100
RETURN_SENTINEL = STACK + STACK_SIZE - 0x10

FUN_REBUILD_ORDER = 0x4231B0
FUN_BUILD_ROWS = 0x41B1C0


def signed_dword(value: int) -> int:
    value &= 0xFFFFFFFF
    return value - 0x100000000 if value & 0x80000000 else value


def align_up(value: int, alignment: int) -> int:
    return (value + alignment - 1) & -alignment


def pe_sections(path: Path) -> list[tuple[int, bytes, int]]:
    image = path.read_bytes()
    pe_offset = struct.unpack_from("<I", image, 0x3C)[0]
    if image[pe_offset : pe_offset + 4] != b"PE\0\0":
        raise RuntimeError("pinned executable has no PE signature")
    section_count = struct.unpack_from("<H", image, pe_offset + 6)[0]
    optional_header_size = struct.unpack_from("<H", image, pe_offset + 20)[0]
    sections_offset = pe_offset + 24 + optional_header_size
    sections: list[tuple[int, bytes, int]] = []
    for index in range(section_count):
        offset = sections_offset + index * 40
        name = image[offset : offset + 8].split(b"\0", 1)[0].decode("ascii")
        virtual_size, virtual_address, raw_size, raw_offset = struct.unpack_from(
            "<IIII", image, offset + 8
        )
        if raw_size == 0:
            continue
        payload = image[raw_offset : raw_offset + raw_size]
        mapped_size = align_up(max(virtual_size, raw_size), 0x1000)
        sections.append((0x400000 + virtual_address, payload, mapped_size))
    return sections


def map_image(uc: Uc) -> None:
    for address, payload, mapped_size in pe_sections(EXE):
        uc.mem_map(address, mapped_size, UC_PROT_ALL)
        uc.mem_write(address, payload)
    uc.mem_map(OWNER, 0x40000, UC_PROT_ALL)
    uc.mem_map(RACE_STATE, 0x50000, UC_PROT_ALL)
    uc.mem_map(STACK, STACK_SIZE, UC_PROT_ALL)


def write_u32(uc: Uc, address: int, value: int) -> None:
    uc.mem_write(address, struct.pack("<I", value & 0xFFFFFFFF))


def write_i32(uc: Uc, address: int, value: int) -> None:
    uc.mem_write(address, struct.pack("<i", signed_dword(value)))


def read_i32(uc: Uc, address: int) -> int:
    return struct.unpack("<i", uc.mem_read(address, 4))[0]


def read_i32_array(uc: Uc, address: int, count: int) -> list[int]:
    return [read_i32(uc, address + 4 * index) for index in range(count)]


def x86_thiscall(uc: Uc, function: int, this: int, arguments: list[int]) -> int:
    stack_pointer = STACK_TOP - (1 + len(arguments)) * 4
    words = [RETURN_SENTINEL, *(argument & 0xFFFFFFFF for argument in arguments)]
    uc.mem_write(stack_pointer, struct.pack("<" + "I" * len(words), *words))
    uc.reg_write(UC_X86_REG_ECX, this)
    uc.reg_write(UC_X86_REG_ESP, stack_pointer)
    uc.reg_write(UC_X86_REG_EIP, function)
    uc.emu_start(function, RETURN_SENTINEL, count=2_000_000)
    if uc.reg_read(UC_X86_REG_EIP) != RETURN_SENTINEL:
        raise RuntimeError(f"x86 function 0x{function:x} did not return")
    return signed_dword(uc.reg_read(UC_X86_REG_EAX))


def compile_native_wrapper(output: Path) -> ctypes.CDLL:
    command = [
        "c++",
        "-std=c++20",
        "-Wall",
        "-Wextra",
        "-Wpedantic",
        "-shared",
        "-fPIC",
        "-I",
        str(ROOT / "include"),
        str(CPP_WRAPPER),
        "-o",
        str(output),
    ]
    subprocess.run(command, cwd=ROOT, check=True)
    library = ctypes.CDLL(str(output))
    i32 = ctypes.c_int32
    i32_ptr = ctypes.POINTER(i32)
    u32_ptr = ctypes.POINTER(ctypes.c_uint32)
    library.mcr_aggregate_championship_race_event_matrix.argtypes = [
        i32_ptr,
        i32_ptr,
        ctypes.c_uint32,
        i32_ptr,
    ]
    library.mcr_compose_championship_race_row.argtypes = [
        i32,
        i32,
        i32,
        i32,
        i32,
        i32,
        i32,
        i32_ptr,
    ]
    library.mcr_rebuild_championship_race_order.argtypes = [
        i32_ptr,
        i32_ptr,
        u32_ptr,
        ctypes.c_uint32,
        i32,
        i32_ptr,
    ]
    return library


def native_order(
    library: ctypes.CDLL,
    previous_rank: list[int],
    finish_place: list[int],
    controller_flags: list[int],
    cancel_order: bool,
) -> list[int]:
    array_i32 = ctypes.c_int32 * CAPACITY
    array_u32 = ctypes.c_uint32 * CAPACITY
    previous_arg = array_i32(*previous_rank)
    finish_arg = array_i32(*finish_place)
    flags_arg = array_u32(*controller_flags)
    output = array_i32()
    library.mcr_rebuild_championship_race_order(
        previous_arg,
        finish_arg,
        flags_arg,
        CAPACITY,
        int(cancel_order),
        output,
    )
    return list(output)


def native_attributed_components(
    library: ctypes.CDLL,
    event_matrix: list[list[int]],
    participant_values: list[int],
    active_participant_count: int,
) -> list[list[int]]:
    array_i32 = ctypes.c_int32 * (CAPACITY * CAPACITY)
    matrix_arg = array_i32(*(value for row in event_matrix for value in row))
    values_arg = (ctypes.c_int32 * CAPACITY)(*participant_values)
    output = (ctypes.c_int32 * (CAPACITY * 2))()
    library.mcr_aggregate_championship_race_event_matrix(
        matrix_arg,
        values_arg,
        active_participant_count,
        output,
    )
    return [[output[row * 2], output[row * 2 + 1]] for row in range(CAPACITY)]


def native_row(
    library: ctypes.CDLL,
    fields: list[int],
    event_0: int,
    event_2: int,
    has_place: bool,
    place: int,
) -> list[int]:
    output = (ctypes.c_int32 * CAPACITY)()
    library.mcr_compose_championship_race_row(
        fields[0],
        fields[1],
        fields[2],
        event_0,
        event_2,
        int(has_place),
        place,
        output,
    )
    return list(output)


def scenario_inputs() -> list[dict[str, Any]]:
    regular_matrix = [
        [100 * row + column + 1 for column in range(CAPACITY)]
        for row in range(CAPACITY)
    ]
    rollover_matrix = [
        [0x7FFFFFFF, 0x7FFFFFFF, 1, -1, 0x80000000, 17, -23, 0x7FFFFFFF],
        [0x7FFFFFFF, 0x80000000, 0x7FFFFFFF, 3, -4, 5, 0x7FFFFFFF, 0x80000000],
        [1, -1, 0x7FFFFFFF, 0x7FFFFFFF, 0x80000000, 6, 7, 8],
        [13, 14, 15, 0x80000000, 17, 18, 0x7FFFFFFF, 20],
        [0x80000000, 22, 23, 24, 0x7FFFFFFF, 26, 27, 28],
        [29, 30, 0x80000000, 32, 33, 0x7FFFFFFF, 35, 36],
        [37, 38, 39, 0x80000000, 41, 42, 0x7FFFFFFF, 44],
        [45, 46, 47, 48, 0x80000000, 50, 51, 0x7FFFFFFF],
    ]
    return [
        {
            "name": "cancel_partial_mixed_roster",
            "cancel_order": True,
            "active_participant_count": CAPACITY,
            "previous_rank": [5, 1, 7, 2, 4, 0, 6, 3],
            "finish_place": [1, -1, -1, -1, 0, -1, 2, -1],
            "controller_flags": [1, 3, 3, 1, 1, 1, 1, 1],
            "participant_buckets": [-1, 0, 1, -1, 0, 1, -1, 0],
            "event_matrix": regular_matrix,
            "event_0_0x980": [3, 0, 2, 1, 4, 0, 6, 5],
            "event_2_0x988": [0, 1, 2, 3, 4, 5, 6, 7],
        },
        {
            "name": "cancel_before_any_finish",
            "cancel_order": True,
            "active_participant_count": CAPACITY,
            "previous_rank": [6, 4, 2, 0, 7, 5, 3, 1],
            "finish_place": [-1] * CAPACITY,
            "controller_flags": [1, 1, 3, 1, 1, 3, 1, 3],
            "participant_buckets": [0, -1, 0, -1, 0, -1, 0, -1],
            "event_matrix": [
                [row * 20 + column + 1 for column in range(CAPACITY)]
                for row in range(CAPACITY)
            ],
            "event_0_0x980": [0] * CAPACITY,
            "event_2_0x988": [0] * CAPACITY,
        },
        {
            "name": "normal_finish_order_uses_prior_rank_for_unfinished",
            "cancel_order": False,
            "active_participant_count": CAPACITY,
            "previous_rank": [7, 6, 5, 4, 3, 2, 1, 0],
            "finish_place": [5, 4, 3, 2, 1, 0, 7, -1],
            "controller_flags": [3, 1, 3, 1, 3, 1, 3, 3],
            "participant_buckets": [0, -1, 0, -1, 0, -1, 0, -1],
            "event_matrix": regular_matrix,
            "event_0_0x980": [1, 2, 3, 4, 5, 6, 7, 8],
            "event_2_0x988": [8, 7, 6, 5, 4, 3, 2, 1],
        },
        {
            "name": "cancel_attribution_and_award_rollover",
            "cancel_order": True,
            "active_participant_count": CAPACITY,
            "previous_rank": [3, 5, 7, 1, 6, 0, 4, 2],
            "finish_place": [0, -1, 2, -1, -1, 1, -1, -1],
            "controller_flags": [1, 3, 1, 3, 1, 1, 3, 3],
            "participant_buckets": [-1, 0, -1, 0, -1, 0, -1, 0],
            "event_matrix": rollover_matrix,
            "event_0_0x980": [0x7FFFFFFF, 1, -1, 0x40000000, 2, 3, 4, 5],
            "event_2_0x988": [0x7FFFFFFF, -1, 1, 0x40000000, 2, 3, 4, 5],
        },
    ]


def initialize_memory(uc: Uc, scenario: dict[str, Any]) -> None:
    n = scenario["active_participant_count"]
    controller_flags = scenario["controller_flags"]
    human_count = sum(1 for flag in controller_flags if flag & 0x2)
    write_i32(uc, OWNER + 0x304C, human_count)
    write_i32(uc, OWNER + 0x3050, n - human_count)

    write_i32(uc, RACE_STATE + 0x40FFC, n)
    write_u32(uc, RACE_STATE + 0x41488, 0)
    for driver in range(n):
        write_i32(uc, RACE_STATE + 0x41018 + 4 * driver, scenario["previous_rank"][driver])
        write_i32(uc, RACE_STATE + 0x41038 + 4 * driver, scenario["finish_place"][driver])
        write_u32(uc, RACE_STATE + 0x2AF9C + 4 * driver, controller_flags[driver])
        write_i32(
            uc,
            OWNER + 0x33A8 + PARTICIPANT_STRIDE * driver,
            scenario["participant_buckets"][driver],
        )
        car = RACE_STATE + 0x23E38 + STRIDE * driver
        write_i32(uc, car + 0x0, scenario["event_0_0x980"][driver])
        write_i32(uc, car + 0x8, scenario["event_2_0x988"][driver])
        # +0xaf4 is the Fun-mode score lane. Common mode-1/5/6 race setup
        # clears it, and no Championship award is sourced from that lane.
        write_i32(uc, car + 0x174, 0)

    matrix = scenario["event_matrix"]
    for row in range(n):
        for column in range(n):
            write_i32(
                uc,
                RACE_STATE + 0x23FF0 + STRIDE * row + 4 * column,
                matrix[row][column],
            )


def run_case(library: ctypes.CDLL, scenario: dict[str, Any]) -> dict[str, Any]:
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    map_image(uc)
    initialize_memory(uc, scenario)

    cancel_order = bool(scenario["cancel_order"])
    order_argument = 0 if cancel_order else 1
    if cancel_order:
        x86_thiscall(uc, FUN_REBUILD_ORDER, RACE_STATE, [order_argument])
        x86_order_from_rebuild = read_i32_array(uc, RACE_STATE + 0x4148C, CAPACITY)

    expected_native_order = native_order(
        library,
        scenario["previous_rank"],
        scenario["finish_place"],
        scenario["controller_flags"],
        cancel_order,
    )
    if cancel_order and x86_order_from_rebuild != expected_native_order:
        raise AssertionError(
            f"{scenario['name']}: 0x4231b0 order mismatch: "
            f"x86={x86_order_from_rebuild} native={expected_native_order}"
        )

    x86_thiscall(uc, FUN_BUILD_ROWS, OWNER, [RACE_STATE])
    if not cancel_order:
        # In the normal path FUN_0041b1c0 itself calls FUN_004231b0(this, 1)
        # when the order-cache byte is clear.
        x86_order_from_rebuild = read_i32_array(uc, RACE_STATE + 0x4148C, CAPACITY)
        if x86_order_from_rebuild != expected_native_order:
            raise AssertionError(
                f"{scenario['name']}: nested 0x4231b0 order mismatch: "
                f"x86={x86_order_from_rebuild} native={expected_native_order}"
            )
    x86_order_after_rows = read_i32_array(uc, OWNER + 0x335C, CAPACITY)
    if x86_order_after_rows != expected_native_order:
        raise AssertionError(
            f"{scenario['name']}: 0x41b1c0 copied order mismatch: "
            f"x86={x86_order_after_rows} native={expected_native_order}"
        )
    inverse_order = read_i32_array(uc, OWNER + 0x337C, CAPACITY)
    x86_rows = [
        read_i32_array(uc, OWNER + 0x305C + 0x20 * row, CAPACITY)
        for row in range(CAPACITY)
    ]

    native_components = native_attributed_components(
        library,
        scenario["event_matrix"],
        scenario["participant_buckets"],
        scenario["active_participant_count"],
    )

    for driver, row in enumerate(x86_rows):
        if row[:2] != native_components[driver]:
            raise AssertionError(
                f"{scenario['name']} driver {driver}: 0x41b1c0 attribution mismatch: "
                f"x86={row[:2]} native={native_components[driver]}"
            )
        place = next(
            (index for index, mapped_driver in enumerate(x86_order_after_rows)
             if mapped_driver == driver),
            -1,
        )
        native = native_row(
            library,
            [*native_components[driver], row[2]],
            scenario["event_0_0x980"][driver],
            scenario["event_2_0x988"][driver],
            place >= 0,
            place,
        )
        if row != native:
            raise AssertionError(
                f"{scenario['name']} driver {driver}: 0x41b1c0 row mismatch: "
                f"x86={row} native={native}"
            )

    return {
        "name": scenario["name"],
        "cancel_order": cancel_order,
        "order_argument": order_argument,
        "inputs": scenario,
        "order_from_4231b0": x86_order_from_rebuild,
        "order_from_41b1c0": x86_order_after_rows,
        "inverse_order_from_41b1c0": inverse_order,
        "attributed_components_from_41b1c0": [row[:2] for row in x86_rows],
        "attributed_components_native": native_components,
        "rows_from_41b1c0": x86_rows,
    }


def check(write_fixture: bool = False) -> dict[str, Any]:
    exe_hash = hashlib.sha256(EXE.read_bytes()).hexdigest()
    if exe_hash != EXE_SHA256:
        raise ValueError(f"wrong reference executable hash: {exe_hash}")

    with tempfile.TemporaryDirectory(prefix="mcr15-champ-awards-") as temporary:
        library = compile_native_wrapper(Path(temporary) / "libchampionship_awards.so")
        results = [run_case(library, scenario) for scenario in scenario_inputs()]

    fixture = {
        "schema": "mcr15.championship.awards.x86-fixture.v1",
        "reference_executable_sha256": exe_hash,
        "classification": "prepared offline x86 instruction execution; not a gameplay capture",
        "functions": {
            "cancel_order": {"va": "0x004231b0", "rva": "0x231b0"},
            "race_row_builder": {"va": "0x0041b1c0", "rva": "0x1b1c0"},
        },
        "scenarios": results,
    }
    serialized = json.dumps(fixture, indent=2) + "\n"
    if write_fixture:
        FIXTURE.write_text(serialized, encoding="utf-8")
    else:
        if not FIXTURE.exists():
            raise ValueError(f"missing fixture {FIXTURE}; rerun with --write-fixture")
        committed = json.loads(FIXTURE.read_text(encoding="utf-8"))
        if committed != fixture:
            raise ValueError("prepared x86 fixture differs from the checked-in JSON")

    return dict(status="PASS", schema=fixture["schema"], evidence_class="prepared",
                scenarios=len(results), rows=sum(len(r["rows_from_41b1c0"]) for r in results),
                reference_sha256=exe_hash, fixture_sha256=hashlib.sha256(FIXTURE.read_bytes()).hexdigest())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--write-fixture",
        action="store_true",
        help="write the deterministic prepared x86 outputs to the test fixture JSON",
    )
    args = parser.parse_args()

    print(check(args.write_fixture))


if __name__ == "__main__":
    main()
