#!/usr/bin/env python3
"""MCR-13 visual checks on shim captures (stdlib only; no original pixels are stored here).

Subcommands (run names are directories under analysis/raw/qa-harness/):
  bands RUN_A RUN_B TICK...        RGB565 mismatches per pre-HUD band (upper 0..219, lower 220..439, gap 440..459)
  crop RUN_A RUN_B TICK X0,Y0,X1,Y1 OUT.png   A | B | difference panels, 5x enlarged
  raster-match PIXEL_RUN FRAME_RUN TICK  which 640x220 blit raster base matches which row offset of the pre-HUD frame
  blit-origins RUN TICK            blit origins (object +0x50/+0x54) and first-blit change box per raster base
  scene-types RUN_A RUN_B TICK...  type counts of scene_sprite_sources (44-byte records after an 8-byte header)
  pose RUN_A RUN_B TICK...         P0/P1 position and health from fun_duel_pose.bin (shim row = 64 bytes)

Frames are P6 PPM of 640x460 8-bit RGB converted from RGB565; comparisons quantize to RGB565.
Evidence: analysis/evidence/MCR-13-SPECIAL-VISUAL.md, MCR-13-NITRO-FLAME-EMITTER.md.
"""
import os
import struct
import sys
import zlib
from collections import Counter

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
QA = os.path.join(REPO, 'analysis', 'raw', 'qa-harness')
W, H = 640, 460
BANDS = {'upper 0-219': (0, 220), 'lower 220-439': (220, 440), 'gap 440-459': (440, 460)}


def run_dir(run):
    return os.path.join(QA, run, 'qa-io')


def load_frame(run, tick):
    path = os.path.join(run_dir(run), 'frames', 'frame_%06d.ppm' % tick)
    with open(path, 'rb') as f:
        data = f.read()
    parts = data.split(b'\n', 3)
    if parts[0] != b'P6' or tuple(map(int, parts[1].split())) != (W, H):
        raise SystemExit('unexpected PPM header in %s' % path)
    body = parts[3]
    out = [0] * (W * H)
    for i in range(W * H):
        r, g, b = body[3 * i] >> 3, body[3 * i + 1] >> 2, body[3 * i + 2] >> 3
        out[i] = (r << 11) | (g << 5) | b
    return out


def diff_box(a, b, y0, y1):
    n, box = 0, None
    for y in range(y0, y1):
        row = y * W
        for x in range(W):
            if a[row + x] != b[row + x]:
                n += 1
                box = [x, y, x, y] if box is None else [min(box[0], x), min(box[1], y), max(box[2], x), max(box[3], y)]
    return n, box


def write_png(path, w, h, rgb):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += rgb[y * w * 3:(y + 1) * w * 3]

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    png = (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
           + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b''))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(png)


def px_rgb(v):
    r, g, b = (v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3
    return r, g, b


def cmd_bands(args):
    run_a, run_b, ticks = args[0], args[1], [int(t) for t in args[2:]]
    for t in ticks:
        a, b = load_frame(run_a, t), load_frame(run_b, t)
        for name, (y0, y1) in BANDS.items():
            n, box = diff_box(a, b, y0, y1)
            print('tick %d %-13s mismatches %6d box %s' % (t, name, n, box))


def cmd_crop(args):
    run_a, run_b, tick, rect, out = args[0], args[1], int(args[2]), args[3], args[4]
    x0, y0, x1, y1 = map(int, rect.split(','))
    a, b = load_frame(run_a, tick), load_frame(run_b, tick)
    s = 5
    w, h = (x1 - x0) * s, (y1 - y0) * s
    panels = [bytearray(w * h * 3), bytearray(w * h * 3), bytearray(w * h * 3)]
    for yy in range(h):
        y = y0 + yy // s
        for xx in range(w):
            x = x0 + xx // s
            o = (yy * w + xx) * 3
            panels[0][o:o + 3] = bytes(px_rgb(a[y * W + x]))
            panels[1][o:o + 3] = bytes(px_rgb(b[y * W + x]))
            if a[y * W + x] != b[y * W + x]:
                panels[2][o:o + 3] = b'\xff\x00\x00'
            else:
                panels[2][o:o + 3] = b'\x28\x28\x28'
    gap = 6
    total_w = 3 * w + 2 * gap
    canvas = bytearray(b'\x80' * (total_w * h * 3))
    for p, buf in enumerate(panels):
        xo = p * (w + gap)
        for y in range(h):
            canvas[(y * total_w + xo) * 3:(y * total_w + xo + w) * 3] = buf[y * w * 3:(y + 1) * w * 3]
    write_png(out, total_w, h, bytes(canvas))
    print('wrote', out)


def parse_nitro_pixels(run):
    data = open(os.path.join(run_dir(run), 'fun_nitro_pixels.bin'), 'rb').read()
    recs, off = [], 0
    while off + 144 <= len(data):
        tick, pitch, rows, flag = struct.unpack_from('<4I', data, off)
        obj = data[off + 16:off + 144]
        base = struct.unpack_from('<I', obj, 0)[0]
        n = pitch * rows * 2
        p0 = off + 144
        recs.append({'tick': tick, 'pitch': pitch, 'rows': rows, 'base': base, 'obj': obj,
                     'pre': data[p0:p0 + n], 'post': data[p0 + n:p0 + 2 * n]})
        off = p0 + 2 * n
    return recs


def cmd_raster_match(args):
    pixel_run, frame_run, tick = args[0], args[1], int(args[2])
    frame = load_frame(frame_run, tick)
    recs = [r for r in parse_nitro_pixels(pixel_run) if r['tick'] == tick]
    last = {}
    for r in recs:
        last[r['base']] = r  # the final post-blit raster of each base
    for r in last.values():
        rows = [struct.unpack('<640H', r['post'][y * 1280:(y + 1) * 1280]) for y in range(220)]
        best = []
        for k in range(0, 241):
            eq = tot = 0
            for y in range(0, 220, 3):
                if y + k >= H:
                    break
                for x in range(0, 640, 5):
                    tot += 1
                    eq += rows[y][x] == frame[(y + k) * W + x]
            best.append((round(eq / max(tot, 1), 3), k))
        best.sort(reverse=True)
        print('raster %#x (last post-blit) best (match fraction, row offset): %s' % (r['base'], best[:3]))


def cmd_blit_origins(args):
    run, tick = args[0], int(args[1])
    recs = [r for r in parse_nitro_pixels(run) if r['tick'] == tick]
    for base in sorted({r['base'] for r in recs}):
        group = [r for r in recs if r['base'] == base]
        origins = sorted({struct.unpack_from('<ii', r['obj'], 0x50) for r in group})
        first = group[0]
        a = struct.unpack('<%dH' % (len(first['pre']) // 2), first['pre'])
        b = struct.unpack('<%dH' % (len(first['post']) // 2), first['post'])
        xs = [i % 640 for i, (p, q) in enumerate(zip(a, b)) if p != q]
        ys = [i // 640 for i, (p, q) in enumerate(zip(a, b)) if p != q]
        box = (min(xs), min(ys), max(xs), max(ys)) if xs else None
        print('raster %#x blits %d origin range %s first-blit change box %s' % (base, len(group), origins[:1] + origins[-1:], box))


def cmd_scene_types(args):
    run_a, run_b, ticks = args[0], args[1], [int(t) for t in args[2:]]
    def types(run, tick):
        data = open(os.path.join(run_dir(run), 'scene_sprite_sources_%06d.bin' % tick), 'rb').read()
        _, count = struct.unpack_from('<II', data, 0)
        off, out = 8, Counter()
        for _ in range(count):
            out[data[off + 0x0e]] += 1
            off += 44
        return count, dict(sorted(out.items()))
    for t in ticks:
        print('tick %d %s %s | %s %s' % (t, run_a, types(run_a, t), run_b, types(run_b, t)))


def cmd_pose(args):
    run_a, run_b, ticks = args[0], args[1], [int(t) for t in args[2:]]
    def rows(run):
        data = open(os.path.join(run_dir(run), 'fun_duel_pose.bin'), 'rb').read()
        out = {}
        for off in range(0, len(data), 64):
            v = struct.unpack_from('<16I', data, off)
            def dbl(lo, hi):
                return struct.unpack('<d', struct.pack('<II', lo, hi))[0]
            out[(v[0], v[1])] = (dbl(v[2], v[3]), dbl(v[4], v[5]), v[12])
        return out
    ra, rb = rows(run_a), rows(run_b)
    for t in ticks:
        for i in (0, 1):
            (xa, ya, ha), (xb, yb, hb) = ra[(t, i)], rb[(t, i)]
            print('tick %d P%d A x=%.4f y=%.4f hp=%d | B x=%.4f y=%.4f hp=%d' % (t, i, xa, ya, ha, xb, yb, hb))


COMMANDS = {'bands': cmd_bands, 'crop': cmd_crop, 'raster-match': cmd_raster_match,
            'blit-origins': cmd_blit_origins, 'scene-types': cmd_scene_types, 'pose': cmd_pose}


def main(argv):
    if len(argv) < 2 or argv[1] not in COMMANDS:
        print(__doc__)
        return 2
    COMMANDS[argv[1]](argv[2:])
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
