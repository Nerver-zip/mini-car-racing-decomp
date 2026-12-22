"""Render the on-screen mode names of the PoC into labels.pack."""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from packing import texture, write_pack

TEXT = {
    "A Baseline": "A  Baseline: 640x480, original textures",
    "B Full HD": "B  Full HD: native 16:9, original textures",
    "C Enhanced textures": "C  Enhanced textures at 640x480",
    "D Full enhanced": "D  Full HD + enhanced textures",
    "E 4 to 3 native enhanced": "E  Native 4:3 + enhanced textures",
    "filter nearest": "Original textures: nearest", "filter bilinear": "Original textures: bilinear",
    "filter bicubic": "Original textures: bicubic", "border continued": "Course edge: continued art",
    "border original black": "Course edge: original (black)", "autopilot on": "Autopilot on",
    "autopilot off": "Autopilot off", "pack mix": "Textures: mix (default)",
    "pack clean": "Textures: clean (animevideov3)", "pack natural": "Textures: natural (general-wdn-x4v3)",
    "pack photo": "Textures: photo (RealESRGAN x4plus)", "pack mix2x": "Textures: mix at 2x",
    "pack mix3x": "Textures: mix at 3x",
}
font = ImageFont.load_default(30)
entries = []
for name, text in TEXT.items():
    w = int(font.getlength(text)) + 48
    image = Image.new("RGBA", (w, 56), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, w - 1, 55), 12, (0, 0, 0, 200))
    draw.text((24, 9), text, fill="white", font=font)
    a = np.array(image).astype(np.float32)
    a[..., :3] *= a[..., 3:] / 255
    entries.append((f"label/{name}"[:31], texture(a.astype(np.uint8)), (0, 0, w, 56)))
write_pack(sys.argv[1], entries)
