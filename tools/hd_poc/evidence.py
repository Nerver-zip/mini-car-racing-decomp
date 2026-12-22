"""Build the comparison pictures, recordings and stability figures of the PoC.

usage: evidence.py CAPTURE_DIR OUT_DIR pictures|movies|stability

CAPTURE_DIR is filled by the game itself (MCR_HD_SHOTS / MCR_HD_RECORD). This
script only crops, enlarges with nearest neighbour, labels and tiles; it never
sharpens or recolours. Every tile of one picture comes from the same tick.
"""
import os
os.environ.setdefault("OMP_NUM_THREADS", "4")
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

NAMES = {"A": "A  baseline, 640x480", "B": "B  Full HD, original textures",
         "C": "C  640x480, enhanced textures", "D": "D  Full HD + enhanced textures",
         "E": "E  native 4:3 + enhanced textures"}
# tick: (name, crop centre in the 1920x1080 frame, crop width)
CROPS = {240: ("start_vehicle", (980, 500), 300), 700: ("bridge_fence", (1330, 420), 420),
         900: ("gantry_occlusion", (930, 500), 420), 1128: ("cables_transparency", (980, 520), 420),
         1500: ("signs", (1330, 200), 420), 1656: ("arches", (980, 520), 420),
         240.1: ("vegetation", (1500, 800), 480), 240.2: ("hud", (1690, 140), 420),
         860: ("skids_smoke", (900, 520), 420), 240.3: ("billboards", (900, 380), 420)}


def label(image, text, size=28):
    draw = ImageDraw.Draw(image)
    font = ImageFont.load_default(size)
    w = draw.textlength(text, font=font)
    draw.rectangle((0, 0, w + 20, size + 14), fill="black")
    draw.text((10, 5), text, fill="white", font=font)
    return image


def tile(images, columns, gap=6):
    w, h = images[0].size
    rows = -(-len(images) // columns)
    out = Image.new("RGB", (columns * (w + gap) - gap, rows * (h + gap) - gap), "white")
    for i, image in enumerate(images):
        out.paste(image, (i % columns * (w + gap), i // columns * (h + gap)))
    return out


def pictures(src, out):
    def shot(tick, look):
        return Image.open(f"{src}/tick{int(tick)}_{look}.png").convert("RGB")
    ticks = sorted({int(f[4:-6]) for f in os.listdir(src) if f.endswith("_A.png")})
    for tick in ticks:
        tile([label(shot(tick, k), NAMES[k], 40) for k in "ABCD"], 2).save(f"{out}/modes_tick{tick}.png")
    for tick, (name, (cx, cy), w) in CROPS.items():
        h = w * 5 // 8
        box = (cx - w // 2, cy - h // 2, cx + w // 2, cy + h // 2)
        tiles = []
        for k in "ABCD":
            # The HUD group sits at the picture's right edge, which differs by mode.
            moved = tuple(v - (240 if i % 2 == 0 else 0) for i, v in enumerate(box)) if name == "hud" and k in "AC" else box
            tiles.append(label(shot(tick, k).crop(moved).resize((w * 3, h * 3), Image.NEAREST), NAMES[k], 36))
        tile(tiles, 2).save(f"{out}/crop_{name}.png")


def movies(src, out):
    def run(inputs, graph, name, crf=20):
        command = ["ffmpeg", "-loglevel", "error", "-y"]
        for k in inputs:
            command += ["-i", f"{src}/movie_{k}.mp4"]
        subprocess.run(command + ["-filter_complex", graph, "-c:v", "libx264", "-preset", "slow", "-crf",
                                  str(crf), "-pix_fmt", "yuv420p", "-movflags", "+faststart", f"{out}/{name}"], check=True)
    # The divider sweeps slowly; both halves are the same frame of the same run.
    run("AD", "[0][1]blend=all_expr='if(lt(X,W*(0.5-0.42*cos(2*PI*T/8))),A,B)'[m];"
        "color=white:s=4x1080:r=60[l];[m][l]overlay=x='W*(0.5-0.42*cos(2*PI*t/8))-2':shortest=1", "wipe_A_D.mp4", 21)
    run("ABCD", "[0]scale=960:540:flags=area[a];[1]scale=960:540:flags=area[b];[2]scale=960:540:flags=area[c];"
        "[3]scale=960:540:flags=area[d];[a][b]hstack[t];[c][d]hstack[u];[t][u]vstack", "grid_A_B_C_D.mp4", 22)
    # Unscaled 960x540 windows around the car: true output pixels.
    run("ABCD", ";".join(f"[{i}]crop=960:540:480:270[{k}]" for i, k in enumerate("abcd")) +
        ";[a][b]hstack[t];[c][d]hstack[u];[t][u]vstack", "crop_A_B_C_D.mp4", 22)


def stability(src, out):
    """Undo the known camera motion between frames; what is left is shimmer."""
    camera = np.loadtxt(f"{src}/camera.csv", delimiter=",")
    lines = ["look, residual mean |delta| of 255 (static course, motion removed)"]
    for k in sorted(f[6] for f in os.listdir(src) if f.startswith("movie_")):
        read = subprocess.Popen(["ffmpeg", "-loglevel", "error", "-i", f"{src}/movie_{k}.mp4", "-vf", "format=gray",
                                 "-f", "rawvideo", "-"], stdout=subprocess.PIPE)
        previous, left = None, []
        for i in range(len(camera)):
            data = read.stdout.read(1920 * 1080)
            if len(data) < 1920 * 1080:
                break
            frame = np.frombuffer(data, np.uint8).reshape(1080, 1920).astype(np.float32)[620:960, 420:1500]
            if previous is not None and i % 6 == 0:
                step = camera[i, 1:] - camera[i - 1, 1:]
                if k in "AC":  # whole game pixels
                    step = np.floor(camera[i, 1:] + 0.5) - np.floor(camera[i - 1, 1:] + 0.5)
                if 0.2 < np.hypot(*step) < 12:
                    moved = ndimage.shift(previous, (-step[1] * 2.25, -step[0] * 2.25), order=3, mode="nearest")
                    left.append(np.abs(moved - frame)[40:-40, 40:-40].mean())
            previous = frame
        read.kill()
        lines.append(f"{k}, {np.mean(left):.2f} (n={len(left)})")
    print("\n".join(lines))
    open(f"{out}/stability.txt", "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    os.makedirs(sys.argv[2], exist_ok=True)
    globals()[sys.argv[3]](sys.argv[1], sys.argv[2])
