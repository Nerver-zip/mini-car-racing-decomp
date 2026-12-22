"""High-precision decode of the exported course art (MCRE-02 PoC).

The original tile codec stores YIQ samples with 8 fractional bits and
half-resolution chroma. The game drops both to RGB565. This keeps them, so the
result has 8-bit colour without dithering or banding and smooth chroma. Every
value still comes from the original coefficients.
"""
import numpy as np
from PIL import Image

ONE = 0x20000000
G0 = 0x102AD7E0


def read_pnm(path):
    """PPM/PGM through Pillow, RGBA PAM by hand."""
    data = open(path, "rb").read()
    if not data.startswith(b"P7"):
        return np.array(Image.open(path))
    head, body = data.split(b"ENDHDR\n", 1)
    fields = dict(line.split(b" ", 1) for line in head.splitlines()[1:])
    shape = int(fields[b"HEIGHT"]), int(fields[b"WIDTH"]), int(fields[b"DEPTH"])
    return np.frombuffer(body, np.uint8).reshape(shape)


def upsample2(plane, method=Image.BICUBIC):
    h, w = plane.shape
    return np.array(Image.fromarray(plane.astype(np.float32), "F").resize((w * 2, h * 2), method))


def smooth_decode(root):
    """Return the course as float RGB in 0..1, plus origin and coverage."""
    x0, y0, w, h = map(int, open(f"{root}/map/info.txt").read().split())
    raw = np.fromfile(f"{root}/map/working_yiq.u16", np.uint16).astype(np.float32) / 256 - 0.5
    n = w * h
    luma = np.clip(raw[:n].reshape(h, w), 0, 127.5)
    # The game floors chroma to even steps; 0.5 is that floor's mean offset.
    i = (raw[n:n + n // 4].reshape(h // 2, w // 2) - 0.5) / 2
    q = (raw[n + n // 4:].reshape(h // 2, w // 2) - 0.5) / 2
    i, q = upsample2(i), upsample2(q)
    y = luma * 0x400000
    rgb = np.stack([
        y + G0 - 0x2D0EA020 + i * 0x9349CF + q * 0x53D473,
        y + G0 - i * 0x29DAF8 - q * 0x577BC7,
        y + G0 - 0x17A493A0 - i * 0xAACA03 + q * 0xE697E1,
    ], -1) / ONE
    coverage = np.array(Image.open(f"{root}/map/coverage.pgm")).repeat(16, 0).repeat(16, 1) > 0
    return np.clip(rgb, 0, 1), coverage, (x0, y0)
