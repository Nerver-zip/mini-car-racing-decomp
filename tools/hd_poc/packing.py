"""Texture pack writer for the MCRE-02 PoC: BC7 mode 6 encoder, mips, table."""
import struct

import numpy as np
from PIL import Image

RGBA8, BC7 = 0, 1
WEIGHTS = np.array([0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64], np.float32) / 64


def bc7(rgb):
    """Encode opaque HxWx3 uint8 (sides divisible by 4) as BC7 mode 6."""
    h, w, _ = rgb.shape
    b = rgb.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
    # Small groups stay in the CPU cache, several times faster than one pass.
    return b"".join(bc7_blocks(b[i:i + 2048].astype(np.float32)) for i in range(0, len(b), 2048))


def bc7_blocks(b):
    mean = b.mean(1, keepdims=True)
    d = b - mean
    cov = np.einsum("nki,nkj->nij", d, d)
    axis = np.take_along_axis(cov, np.trace(cov, axis1=1, axis2=2)[:, None, None].astype(int) * 0 +
                              np.argmax(np.einsum("nii->ni", cov), 1)[:, None, None], 1)[:, 0]
    for _ in range(4):
        axis = np.einsum("nij,nj->ni", cov, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=1, keepdims=True), 1e-6)
    t = np.einsum("nki,ni->nk", d, axis)
    ends = [mean[:, 0] + axis * t.min(1)[:, None], mean[:, 0] + axis * t.max(1)[:, None]]

    def quantize(e):  # 7 bits plus a shared low bit of 1, so alpha stays 255
        return np.clip(np.rint((e - 1) / 2), 0, 127).astype(np.uint8)

    def assign(q0, q1):
        e0, e1 = q0 * 2.0 + 1, q1 * 2.0 + 1
        span = e1 - e0
        s = np.einsum("nki,ni->nk", b - e0[:, None], span) / np.maximum((span ** 2).sum(1), 1e-6)[:, None]
        return np.abs(np.clip(s, 0, 1)[..., None] - WEIGHTS).argmin(-1).astype(np.uint8)

    q0, q1 = map(quantize, ends)
    index = assign(q0, q1)
    f = WEIGHTS[index]  # one least-squares refit of the end points
    aa, bb, ab = ((1 - f) ** 2).sum(1), (f ** 2).sum(1), (f * (1 - f)).sum(1)
    det = aa * bb - ab * ab
    x0, x1 = np.einsum("nk,nki->ni", 1 - f, b), np.einsum("nk,nki->ni", f, b)
    good = det > 1e-3
    safe = np.where(good, det, 1)[:, None]
    q0 = np.where(good[:, None], quantize((bb[:, None] * x0 - ab[:, None] * x1) / safe), q0)
    q1 = np.where(good[:, None], quantize((aa[:, None] * x1 - ab[:, None] * x0) / safe), q1)
    index = assign(q0, q1)
    flip = index[:, 0] >= 8  # the first index stores three bits only
    q0, q1 = np.where(flip[:, None], q1, q0), np.where(flip[:, None], q0, q1)
    index = np.where(flip[:, None], 15 - index, index).astype(np.uint64)
    low = np.full(len(b), 1 << 6, np.uint64)
    bit = 7
    for c in range(3):
        for q in q0, q1:
            low |= q[:, c].astype(np.uint64) << np.uint64(bit)
            bit += 7
    low |= np.uint64((127 | 127 << 7) << bit)
    low |= np.uint64(1) << np.uint64(63)
    high = np.ones(len(b), np.uint64) | index[:, 0] << np.uint64(1)
    for k in range(1, 16):
        high |= index[:, k] << np.uint64(4 * k)
    return np.stack([low, high], 1).tobytes()


def decode_bc7(data, w, h):
    """Inverse of bc7(), for measuring the encoder error."""
    v = np.frombuffer(data, np.uint64).reshape(-1, 2)
    e = [((v[:, 0] >> np.uint64(7 + 7 * k)) & np.uint64(127)).astype(np.float32) * 2 + 1 for k in range(6)]
    index = np.stack([(v[:, 1] >> np.uint64(1)) & np.uint64(7)] +
                     [(v[:, 1] >> np.uint64(4 * k)) & np.uint64(15) for k in range(1, 16)], 1).astype(int)
    f = WEIGHTS[index]
    rgb = np.stack([e[2 * c][:, None] * (1 - f) + e[2 * c + 1][:, None] * f for c in range(3)], -1)
    return (rgb.reshape(h // 4, w // 4, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h, w, 3) + 0.5).astype(np.uint8)


def halve(a):
    h, w = a.shape[0] // 2, a.shape[1] // 2
    return (a[:h * 2, :w * 2].reshape(h, 2, w, 2, -1).astype(np.float32).mean((1, 3)) + 0.5).astype(np.uint8)


def texture(image, compress=False, levels=1):
    """Return (format, w, h, levels, bytes)."""
    h, w = image.shape[:2]
    out = b""
    for _ in range(levels):
        if compress:
            out += bc7(image[..., :3])
        else:
            rgba = image if image.shape[2] == 4 else np.dstack([image, np.full(image.shape[:2], 255, np.uint8)])
            out += rgba.tobytes()
        image = halve(image)
    return BC7 if compress else RGBA8, w, h, levels, out


def write_pack(path, entries):
    """entries: list of (name, (format, w, h, levels, bytes), (x, y, w, h) in game pixels)."""
    offset = 8 + 80 * len(entries)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sI", b"MHD1", len(entries)))
        for name, (fmt, w, h, levels, data), rect in entries:
            f.write(struct.pack("<32s4I4f2Q", name.encode(), fmt, w, h, levels, *rect, offset, len(data)))
            offset += len(data)
        for _, (_, _, _, _, data), _ in entries:
            f.write(data)
    return offset


if __name__ == "__main__":  # encoder self-check on a real or synthetic image
    import sys
    a = np.array(Image.open(sys.argv[1]).convert("RGB")) if len(sys.argv) > 1 else \
        np.random.default_rng(1).integers(0, 255, (64, 64, 3), np.uint8)
    a = a[:a.shape[0] // 4 * 4, :a.shape[1] // 4 * 4]
    back = decode_bc7(bc7(a), a.shape[1], a.shape[0])
    print("BC7 PSNR %.2f dB" % (10 * np.log10(255 ** 2 / ((a.astype(float) - back) ** 2).mean())))
