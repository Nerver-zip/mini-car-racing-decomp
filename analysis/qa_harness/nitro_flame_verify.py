#!/usr/bin/env python3
"""Verify the native Nitro flame emitter against a shim capture (MCR-13, FUN_0040b9c0).

Inputs (ignored local capture, produced by the shim with FUN_NITRO_CAR_TRACE=1,
FUN_NITRO_PIXELS=1 and SCENE_DUMP=1; see analysis/evidence/MCR-13-NITRO-FLAME-EMITTER.md):
  <qa-io>/fun_nitro_car.bin      per tick: {tick, cosmetic RNG word, 0xbb8 car block}
  <qa-io>/scene_sprite_sources_<tick>.bin   original type-1 records with their XYZ
  <qa-io>/fun_nitro_pixels.bin   per flame blit: {tick, pitch, rows, flag}, object, pre, post
  <dat>                          the local datfile.dat (resource 357 supplies the flame bank)

Checks: record XYZ bits, frame byte, layer byte and the 60-draw RNG advance per render
(record check); and RGB565 composite of each flame blit against its captured post raster
(draw check, no visibility cover). Build: build/dev libraries from the dev preset.

Usage: python3 analysis/qa_harness/nitro_flame_verify.py <qa-io dir> <datfile.dat> [build dir]
"""
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, '..', '..'))
TICKS = (520, 560)


def build(build_dir, out_dir):
    libs = [os.path.join(build_dir, 'libmcr_vehicle_render_data.a'), os.path.join(build_dir, 'libmcr_core.a')]
    records = os.path.join(out_dir, 'nitro_flame_records_verify')
    draws = os.path.join(out_dir, 'nitro_flame_draw_verify')
    subprocess.run(['c++', '-std=c++20', '-O2', '-ffp-contract=off', '-I', os.path.join(REPO, 'include'),
                    os.path.join(HERE, 'nitro_flame_records_verify.cpp'), '-o', records], check=True)
    subprocess.run(['c++', '-std=c++20', '-O2', '-ffp-contract=off', '-I', os.path.join(REPO, 'include'),
                    os.path.join(HERE, 'nitro_flame_draw_verify.cpp')] + libs + ['-o', draws], check=True)
    return records, draws


def lcg_steps(state, count):
    for _ in range(count):
        state = (state * 214013 + 2531011) & 0xffffffff
    return state


def record_check(qa, records_bin):
    car = open(os.path.join(qa, 'fun_nitro_car.bin'), 'rb').read()
    rows = []
    off = 0
    while off + 12 <= len(car):
        tick, rng, size = struct.unpack_from('<III', car, off)
        rows.append((tick, rng))
        off += 12 + size
    rng_by_tick = dict(rows)
    out = subprocess.run([records_bin, os.path.join(qa, 'fun_nitro_car.bin')] + [str(t) for t in TICKS],
                         capture_output=True, text=True, check=True).stdout
    port = {}
    draws_end = {}
    for line in out.splitlines():
        if line.startswith('# tick'):
            parts = line.split()
            draws_end[int(parts[2])] = int(parts[6], 16)
            continue
        t, k, j, bx, by, bz, fr, ly = line.split()
        port.setdefault(int(t), []).append((int(bx, 16), int(by, 16), int(bz, 16), int(fr), int(ly)))
    total = {'records': 0, 'position': 0, 'frame': 0, 'layer': 0, 'read': 0}
    for tick in TICKS:
        data = open(os.path.join(qa, 'scene_sprite_sources_%06d.bin' % tick), 'rb').read()
        _, count = struct.unpack_from('<II', data, 0)
        recs = []
        off = 8
        for _ in range(count):
            rec = data[off:off + 28]
            recd = struct.unpack_from('<I', data, off + 28)[0]
            xyz = struct.unpack_from('<III', data, off + 32)
            off += 44
            recs.append((rec, recd, xyz))
        flame = [r for r in recs if r[0][0x0e] == 1 and struct.unpack_from('<I', r[0], 0x14)[0] != 0]
        p = port.get(tick, [])
        n = min(len(p), len(flame))
        total['records'] += n
        for i in range(n):
            rec, recd, xyz = flame[i]
            bx, by, bz, fr, ly = p[i]
            if recd != 12:
                total['read'] += 1
            if xyz != (bx, by, bz):
                total['position'] += 1
            if rec[0x18] != fr:
                total['frame'] += 1
            if rec[0x0c] != ly:
                total['layer'] += 1
        nxt = rng_by_tick.get(tick + 1)
        if tick in draws_end and nxt is not None:
            ok = 'match' if lcg_steps(rng_by_tick[tick], 60) == nxt else 'MISMATCH'
            print('tick %d: 60 cosmetic draws advance RNG %08x -> %08x (next dump %08x): %s'
                  % (tick, rng_by_tick[tick], draws_end[tick], nxt, ok))
        print('tick %d: flame records %d (scene flame %d), position bit mismatches, frame, layer checked'
              % (tick, n, len(flame)))
    print('RECORD SUMMARY records %(records)d position_mismatches %(position)d frame_mismatches %(frame)d '
          'layer_mismatches %(layer)d read_failures %(read)d' % total)
    return total


def draw_check(qa, dat, draws_bin):
    out = subprocess.run([draws_bin, dat, os.path.join(qa, 'fun_nitro_pixels.bin')],
                         capture_output=True, text=True)
    summary = [l for l in out.stdout.splitlines() if l.startswith('SUMMARY') or 'bank' in l]
    for line in summary:
        print(line)
    return out.returncode


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    qa, dat = argv[1], argv[2]
    build_dir = argv[3] if len(argv) > 3 else os.path.join(REPO, 'build', 'dev')
    with tempfile.TemporaryDirectory(prefix='nitro-flame-') as tmp:
        records_bin, draws_bin = build(build_dir, tmp)
        record_check(qa, records_bin)
        return draw_check(qa, dat, draws_bin)


if __name__ == '__main__':
    sys.exit(main(sys.argv))
