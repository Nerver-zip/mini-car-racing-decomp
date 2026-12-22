"""Build the texture packs of the MCRE-02 PoC from the exported original art.

usage: enhance.py EXPORT_DIR TOOLS_DIR OUT_DIR [PACK ...] [--scale 2|3|4]

Packs: original (no enhancement), clean, natural, photo, mix (default choice).
Everything runs locally; the exported originals are only read.
"""
import argparse
import json
import os
os.environ.setdefault("OMP_NUM_THREADS", "1")  # one process per page is enough
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
import shutil
import subprocess
import time
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image
from scipy import ndimage

from decode import read_pnm, smooth_decode
from packing import texture, write_pack

BORDER = 256   # game pixels added around the course
CORE = 512     # page size in game pixels
MARGIN = 8     # stored around each page for filtering
CONTEXT = 32   # given to the network around each page, then cut off
MODELS = {
    "clean": ("models", "realesr-animevideov3-x4"),
    "natural": ("upscayl-models", "RealESRGAN_General_WDN_x4_v3"),
    "photo": ("models", "realesrgan-x4plus"),
}
timing = {}


def timed(name, start):
    timing[name] = round(time.time() - start, 2)
    print(f"  {name}: {timing[name]} s", flush=True)


def upscale(images, model, work, label):
    """Run one network over a dict of uint8 images; results are 4x."""
    folder, name = MODELS[model]
    src, dst = f"{work}/{label}_in", f"{work}/{label}_{model}"
    for path in src, dst:
        shutil.rmtree(path, ignore_errors=True)
        os.makedirs(path)
    for key, image in images.items():
        Image.fromarray(image).save(f"{src}/{key}.png", compress_level=1)
    start = time.time()
    tool = f"{args.tools}/realesrgan"
    models = f"{tool}/models" if folder == "models" else f"{args.tools}/{folder}"
    run = subprocess.run([f"{tool}/realesrgan-ncnn-vulkan", "-m", models, "-n", name, "-s", "4", "-f", "png",
                          "-i", src, "-o", dst] + args.ncnn, capture_output=True, text=True)
    timed(f"{label} network {name}", start)
    result = {}
    for key, image in images.items():
        result[key] = np.array(Image.open(f"{dst}/{key}.png").convert("RGB"))
        # The tool reports success and writes black images when a model is missing.
        if result[key].shape[0] != image.shape[0] * 4 or abs(result[key].mean() - image.mean()) > 12:
            raise SystemExit(f"{name} failed on {key}: {run.stderr[-400:]}")
    return result


def resize(a, w, h, method=Image.BICUBIC):
    planes = [np.array(Image.fromarray(a[..., c].astype(np.float32), "F").resize((w, h), method))
              for c in range(a.shape[2])]
    return np.stack(planes, -1)


def restore_grain(big, small):
    """Give back what the network removed, except its edge repairs.

    The difference to the source at source resolution is mostly fine grain and
    colour drift (small) or stair steps the network straightened (large). Keep
    the first kind and drop the second.
    """
    h, w = small.shape[:2]
    small = small.astype(np.float32)
    residual = small - resize(big, w, h, Image.BOX)
    drift = np.stack([ndimage.gaussian_filter(residual[..., c], 6) for c in range(3)], -1)
    fine = residual - drift
    level = np.abs(fine).max(-1, keepdims=True)
    fine *= np.exp(-(level / 16.0) ** 2)
    return np.clip(big + resize(drift + fine, w * 4, h * 4), 0, 255)


def natural_mask(small):
    """1 where the ground looks grown (grass, soil, leaves), 0 on built surfaces."""
    a = ndimage.gaussian_filter(small.astype(np.float32), (2.5, 2.5, 0))
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    earthy = (g - b) / (np.maximum(r, g) + 12)
    red = (r - g) / (r + 12)
    vote = (np.clip((earthy - 0.13) / 0.10, 0, 1) * np.clip((0.42 - red) / 0.08, 0, 1))
    vote = ndimage.gaussian_filter(vote, 5)
    return np.clip((vote - 0.35) / 0.3, 0, 1)


def fill_border(rgb, covered):
    """Continue the art past its edge by mirroring it at the nearest covered pixel."""
    h, w = covered.shape
    distance, (yy, xx) = ndimage.distance_transform_edt(~covered, return_indices=True)
    y, x = np.mgrid[:h, :w]
    my, mx = np.clip(2 * yy - y, 0, h - 1), np.clip(2 * xx - x, 0, w - 1)
    usable = covered[my, mx]
    filled = np.where(usable[..., None], rgb[my, mx], rgb[yy, xx])
    blur = np.stack([ndimage.gaussian_filter(filled[..., c], 3) for c in range(3)], -1)
    soft = (~covered & ~usable)[..., None]
    filled = np.where(soft, blur, filled)
    return np.where(covered[..., None], rgb, filled), distance


def compress_page(job):
    name, image, rect, compress, levels = job
    return name, texture(image, compress, levels), rect


def pages(covered):
    h, w = covered.shape
    near = ndimage.binary_dilation(covered[::16, ::16], iterations=14).repeat(16, 0).repeat(16, 1)[:h, :w]
    for y in range(0, h, CORE):
        for x in range(0, w, CORE):
            if near[y:y + CORE, x:x + CORE].any():
                yield x, y


def cut(image, x, y, margin):
    h, w = image.shape[:2]
    yy = np.clip(np.arange(y - margin, y + CORE + margin), 0, h - 1)
    xx = np.clip(np.arange(x - margin, x + CORE + margin), 0, w - 1)
    return image[np.ix_(yy, xx)]


def car_images():
    palette = np.fromfile(f"{args.export}/vehicle/palette.u32", np.uint32)
    result = {}
    for line in open(f"{args.export}/vehicle/info.txt"):
        f = line.split()
        if f[0] != "texture":
            continue
        index = read_pnm(f"{args.export}/vehicle/indices_{f[1]}.pgm").astype(int) + int(f[5])
        word = palette[np.minimum(index, len(palette) - 1)]
        result[int(f[1])] = np.stack([word >> 16 & 255, word >> 8 & 255, word & 255], -1).astype(np.uint8)
    return result


def sprite_images():
    result = {}
    for bank in sorted(os.listdir(f"{args.export}/sprites")):
        for line in open(f"{args.export}/sprites/{bank}/frames.txt"):
            i, w, h, x, y = map(int, line.split())
            result[f"{bank}/{i}"] = read_pnm(f"{args.export}/sprites/{bank}/{i:03d}.pam"), (x, y, w, h)
    return result


def enlarge_rgba(image, scale):
    """Bicubic on premultiplied colour, so transparent texels never bleed in."""
    a = image.astype(np.float32) / 255
    pre = np.dstack([a[..., :3] * a[..., 3:], a[..., 3:]])
    pre = np.pad(pre, ((1, 1), (1, 1), (0, 0)))
    h, w = pre.shape[:2]
    pre = np.clip(resize(pre, w * scale, h * scale), 0, 1)
    pre[..., :3] = np.minimum(pre[..., :3], pre[..., 3:])
    return (pre * 255 + 0.5).astype(np.uint8)


def enlarge_glyph(coverage, scale):
    """HUD letters: Lanczos, then a steeper edge. No network involved."""
    a = np.pad(coverage.astype(np.float32) / 255, 2)[..., None]
    h, w = a.shape[:2]
    big = resize(a, w * scale, h * scale, Image.LANCZOS)[..., 0]
    big = np.clip((big - 0.5) * scale * 0.55 + 0.5, 0, 1)
    v = (big * 255 + 0.5).astype(np.uint8)
    return np.dstack([v] * 4)


def pad_edge(image, size=16):
    return np.pad(image, ((size, size), (size, size), (0, 0)), "edge")


def main():
    names = args.packs or ["original", "clean", "natural", "photo", "mix"]
    scale = args.scale
    os.makedirs(args.out, exist_ok=True)
    work = f"{args.out}/work"
    start = time.time()
    x0, y0, w, h = map(int, open(f"{args.export}/map/info.txt").read().split())
    smooth, covered, _ = smooth_decode(args.export)
    game = read_pnm(f"{args.export}/map/original_rgb565.ppm")
    codes = np.pad(read_pnm(f"{args.export}/map/visibility.pgm"), BORDER)
    covered = np.pad(covered, BORDER)
    room = ((BORDER, BORDER), (BORDER, BORDER), (0, 0))
    smooth, distance = fill_border(np.pad(smooth, room), covered)
    smooth = (smooth * 255 + 0.5).astype(np.uint8)
    game, _ = fill_border(np.pad(game, room), covered)
    x0, y0 = x0 - BORDER, y0 - BORDER
    timed("decode and border", start)
    where = list(pages(covered))
    print(f"  {len(where)} pages of {CORE}x{CORE} game pixels", flush=True)

    def place(x, y):
        return x0 + x - MARGIN, y0 + y - MARGIN, CORE + 2 * MARGIN, CORE + 2 * MARGIN

    pool = ProcessPoolExecutor(args.jobs)
    cars, sprites = car_images(), sprite_images()
    glyphs, images = {}, {}
    for file in sorted(os.listdir(f"{args.export}/hud")):
        (glyphs if file.endswith("pgm") else images)[file.split(".")[0]] = read_pnm(f"{args.export}/hud/{file}")

    if "original" in names:
        start = time.time()
        jobs = [(f"map/{i}", cut(game, x, y, MARGIN), place(x, y), False, 1) for i, (x, y) in enumerate(where)]
        entries = [compress_page(j) for j in jobs]
        flags = np.dstack([(codes & 6 > 0) * 255, (codes & 4 > 0) * 255, (codes & 1) * 255,
                           np.clip(255 - distance * 16, 0, 255)]).astype(np.uint8)
        entries.append(("mask", texture(flags), (x0, y0, flags.shape[1], flags.shape[0])))
        entries += [(f"car/{i}", texture(a), (0, 0, a.shape[1], a.shape[0])) for i, a in cars.items()]
        entries += [(k, texture(enlarge_rgba(a, 1)), (r[0] - 1, r[1] - 1, r[2] + 2, r[3] + 2))
                    for k, (a, r) in sprites.items()]
        entries += [(f"hud/{k}", texture(np.dstack([np.pad(a, 2)] * 4)), (-2, -2, a.shape[1] + 4, a.shape[0] + 4))
                    for k, a in glyphs.items()]
        entries += [(f"hud/{k}", texture(a), (0, 0, a.shape[1], a.shape[0])) for k, a in images.items()]
        size = write_pack(f"{args.out}/original.pack", entries)
        timed("write original", start)
        timing["bytes original"] = size

    wanted = [n for n in names if n != "original"]
    if wanted:
        needed = {m for n in wanted for m in (("clean", "natural") if n == "mix" else (n,))}
        source = {f"{i:03d}": cut(smooth, x, y, CONTEXT) for i, (x, y) in enumerate(where)}
        car_source = {str(i): pad_edge(a) for i, a in cars.items()}
        hud_source = {k: pad_edge(a) for k, a in images.items()}
        ground = {m: upscale(source, m, work, "map") for m in sorted(needed)}
        car = {m: upscale(car_source, m, work, "car") for m in sorted(needed)}
        hud = upscale(hud_source, "clean", work, "hud")
        mask = natural_mask(smooth)
        for name in wanted:
            start = time.time()
            jobs, trim = [], (CONTEXT - MARGIN) * 4
            for i, (x, y) in enumerate(where):
                key = f"{i:03d}"
                if name == "mix":
                    m = cut(mask, x, y, CONTEXT)[..., None]
                    n = m.shape[0] * 4
                    m = resize(m, n, n, Image.BILINEAR)
                    big = (restore_grain(ground["clean"][key].astype(np.float32), source[key]) * (1 - m) +
                           restore_grain(ground["natural"][key].astype(np.float32), source[key]) * m)
                else:
                    big = ground[name][key].astype(np.float32)
                big = big[trim:-trim, trim:-trim]
                n = (CORE + 2 * MARGIN) * scale
                if scale != 4:
                    big = np.clip(resize(big, n, n, Image.LANCZOS), 0, 255)
                jobs.append((f"map/{i}", (big + 0.5).astype(np.uint8), place(x, y), True, 3))
            timed(f"compose {name}", start)
            start = time.time()
            entries = list(pool.map(compress_page, jobs))
            timed(f"compress {name}", start)
            for i, a in cars.items():
                big = car["clean" if name == "mix" else name][str(i)].astype(np.float32)
                if name == "mix":
                    big = restore_grain(big, car_source[str(i)])
                big = (big[64:-64, 64:-64] + 0.5).astype(np.uint8)
                entries.append((f"car/{i}", texture(big, levels=4), (0, 0, a.shape[1], a.shape[0])))
            for k, (a, r) in sprites.items():
                entries.append((k, texture(enlarge_rgba(a, 4)), (r[0] - 1, r[1] - 1, r[2] + 2, r[3] + 2)))
            for k, a in glyphs.items():
                entries.append((f"hud/{k}", texture(enlarge_glyph(a, 4), levels=2),
                                (-2, -2, a.shape[1] + 4, a.shape[0] + 4)))
            for k, a in images.items():
                entries.append((f"hud/{k}", texture(hud[k][64:-64, 64:-64], levels=2), (0, 0, a.shape[1], a.shape[0])))
            label = name if scale == 4 else f"{name}{scale}x"
            timing[f"bytes {label}"] = write_pack(f"{args.out}/{label}.pack", entries)
            Image.fromarray((mask * 255).astype(np.uint8)).save(f"{args.out}/natural_mask.png")
    log = f"{args.out}/timing.json"
    old = json.load(open(log)) if os.path.exists(log) else {}
    json.dump(old | timing, open(log, "w"), indent=1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("export")
    parser.add_argument("tools")
    parser.add_argument("out")
    parser.add_argument("packs", nargs="*")
    parser.add_argument("--scale", type=int, default=4, choices=(2, 3, 4))
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--ncnn", nargs="*", default=[], help="extra arguments for realesrgan-ncnn-vulkan, e.g. -g 1")
    args = parser.parse_args()
    main()
