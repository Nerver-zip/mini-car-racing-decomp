#!/usr/bin/env python3
"""Attribute the bounded world-43 Missile differences to Original draw calls."""
from pathlib import Path
import struct

import numpy as np
from PIL import Image

ROOT = Path('analysis/raw/qa-harness')
PROBE = ROOT / 'mcr13-r199-w43-missile-draws/qa-io'
ORIGINAL = ROOT / 'mcr13-r190-w43-missile-visual/qa-io'
NATIVE = ROOT / 'mcr13-r197-w43-missile-paint'


def rgb565(image):
    rgb = np.asarray(image.convert('RGB')).astype(np.uint16)
    return (rgb[:, :, 0] >> 3) << 11 | (rgb[:, :, 1] >> 2) << 5 | (rgb[:, :, 2] >> 3)


for filename, object_size, header_size in (
    ('fun_missile_mesh_pixels.bin', 0x2e8, 20),
    ('fun_swarmer_shadow_pixels.bin', 0x2b0, 16),
):
    data = (PROBE / filename).read_bytes()
    frame_bytes = 640 * 220 * 2
    record_size = header_size + object_size + 2 * frame_bytes
    if len(data) != 2 * record_size:
        raise ValueError(f'{filename}: expected two complete draws')
    for offset in range(0, len(data), record_size):
        record = data[offset:offset + record_size]
        tick = struct.unpack_from('<I', record)[0]
        if tick not in (504, 544):
            raise ValueError(f'{filename}: unexpected tick {tick}')
        frame_offset = header_size + object_size
        before = np.frombuffer(record, dtype='<u2', count=640 * 220,
                               offset=frame_offset).reshape((220, 640))
        after = np.frombuffer(record, dtype='<u2', count=640 * 220,
                              offset=frame_offset + frame_bytes).reshape((220, 640))
        original = rgb565(Image.open(ORIGINAL / 'frames' / f'frame_{tick:06}.ppm'))[:220]
        probe = rgb565(Image.open(PROBE / 'frames' / f'frame_{tick:06}.ppm'))[:220]
        native = rgb565(Image.open(NATIVE / f'capture-track-0-tick-{tick - 104}.png'))[:220]
        x, y = (348, 210) if tick == 504 else (534, 147)
        region = np.zeros_like(original, dtype=bool)
        region[max(0, y - 20):y + 20, x - 30:x + 30] = True
        if ((original != probe) & region).any():
            raise ValueError('Original crop changed between captures')
        residual = (original != native) & region
        changed = before != after
        surviving = changed & (after == probe) & residual
        expected = 0 if filename == 'fun_missile_mesh_pixels.bin' else (8 if tick == 504 else 14)
        if int(surviving.sum()) != expected:
            raise ValueError(f'{filename}: draw attribution changed at tick {tick}')
        if filename == 'fun_missile_mesh_pixels.bin' and (changed & residual).any():
            raise ValueError('mesh unexpectedly overlaps residual')
        print(f'{filename} tick={tick} changed={changed.sum()} residual={residual.sum()} '
              f'surviving_residual={surviving.sum()}')
print('PASS: bounded Original missile draw attribution')
