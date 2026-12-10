#!/usr/bin/env python3
"""Verify captured original Laser impact sprites and their animation state.

Input is the ignored qa-io directory of the documented r115 scene dump.
The dump contains an effect-manager snapshot and matching scene source records.
"""
import argparse
from pathlib import Path
import struct


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path)
    args = parser.parse_args()
    # At tick 518 the first two hits have occurred; at 596 the second pair
    # is freshly allocated, with the destruction effect in the third slot.
    samples = {518: (2, 0, 5), 596: (3, 0, 5), 600: (3, 0, 1),
               605: (3, 1, 2), 629: (3, 5, 2)}
    for tick, (expected_count, expected_frame, expected_delay) in samples.items():
        effects = (args.capture / f'scene_effects_{tick:06}.bin').read_bytes()
        sources = (args.capture / f'scene_sprite_sources_{tick:06}.bin').read_bytes()
        if len(effects) != 0x13d8 + 0x300 or len(sources) < 8:
            raise ValueError(f'{tick}: incomplete capture')
        count, = struct.unpack_from('<I', effects, 0x13b0)
        source_tick, source_count = struct.unpack_from('<II', sources)
        if count != expected_count or source_tick != tick or len(sources) != 8 + source_count * 44:
            raise ValueError(f'{tick}: unexpected manager or scene count')
        scene_entries = []
        for i in range(source_count):
            off = 8 + 44 * i
            ptr, = struct.unpack_from('<I', sources, off)
            received, = struct.unpack_from('<I', sources, off + 28)
            if received == 12:
                xyz = struct.unpack_from('<3f', sources, off + 32)
                scene_entries.append((ptr, sources[off + 24], xyz))
        selected = []
        for i in range(2):
            slot = effects[i * 36:(i + 1) * 36]
            local = struct.unpack_from('<3f', slot)
            world = struct.unpack_from('<3f', slot, 12)
            effect_id, delay = struct.unpack_from('<Hh', slot, 24)
            frame, layer, deleted, attachment, flags = struct.unpack_from('<BBBbB', slot, 28)
            if (effect_id, delay, frame, layer, deleted, attachment, flags) != (16, expected_delay, expected_frame, 0, 0, 1, 1):
                raise ValueError(f'{tick}: unexpected impact slot {i}')
            if not (-0.075 < local[0] < -0.065 and abs(abs(local[1]) - .03) < .001 and abs(local[2] - .04) < 1e-6):
                raise ValueError(f'{tick}: unexpected local anchor {i}')
            matches = [entry for entry in scene_entries if entry[1] == frame and
                       all(abs(a - b) < 1e-7 for a, b in zip(entry[2], world))]
            if len(matches) != 1:
                raise ValueError(f'{tick}: effect slot {i} has no unique scene source')
            selected.append(matches[0])
        if selected[1][0] - selected[0][0] != 36:
            raise ValueError(f'{tick}: scene sources are not adjacent effect slots')
        print(f'tick={tick} attached_car=1 effects=2 id=16 frame={expected_frame} delay={expected_delay} scene_sources=verified')


if __name__ == '__main__':
    main()
