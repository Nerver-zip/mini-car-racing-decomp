#!/usr/bin/env python3
"""Compare event-aligned original and native prepared Laser eliminations."""
import argparse
from pathlib import Path
import re
import struct
from PIL import Image

POSE = struct.Struct('<II5diiiI')


def rgb565(pixel):
    return (pixel[0] >> 3) << 11 | (pixel[1] >> 2) << 5 | pixel[2] >> 3


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('original', type=Path, help='original qa-io directory')
    parser.add_argument('native', type=Path, help='native capture directory')
    parser.add_argument('--scene-source', type=Path, help='optional original tick-600 type-1 source capture')
    parser.add_argument('--require-plume', action='store_true',
                        help='enforce the r123 plume comparison bounds')
    parser.add_argument('--require-course-rng', action='store_true',
                        help='enforce aligned first-hit and r127 image bounds')
    parser.add_argument('--laser-impact-source-dir', type=Path,
                        help='original r115 scene-effect snapshots; require the new impact sprites')
    parser.add_argument('--require-physical-target', action='store_true',
                        help='require the bounded r133 physics-driven target comparison')
    args = parser.parse_args()
    data = (args.original / 'fun_duel_pose.bin').read_bytes()
    telemetry = (args.original / 'telemetry.bin').read_bytes()
    if len(data) % POSE.size or len(telemetry) % 256:
        raise ValueError('truncated original telemetry')
    poses = {(row[0], row[1]): row for row in
             (POSE.unpack_from(data, offset) for offset in range(0, len(data), POSE.size))}
    if poses[595, 1][7:11] != (20, 0, 0, 1) or poses[596, 1][7] != -20 or poses[596, 1][10] != 0:
        raise ValueError('original elimination state does not match the capture')
    checks = [(493, 20, 1), (494, -20, 0)]
    if args.require_course_rng:
        if poses[518, 1][7] != 20 or poses[517, 1][7] != 60:
            raise ValueError('original first-hit transition differs')
        checks += [(414, 60, 1), (416, 20, 1)]
    for tick, expected_health, expected_active in checks:
        rows = (args.native / f'deathmatch-track-0-tick-{tick}.txt').read_text().splitlines()
        match = next((re.fullmatch(r'target=([^ ]+) forward=([^ ]+) health=(-?\d+) active=(\d+) respawn=(\d+)', line)
                      for line in rows if line.startswith('target=')), None)
        if not match or (int(match[3]), int(match[4])) != (expected_health, expected_active):
            raise ValueError(f'native elimination transition missing at tick {tick}')
    text = (args.native / 'deathmatch-track-0-tick-498.txt').read_text().splitlines()
    camera = re.fullmatch(r'tick=498 camera=(-?\d+),(-?\d+) vehicle=([^ ]+) yaw=([^ ]+) shots=(\d+)', text[0])
    target = next((re.fullmatch(r'target=([^ ]+) forward=([^ ]+) health=(-?\d+) active=(\d+) respawn=(\d+)', line)
                   for line in text if line.startswith('target=')), None)
    if not camera or not target or (int(target[3]), int(target[4]), int(target[5])) != (-20, 0, 116):
        raise ValueError('native elimination state does not match the capture')
    state = poses[600, 1]
    position = [float(v) for v in target[1].split(',')]
    if len(position) != 3 or any(abs(a - b) > 1e-6 for a, b in zip(position, state[2:5])):
        raise ValueError('target positions do not align within 1e-6 world units')
    row = next((o for o in range(0, len(telemetry), 256)
                if struct.unpack_from('<I', telemetry, o + 0xe4)[0] == 600), None)
    if row is None:
        raise ValueError('missing original camera')
    x, y = struct.unpack_from('<ii', telemetry, row + 0xdc)
    if (x, y - 120) != (int(camera[1]), int(camera[2])):
        raise ValueError('viewport cameras do not align')
    if args.scene_source:
        capture = args.scene_source.read_bytes()
        if len(capture) < 8:
            raise ValueError('missing sprite-source header')
        tick, count = struct.unpack_from('<II', capture)
        if tick != 600 or len(capture) != 8 + count * 44:
            raise ValueError('incomplete tick-600 sprite sources')
        matches = []
        for index in range(count):
            offset = 8 + index * 44
            received, = struct.unpack_from('<I', capture, offset + 28)
            xyz = struct.unpack_from('<3f', capture, offset + 32)
            if received == 12 and abs(xyz[0] - 5.482646) < 1e-5 and abs(xyz[1] + 1.58565247) < 1e-5:
                matches.append((xyz, capture[offset + 24], struct.unpack_from('<hh', capture, offset + 4)))
        if len(matches) != 1 or matches[0][1:] != (1, (6750, 2539)):
            raise ValueError('original fireball source or frame differs')
        print(f'original_fireball_source={matches[0][0]} frame=1 projected=(6750, 2539)')
    original = Image.open(args.original / 'frames_full/frame_full_000600.ppm').crop((0, 20, 640, 240)).convert('RGB')
    native = Image.open(args.native / 'deathmatch-track-0-tick-498.png').crop((0, 120, 640, 340)).convert('RGB')
    box = (450, 0, 570, 90)
    diff = sum(rgb565(original.getpixel((x, y))) != rgb565(native.getpixel((x, y)))
               for y in range(box[1], box[3]) for x in range(box[0], box[2]))
    if args.require_physical_target:
        if not args.require_course_rng or not args.laser_impact_source_dir:
            raise ValueError('physical target check requires the RNG and original effect checks')
        exact = sum(rgb565(original.getpixel((x, y))) != rgb565(native.getpixel((x, y)))
                    for y in range(0, 90) for x in range(450, 540))
        print(f'first_effect_region=(450,0,540,90) rgb565_mismatches={exact}/8100')
        if exact:
            raise ValueError('first effect-region pixels differ')
    print(f'original=600 native=498 event_age=4 health=-20 active=0 target_xyz_delta<=1e-6 camera=aligned')
    print(f'fireball_region={box} rgb565_mismatches={diff}/10800')
    if diff > (328 if args.laser_impact_source_dir else 384 if args.require_course_rng else 638 if args.require_plume else 684):
        raise ValueError('fireball-region regression versus the bounded baseline')
    bounds = []
    for name, image in (('original', original), ('native', native)):
        points = []
        for y in range(box[1], box[3]):
            for x in range(box[0], box[2]):
                red, green, blue = image.getpixel((x, y))
                if red > 200 and green > 100 and red > blue + 35:
                    points.append((x, y))
        if not points:
            raise ValueError(f'{name} fireball absent')
        bbox = (min(x for x, y in points), min(y for x, y in points),
                max(x for x, y in points), max(y for x, y in points))
        bounds.append(bbox)
        print(f'{name}_fireball_pixels={len(points)} bbox={bbox}')
    if bounds[0] != bounds[1]:
        raise ValueError('fireball visible bounds differ')
    later_state = poses[605, 1]
    later_text = (args.native / 'deathmatch-track-0-tick-503.txt').read_text().splitlines()
    later_camera = re.fullmatch(r'tick=503 camera=(-?\d+),(-?\d+) vehicle=([^ ]+) yaw=([^ ]+) shots=(\d+)', later_text[0])
    later_row = next((o for o in range(0, len(telemetry), 256)
                      if struct.unpack_from('<I', telemetry, o + 0xe4)[0] == 605), None)
    if not later_camera or later_row is None:
        raise ValueError('missing later camera state')
    later_x, later_y = struct.unpack_from('<ii', telemetry, later_row + 0xdc)
    if (later_x, later_y - 120) != (int(later_camera[1]), int(later_camera[2])):
        raise ValueError('later viewport cameras do not align')
    later_target = next((re.fullmatch(r'target=([^ ]+) forward=([^ ]+) health=(-?\d+) active=(\d+) respawn=(\d+)', line)
                         for line in later_text if line.startswith('target=')), None)
    if later_state[7] != -20 or later_state[10] != 0 or not later_target or \
            (int(later_target[3]), int(later_target[4]), int(later_target[5])) != (-20, 0, 111):
        raise ValueError('later event-relative target state differs')
    later_position = [float(v) for v in later_target[1].split(',')]
    if len(later_position) != 3 or any(abs(a - b) > 1e-6 for a, b in zip(later_position, later_state[2:5])):
        raise ValueError('later target positions do not align')
    later_original = Image.open(args.original / 'frames_full/frame_full_000605.ppm').crop((0, 20, 640, 240)).convert('RGB')
    later_native = Image.open(args.native / 'deathmatch-track-0-tick-503.png').crop((0, 120, 640, 340)).convert('RGB')
    later_diff = sum(rgb565(later_original.getpixel((x, y))) != rgb565(later_native.getpixel((x, y)))
                     for y in range(10, 80) for x in range(465, 545))
    print(f'original=605 native=503 event_age=9 fireball_region_rgb565_mismatches={later_diff}/5600')
    if later_diff > (94 if args.laser_impact_source_dir else 182 if args.require_course_rng else 396 if args.require_plume else 420):
        raise ValueError('later fireball-region regression versus the bounded baseline')
    if args.laser_impact_source_dir:
        for original_tick, native_tick, expected_frame in ((600, 498, 0), (605, 503, 1)):
            captured = (args.laser_impact_source_dir / f'scene_effects_{original_tick:06}.bin').read_bytes()
            if len(captured) != 0x13d8 + 0x300 or struct.unpack_from('<I', captured, 0x13b0)[0] != 3:
                raise ValueError('unexpected original effect manager')
            original_points = []
            for index in range(2):
                off = 36 * index
                if struct.unpack_from('<H', captured, off + 24)[0] != 16 or captured[off + 28] != expected_frame:
                    raise ValueError('original impact identity or frame differs')
                original_points.append(struct.unpack_from('<3f', captured, off + 12))
            lines = (args.native / f'deathmatch-track-0-tick-{native_tick}.txt').read_text().splitlines()
            entries = [re.fullmatch(r'laser_impact_frame=(\d+) layer=(\d+) position=([^ ]+)', line)
                       for line in lines if line.startswith('laser_impact_frame=')]
            if len(entries) != 2 or any(not entry for entry in entries):
                raise ValueError('native impact sprites missing')
            max_delta = 0.0
            for original_point, entry in zip(original_points, entries):
                if (int(entry[1]), int(entry[2])) != (expected_frame, 0):
                    raise ValueError('native impact frame or layer differs')
                values = [float(v) for v in entry[3].split(',')]
                if len(values) != 3:
                    raise ValueError('invalid native impact point')
                max_delta = max(max_delta, *(abs(a - b) for a, b in zip(original_point, values)))
            if max_delta > 3e-6:
                raise ValueError('impact sprite positions differ by more than 3e-6')
            print(f'impact_original={original_tick} native={native_tick} sprites=2 frame={expected_frame} max_xyz_delta={max_delta:.9g}')
    if args.require_physical_target:
        exact = sum(rgb565(later_original.getpixel((x, y))) != rgb565(later_native.getpixel((x, y)))
                    for y in range(0, 90) for x in range(450, 540))
        print(f'later_effect_region=(450,0,540,90) rgb565_mismatches={exact}/8100')
        if exact:
            raise ValueError('later effect-region pixels differ')
    later_bounds = []
    for image in (later_original, later_native):
        points = [(x, y) for y in range(0, 100) for x in range(450, 570)
                  if (lambda c: c[0] > 200 and c[1] > 100 and c[0] > c[2] + 35)(image.getpixel((x, y)))]
        if not points:
            raise ValueError('later fireball absent')
        later_bounds.append((min(x for x, y in points), min(y for x, y in points),
                             max(x for x, y in points), max(y for x, y in points)))
    print(f'later_fireball_bboxes={later_bounds}')
    if later_bounds[0] != later_bounds[1]:
        raise ValueError('later fireball bounds differ')


if __name__ == '__main__':
    main()
