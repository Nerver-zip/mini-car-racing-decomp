#!/usr/bin/env python3
"""Independently verify the pinned PE vehicle tables and DAT mesh facts."""
from __future__ import annotations

import hashlib
import mmap
import re
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

EXPECTED_EXE_SHA256 = "75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
EXPECTED_DAT_SHA256 = "0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4"
IMAGE_BASE = 0x400000
VARIANT_TABLE_VA = 0x46C990
RESOURCE_TABLE_VA = 0x46C9C4
MODEL_COUNT = 8
VARIANT_COUNT = 13
DAT_ENTRY_COUNT = 425
DAT_INDEX_SIZE = DAT_ENTRY_COUNT * 8
MAX_PAYLOAD_SIZE = 64 * 1024 * 1024


class VerificationError(ValueError):
    pass


@dataclass(frozen=True)
class Section:
    name: str
    virtual_address: int
    raw_size: int
    raw_offset: int


@dataclass(frozen=True)
class PeImage:
    machine: int
    image_base: int
    sections: tuple[Section, ...]


@dataclass(frozen=True)
class ComponentGroupGeometry:
    group_id: int
    faces: int
    vertices: int
    bounds: tuple[int, int, int, int, int, int]


@dataclass(frozen=True)
class MeshFacts:
    vertices: int
    faces: int
    textures: int
    bounds: tuple[int, int, int, int, int, int]
    triangles: int
    quads: int
    nonzero_fourth_indices: int
    sentinel_selectors: int
    trailing_bytes: int
    shape_signature: bytes
    palette: tuple[int, ...]
    face_colors: bytes
    texture_headers: bytes
    texture_samples: bytes
    tail: bytes
    component_group_face_counts: tuple[tuple[int, int], ...]
    component_group_connected_components: tuple[tuple[int, int], ...]
    component_group_geometry: tuple[ComponentGroupGeometry, ...]


def _u16(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 2 > len(data):
        raise VerificationError("truncated 16-bit field")
    return struct.unpack_from("<H", data, offset)[0]


def _u32(data: bytes, offset: int) -> int:
    if offset < 0 or offset + 4 > len(data):
        raise VerificationError("truncated 32-bit field")
    return struct.unpack_from("<I", data, offset)[0]


def _connected_face_component_count(faces: list[tuple[int, ...]]) -> int:
    """Count components when faces sharing any vertex are adjacent."""
    if not faces:
        return 0
    parents = list(range(len(faces)))

    def find(index: int) -> int:
        while parents[index] != index:
            parents[index] = parents[parents[index]]
            index = parents[index]
        return index

    def union(left: int, right: int) -> None:
        left_root = find(left)
        right_root = find(right)
        if left_root != right_root:
            parents[right_root] = left_root

    vertex_owner: dict[int, int] = {}
    for face_index, face in enumerate(faces):
        for vertex in face:
            owner = vertex_owner.setdefault(vertex, face_index)
            union(face_index, owner)
    return len({find(index) for index in range(len(faces))})


def parse_pe32(data: bytes) -> PeImage:
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise VerificationError("missing DOS MZ header")
    pe_offset = _u32(data, 0x3C)
    if pe_offset + 24 > len(data) or data[pe_offset : pe_offset + 4] != b"PE\0\0":
        raise VerificationError("missing PE signature or COFF header")
    machine = _u16(data, pe_offset + 4)
    section_count = _u16(data, pe_offset + 6)
    optional_size = _u16(data, pe_offset + 20)
    optional_offset = pe_offset + 24
    if optional_size < 32 or optional_offset + optional_size > len(data):
        raise VerificationError("truncated PE optional header")
    if _u16(data, optional_offset) != 0x10B:
        raise VerificationError("target is not PE32")
    image_base = _u32(data, optional_offset + 28)
    section_offset = optional_offset + optional_size
    if section_offset + section_count * 40 > len(data):
        raise VerificationError("truncated PE section table")
    sections = []
    for index in range(section_count):
        offset = section_offset + index * 40
        name = data[offset : offset + 8].split(b"\0", 1)[0].decode("ascii", "replace")
        virtual_address = _u32(data, offset + 12)
        raw_size = _u32(data, offset + 16)
        raw_offset = _u32(data, offset + 20)
        if raw_offset + raw_size > len(data):
            raise VerificationError(f"section {name!r} exceeds file bounds")
        sections.append(Section(name, virtual_address, raw_size, raw_offset))
    return PeImage(machine, image_base, tuple(sections))


def map_va_to_file_offset(image: PeImage, va: int, length: int = 1) -> tuple[Section, int, int]:
    if length <= 0 or va < image.image_base:
        raise VerificationError("invalid VA or mapping length")
    rva = va - image.image_base
    matches = [
        section
        for section in image.sections
        if section.virtual_address <= rva
        and rva + length <= section.virtual_address + section.raw_size
    ]
    if len(matches) != 1:
        raise VerificationError(f"VA {va:#x} does not map uniquely to initialized section bytes")
    section = matches[0]
    return section, rva, section.raw_offset + rva - section.virtual_address


def parse_cpp_resource_rows(source: str) -> list[list[int]]:
    rows = re.findall(r"\bResourceRow\{([^}]*)\}", source)
    parsed = [[int(value) for value in re.findall(r"\d+", row)] for row in rows]
    if len(parsed) != MODEL_COUNT or any(len(row) != VARIANT_COUNT for row in parsed):
        raise VerificationError("could not extract eight 13-entry C++ resource rows")
    return parsed


def parse_index(data: bytes) -> list[tuple[int, int]]:
    if len(data) < DAT_INDEX_SIZE:
        raise VerificationError("DAT index is shorter than 425 entries")
    extents = []
    for resource_id in range(DAT_ENTRY_COUNT):
        offset, length = struct.unpack_from("<II", data, resource_id * 8)
        if offset < DAT_INDEX_SIZE or offset + length > len(data):
            raise VerificationError(f"DAT resource {resource_id} has an invalid extent")
        extents.append((offset, length))
    return extents


def parse_mode1_mesh(payload: bytes, *, canonical_vehicle: bool = False) -> MeshFacts:
    if len(payload) > MAX_PAYLOAD_SIZE or len(payload) < 40 or _u32(payload, 0) != 1:
        raise VerificationError("resource is not a bounded mode-1 mesh")
    vertex_count = _u32(payload, 36)
    vertices_start = 40
    vertices_end = vertices_start + vertex_count * 12
    if vertices_end + 4 > len(payload):
        raise VerificationError("vertex table exceeds resource bounds")
    vertices = list(struct.iter_unpack("<iii", payload[vertices_start:vertices_end]))
    if len(vertices) != vertex_count or not vertices:
        raise VerificationError("vertex table is empty or truncated")
    axes = list(zip(*vertices))
    bounds = tuple(value for axis in axes for value in (min(axis), max(axis)))

    face_count = _u32(payload, vertices_end)
    faces_start = vertices_end + 4
    faces_end = faces_start + face_count * 32
    if faces_end + 4 > len(payload):
        raise VerificationError("face table exceeds resource bounds")
    triangle_count = quad_count = nonzero_fourth = sentinel_selectors = 0
    face_colors = bytearray()
    active_face_indices: list[tuple[int, ...]] = []
    for index in range(face_count):
        offset = faces_start + index * 32
        indices = struct.unpack_from("<4h", payload, offset)
        corner_count = payload[offset + 27]
        texture_selector = payload[offset + 28]
        face_colors.extend(payload[offset + 24 : offset + 27])
        if corner_count == 3:
            triangle_count += 1
            if indices[3] != 0:
                raise VerificationError("triangle has nonzero fourth index")
        elif corner_count == 4:
            quad_count += 1
            nonzero_fourth += indices[3] != 0
        else:
            raise VerificationError("face corner count is neither 3 nor 4")
        if any(vertex < 0 or vertex >= vertex_count for vertex in indices[:corner_count]):
            raise VerificationError("face index is outside the vertex table")
        active_face_indices.append(tuple(indices[:corner_count]))
        if texture_selector == 0xFF:
            sentinel_selectors += 1

    cursor = faces_end
    palette_count = _u32(payload, cursor)
    cursor += 4
    palette_end = cursor + palette_count * 4
    if palette_count > (1 << 20) or palette_end + 4 > len(payload):
        raise VerificationError("palette exceeds resource bounds")
    palette = struct.unpack_from(f"<{palette_count}I", payload, cursor)
    cursor = palette_end
    texture_count = _u32(payload, cursor)
    cursor += 4
    if texture_count > 4096:
        raise VerificationError("texture count exceeds the bounded parser limit")
    texture_headers = bytearray()
    texture_samples = bytearray()
    for _ in range(texture_count):
        if cursor + 12 > len(payload):
            raise VerificationError("texture header exceeds resource bounds")
        width, height, _opaque = struct.unpack_from("<III", payload, cursor)
        texture_headers.extend(payload[cursor : cursor + 12])
        cursor += 12
        sample_size = width * height
        if width > 128 or height > 128 or cursor + sample_size > len(payload):
            raise VerificationError("texture samples exceed observed local-data bounds")
        texture_samples.extend(payload[cursor : cursor + sample_size])
        cursor += sample_size

    for index in range(face_count):
        selector = payload[faces_start + index * 32 + 28]
        if selector != 0xFF and selector >= texture_count:
            raise VerificationError("face texture selector is outside the texture table")
    trailing_bytes = len(payload) - cursor
    if trailing_bytes != face_count:
        raise VerificationError("post-texture remainder does not match the observed face-count length")
    component_faces: dict[int, list[tuple[int, ...]]] = {}
    for face_index, group_id in enumerate(payload[cursor:]):
        if canonical_vehicle and group_id > 9:
            raise VerificationError(f"face {face_index} has unsupported component group {group_id}")
        component_faces.setdefault(group_id, []).append(active_face_indices[face_index])
    component_group_face_counts = tuple(
        (group_id, len(faces)) for group_id, faces in sorted(component_faces.items())
    )
    component_group_connected_components = tuple(
        (group_id, _connected_face_component_count(faces))
        for group_id, faces in sorted(component_faces.items())
        if group_id != 0
    )
    component_group_geometry = []
    for group_id, faces in sorted(component_faces.items()):
        vertex_ids = {vertex for face in faces for vertex in face}
        coordinates = [vertices[vertex] for vertex in vertex_ids]
        group_bounds = tuple(
            value
            for axis in range(3)
            for value in (
                min(point[axis] for point in coordinates),
                max(point[axis] for point in coordinates),
            )
        )
        component_group_geometry.append(
            ComponentGroupGeometry(group_id, len(faces), len(vertex_ids), group_bounds)
        )
    if canonical_vehicle and any(
        component_count != 1 for _, component_count in component_group_connected_components
    ):
        raise VerificationError("a nonzero component group is disconnected by shared vertices")
    return MeshFacts(
        vertex_count,
        face_count,
        texture_count,
        bounds,
        triangle_count,
        quad_count,
        nonzero_fourth,
        sentinel_selectors,
        trailing_bytes,
        payload[:faces_start]
        + b"".join(
            payload[faces_start + index * 32 : faces_start + index * 32 + 24]
            + payload[faces_start + index * 32 + 27 : faces_start + index * 32 + 32]
            for index in range(face_count)
        ),
        tuple(palette),
        bytes(face_colors),
        bytes(texture_headers),
        bytes(texture_samples),
        payload[cursor:],
        component_group_face_counts,
        component_group_connected_components,
        tuple(component_group_geometry),
    )


def _hash_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def verify_files(
    exe_path: Path, dat_path: Path, repo_root: Path
) -> tuple[PeImage, list[int], list[list[int]], list[MeshFacts]]:
    exe = exe_path.read_bytes()
    exe_sha = hashlib.sha256(exe).hexdigest()
    dat_sha = _hash_file(dat_path)
    if exe_sha != EXPECTED_EXE_SHA256:
        raise VerificationError(f"EXE SHA-256 mismatch: {exe_sha}")
    if dat_sha != EXPECTED_DAT_SHA256:
        raise VerificationError(f"DAT SHA-256 mismatch: {dat_sha}")

    with dat_path.open("rb") as stream:
        with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as dat:
            return _verify_mapped_data(exe, dat, repo_root)


def _verify_mapped_data(exe: bytes, dat: mmap.mmap, repo_root: Path) -> tuple[PeImage, list[list[int]], list[MeshFacts]]:
    pe = parse_pe32(exe)
    if pe.machine != 0x014C or pe.image_base != IMAGE_BASE:
        raise VerificationError("PE machine/ImageBase differ from the pinned x86 reference")
    _, _, variant_offset = map_va_to_file_offset(
        pe, VARIANT_TABLE_VA, VARIANT_COUNT * 4
    )
    _, _, resource_offset = map_va_to_file_offset(
        pe, RESOURCE_TABLE_VA, MODEL_COUNT * VARIANT_COUNT * 4
    )
    variant_offsets = list(struct.unpack_from(f"<{VARIANT_COUNT}I", exe, variant_offset))
    binary_rows = [
        list(struct.unpack_from(f"<{VARIANT_COUNT}I", exe, resource_offset + row * VARIANT_COUNT * 4))
        for row in range(MODEL_COUNT)
    ]
    source = (repo_root / "src/formats/asphalt_duell_vehicle_resource_map.cpp").read_text()
    cpp_rows = parse_cpp_resource_rows(source)
    if variant_offsets != list(range(VARIANT_COUNT)):
        raise VerificationError(f"binary variant offsets changed: {variant_offsets}")
    if binary_rows != cpp_rows:
        raise VerificationError("C++ source resource rows differ from the independently parsed PE table")

    extents = parse_index(dat)
    facts: list[MeshFacts] = []
    total_triangles = total_quads = total_nonzero_fourth = total_sentinels = 0
    for model_index, row in enumerate(binary_rows):
        family_facts = []
        base_prefix = None
        base_palette = None
        base_face_colors = None
        base_texture_headers = None
        base_texture_samples = None
        base_tail = None
        for variant_index, resource_id in enumerate(row):
            offset, length = extents[resource_id]
            mesh = parse_mode1_mesh(dat[offset : offset + length], canonical_vehicle=True)
            if any(face_flag & 0xF0 for face_flag in mesh.tail):
                raise VerificationError(
                    f"model row {model_index} variant {variant_index} has a nonzero "
                    "high-nibble backface flag in its per-face tail"
                )
            family_facts.append(mesh)
            if variant_index == 0:
                base_prefix = mesh.shape_signature
                base_palette = mesh.palette
                base_face_colors = mesh.face_colors
                base_texture_headers = mesh.texture_headers
                base_texture_samples = mesh.texture_samples
                base_tail = mesh.tail
            else:
                if mesh.shape_signature != base_prefix:
                    raise VerificationError(
                        f"model row {model_index} variant {variant_index} geometry prefix differs"
                    )
                if mesh.palette == base_palette:
                    raise VerificationError(
                        f"model row {model_index} variant {variant_index} repeats its palette"
                    )
                if mesh.texture_headers != base_texture_headers:
                    raise VerificationError(
                        f"model row {model_index} variant {variant_index} changes texture headers"
                    )
                if mesh.texture_samples == base_texture_samples:
                    raise VerificationError(
                        f"model row {model_index} variant {variant_index} repeats texture samples"
                    )
                if mesh.tail != base_tail:
                    raise VerificationError(
                        f"model row {model_index} variant {variant_index} changes the trailing bytes"
                    )
                face_colors_changed = mesh.face_colors != base_face_colors
                if face_colors_changed != (model_index == 7):
                    raise VerificationError(
                        f"model row {model_index} variant {variant_index} changes face color bytes unexpectedly"
                    )
        first = family_facts[0]
        if any(
            (item.vertices, item.faces, item.textures, item.bounds)
            != (first.vertices, first.faces, first.textures, first.bounds)
            for item in family_facts[1:]
        ):
            raise VerificationError(f"model row {model_index} geometry metrics vary by variant")
        facts.append(first)
        if any(
            (item.component_group_face_counts, item.component_group_connected_components)
            != (first.component_group_face_counts, first.component_group_connected_components)
            for item in family_facts[1:]
        ):
            raise VerificationError(f"model row {model_index} component groups vary by variant")
        if any(
            item.component_group_geometry != first.component_group_geometry
            for item in family_facts[1:]
        ):
            raise VerificationError(f"model row {model_index} component group geometry varies by variant")
        total_triangles += sum(item.triangles for item in family_facts)
        total_quads += sum(item.quads for item in family_facts)
        total_nonzero_fourth += sum(item.nonzero_fourth_indices for item in family_facts)
        total_sentinels += sum(item.sentinel_selectors for item in family_facts)

    if (total_triangles, total_quads, total_nonzero_fourth, total_sentinels) != (
        22_815,
        130,
        39,
        8_190,
    ):
        raise VerificationError("aggregate face-field counts differ from the recorded raw parse")
    return pe, variant_offsets, cpp_rows, facts


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print("usage: verify_vehicle_resources.py AsphaltDuell.exe datfile.dat", file=sys.stderr)
        return 2
    repo_root = Path(__file__).resolve().parents[2]
    try:
        exe_path = Path(argv[0])
        dat_path = Path(argv[1])
        pe, variants, cpp_rows, facts = verify_files(exe_path, dat_path, repo_root)
        print(f"EXE SHA-256: {EXPECTED_EXE_SHA256}")
        print(f"DAT SHA-256: {EXPECTED_DAT_SHA256}")
        print(f"PE32 x86 ImageBase: {pe.image_base:#x}")
        for va, length in (
            (VARIANT_TABLE_VA, VARIANT_COUNT * 4),
            (RESOURCE_TABLE_VA, MODEL_COUNT * VARIANT_COUNT * 4),
        ):
            section, rva, offset = map_va_to_file_offset(pe, va, length)
            print(f"VA {va:#x} -> RVA {rva:#x} -> file {offset:#x} ({section.name})")
        for model_index, mesh in enumerate(facts):
            groups = ", ".join(f"{group}:{count}" for group, count in mesh.component_group_face_counts)
            print(f"model row {model_index} component groups: {{{groups}}}")
            components = ", ".join(
                f"{group}:{count}"
                for group, count in mesh.component_group_connected_components
            )
            print(f"model row {model_index} nonzero-group connected components: {{{components}}}")
            for group in mesh.component_group_geometry:
                if group.group_id == 0:
                    continue
                xmin, xmax, ymin, ymax, zmin, zmax = group.bounds
                print(
                    f"  group {group.group_id}: faces={group.faces} vertices={group.vertices} "
                    f"bounds=x[{xmin},{xmax}] y[{ymin},{ymax}] z[{zmin},{zmax}]"
                )
        print(f"variant offsets: {variants}")
        for index, (row, mesh) in enumerate(zip(cpp_rows, facts)):
            print(
                f"model {index}: IDs {row[0]}..{row[-1]}, default={row[0]}, "
                f"vertices={mesh.vertices}, faces={mesh.faces}, textures={mesh.textures}, "
                f"bounds x[{mesh.bounds[0]},{mesh.bounds[1]}] "
                f"y[{mesh.bounds[2]},{mesh.bounds[3]}] "
                f"z[{mesh.bounds[4]},{mesh.bounds[5]}], tail={mesh.trailing_bytes}, "
                f"variant_deltas=palette+texture-samples"
                f"{'+face-colors' if index == 7 else ''}"
            )
        print(
            "all 104 DAT meshes: 22,815 triangles, 130 quads, 39 nonzero fourth "
            "indices, 8,190 texture-selector sentinels"
        )
        print(
            "all 104 DAT meshes: per-face tail bytes are 0..4 with high nibble "
            "zero (the conditional backface flat-color exception is absent)"
        )
    except (OSError, ValueError, VerificationError, struct.error) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
