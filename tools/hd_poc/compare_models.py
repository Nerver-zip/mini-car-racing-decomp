"""Run every candidate upscaler on the same course crops and build sheets.

usage: compare_models.py EXPORT_DIR TOOLS_DIR OUT_DIR
"""
import glob
import json
import os
import subprocess
import sys
import time

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from decode import read_pnm, smooth_decode

root, tools, out = sys.argv[1:4]
W, H = 224, 168
CROPS = {
    "arches": (1960, 380), "trees": (1900, 190), "billboards": (2170, 430), "sand": (1600, 440),
    "water": (1080, 560), "tunnel": (3340, 820), "bridge": (4280, 850), "grass": (2700, 830),
}
esr = f"{tools}/realesrgan/realesrgan-ncnn-vulkan"
w2x = glob.glob(f"{tools}/waifu2x/*/")[0]
cugan = glob.glob(f"{tools}/realcugan/*/")[0]


def esrgan(name, scale=4):
    return [esr, "-m", f"{tools}/upscayl-models", "-n", name, "-s", str(scale), "-f", "png"]


def waifu(model, noise, scale):
    return [f"{w2x}waifu2x-ncnn-vulkan", "-m", f"{w2x}{model}", "-n", str(noise), "-s", str(scale), "-f", "png"]


def realcugan(model, noise, scale):
    return [f"{cugan}realcugan-ncnn-vulkan", "-m", f"{cugan}{model}", "-n", str(noise), "-s", str(scale), "-f", "png"]


MODELS = {
    "waifu2x-photo-n0 2x": waifu("models-upconv_7_photo", 0, 2),
    "waifu2x-cunet-n1 2x": waifu("models-cunet", 1, 2),
    "waifu2x-photo-n1 4x": waifu("models-upconv_7_photo", 1, 4),
    "realcugan-se-cons 2x": realcugan("models-se", -1, 2),
    "realcugan-se-n0 4x": realcugan("models-se", 0, 4),
    "animevideov3 2x": esrgan("realesr-animevideov3", 2),
    "animevideov3 4x": esrgan("realesr-animevideov3", 4),
    "x4plus-anime 4x": esrgan("realesrgan-x4plus-anime"),
    "general-x4v3 4x": esrgan("RealESRGAN_General_x4_v3"),
    "general-wdn-x4v3 4x": esrgan("RealESRGAN_General_WDN_x4_v3"),
    "RealESRNet 4x": esrgan("RealESRNet_x4plus"),
    "RealESRGAN-x4plus 4x": esrgan("realesrgan-x4plus"),
    "NMKD-Siax 4x": esrgan("4x_NMKD-Siax_200k"),
    "Nomos8kSC 4x": esrgan("4xNomos8kSC"),
    "HFA2k 4x": esrgan("4xHFA2k"),
    "LSDIRplusC 4x": esrgan("4xLSDIRplusC"),
    "LSDIRCompactC3 4x": esrgan("4xLSDIRCompactC3"),
}


def scale2x(a):
    """AdvMAME2x / EPX, the classic pixel-art scaler."""
    p = np.pad(a, ((1, 1), (1, 1), (0, 0)), "edge").astype(np.int32)
    c, u, d, l, r = p[1:-1, 1:-1], p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]
    eq = lambda x, y: (np.abs(x - y).sum(-1) < 24)[..., None]
    free = ~eq(u, d) & ~eq(l, r)
    o = np.empty((a.shape[0] * 2, a.shape[1] * 2, 3), np.uint8)
    o[0::2, 0::2] = np.where(free & eq(l, u), l, c)
    o[0::2, 1::2] = np.where(free & eq(u, r), r, c)
    o[1::2, 0::2] = np.where(free & eq(l, d), l, c)
    o[1::2, 1::2] = np.where(free & eq(d, r), r, c)
    return o


def main():
    smooth, _, _ = smooth_decode(root)
    smooth = (smooth * 255 + 0.5).astype(np.uint8)
    rgb565 = read_pnm(f"{root}/map/original_rgb565.ppm")
    results = {name: {} for name in CROPS}
    for kind, image in ("smooth", smooth), ("rgb565", rgb565):
        os.makedirs(f"{out}/input_{kind}", exist_ok=True)
        for name, (x, y) in CROPS.items():
            Image.fromarray(image[y:y + H, x:x + W]).save(f"{out}/input_{kind}/{name}.png")
    timing = {}
    for label, command in MODELS.items():
        folder = f"{out}/{label.replace(' ', '_')}"
        os.makedirs(folder, exist_ok=True)
        start = time.time()
        run = subprocess.run(command + ["-i", f"{out}/input_smooth", "-o", folder], capture_output=True, text=True)
        timing[label] = {"seconds": round(time.time() - start, 2)}
        if run.returncode or len(os.listdir(folder)) != len(CROPS):
            print("FAILED", label, run.stderr[-300:])
            continue
        errors = []
        for name in CROPS:
            image = Image.open(f"{folder}/{name}.png").convert("RGB")
            back = np.array(image.resize((W, H), Image.BOX), np.float32)
            source = np.array(Image.open(f"{out}/input_smooth/{name}.png"), np.float32)
            errors.append(((back - source) ** 2).mean())
            results[name][label] = image
        timing[label]["round_trip_psnr"] = round(float(10 * np.log10(255 ** 2 / np.mean(errors))), 2)
        print(label, timing[label], flush=True)
    for name in CROPS:
        source = Image.open(f"{out}/input_smooth/{name}.png")
        results[name] = {
            "original RGB565 nearest": Image.open(f"{out}/input_rgb565/{name}.png").resize((W * 4, H * 4), 0),
            "bicubic": source.resize((W * 4, H * 4), Image.BICUBIC),
            "lanczos": source.resize((W * 4, H * 4), Image.LANCZOS),
            "scale2x twice": Image.fromarray(scale2x(scale2x(np.array(source)))),
        } | results[name]
        font = ImageFont.load_default(20)
        columns = 4
        rows = -(-len(results[name]) // columns)
        sheet = Image.new("RGB", (columns * (W * 4 + 8), rows * (H * 4 + 32)), (20, 20, 20))
        for k, (label, image) in enumerate(results[name].items()):
            x, y = k % columns * (W * 4 + 8), k // columns * (H * 4 + 32)
            if image.width != W * 4:
                image = image.resize((W * 4, H * 4), Image.BICUBIC)
            sheet.paste(image, (x, y + 28))
            ImageDraw.Draw(sheet).text((x + 6, y + 2), label, fill="white", font=font)
        sheet.save(f"{out}/sheet_{name}.png")
    json.dump(timing, open(f"{out}/timing.json", "w"), indent=1)


main()
