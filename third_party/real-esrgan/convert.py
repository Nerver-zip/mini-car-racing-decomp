"""Convert the official Real-ESRGAN "compact" checkpoints for the game.

usage: python3 -I convert.py CHECKPOINT.pth OUT.net

Needs only NumPy. A checkpoint is a ZIP file with a pickle, so nothing but the
few names that tensors need may be loaded from it.

Output, little endian: "MCRNET1\\n", then as 32-bit numbers the channels, the
inner layers and the scale. For the first, every inner and the last layer
follow as half floats: weights [out][in][3][3], bias [out] and, except for the
last layer, the slope of each channel below zero.
"""
import collections
import io
import pickle
import struct
import sys
import zipfile

import numpy as np

archive = zipfile.ZipFile(sys.argv[1])
root = archive.namelist()[0].split("/")[0]


def tensor(storage, offset, size, stride, *_):
    count = int(np.prod(size))
    expected = [int(np.prod(size[i + 1:])) for i in range(len(size))]
    if list(stride) != expected:
        raise ValueError("unexpected tensor layout")
    return storage[offset:offset + count].reshape(size)


class Unpickler(pickle.Unpickler):
    allowed = {("collections", "OrderedDict"): collections.OrderedDict,
               ("torch._utils", "_rebuild_tensor_v2"): tensor,
               ("torch", "FloatStorage"): np.float32}

    def find_class(self, module, name):
        return self.allowed[module, name]

    def persistent_load(self, pid):
        _, kind, key, _, count = pid
        return np.frombuffer(archive.read(f"{root}/data/{key}"), kind)[:count]


state = Unpickler(io.BytesIO(archive.read(f"{root}/data.pkl"))).load()
state = state.get("params", state)
names = sorted({int(k.split(".")[1]) for k in state})
convolutions = [n for n in names if state[f"body.{n}.weight"].ndim == 4]
channels = state["body.0.weight"].shape[0]
last = state[f"body.{convolutions[-1]}.weight"].shape[0]
scale = int(round((last / 3) ** 0.5))
with open(sys.argv[2], "wb") as out:
    out.write(b"MCRNET1\n" + struct.pack("<3I", channels, len(convolutions) - 2, scale))
    for n in convolutions:
        parts = [state[f"body.{n}.weight"], state[f"body.{n}.bias"]]
        if n != convolutions[-1]:
            parts.append(state[f"body.{n + 1}.weight"])
        for part in parts:
            half = part.astype("<f2")
            if not np.isfinite(half).all():
                raise ValueError("a weight does not fit")
            out.write(half.tobytes())
print(f"{sys.argv[2]}: {channels} channels, {len(convolutions) - 2} inner layers, {scale}x")
