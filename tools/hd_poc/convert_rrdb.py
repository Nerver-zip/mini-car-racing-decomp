"""Write RRDBNet .pth weights as an ncnn model, optionally blended with another.

usage: convert_rrdb.py REFERENCE.param OUT_PREFIX A.pth [B.pth WEIGHT_OF_A]

The checkpoint is a zip with a pickle inside. Only tensors are rebuilt; any
other global in the pickle is refused, so the file cannot run code.
"""
import collections
import pickle
import shutil
import struct
import sys
import zipfile

import numpy as np


def load(path):
    archive = zipfile.ZipFile(path)
    pkl = next(n for n in archive.namelist() if n.endswith("data.pkl"))
    prefix = pkl[: -len("data.pkl")]

    def rebuild(storage, offset, size, stride, *_):
        return storage[offset : offset + int(np.prod(size))].reshape(size)

    class Reader(pickle.Unpickler):
        def find_class(self, module, name):
            if (module, name) == ("torch._utils", "_rebuild_tensor_v2"):
                return rebuild
            if (module, name) == ("collections", "OrderedDict"):
                return collections.OrderedDict
            if module == "torch" and name in ("FloatStorage", "HalfStorage"):
                return name
            raise pickle.UnpicklingError(f"refused {module}.{name}")

        def persistent_load(self, pid):
            kind = np.float32 if pid[1] == "FloatStorage" else np.float16
            return np.frombuffer(archive.read(f"{prefix}data/{pid[2]}"), kind).astype(np.float32)

    state = Reader(archive.open(pkl)).load()
    return state.get("params_ema", state.get("params", state))


def names():
    yield "conv_first"
    for block in range(23):
        for rdb in range(1, 4):
            for conv in range(1, 6):
                yield f"body.{block}.rdb{rdb}.conv{conv}"
    yield from ("conv_body", "conv_up1", "conv_up2", "conv_hr", "conv_last")


reference, out, first = sys.argv[1:4]
weights = load(first)
if len(sys.argv) > 4:
    other, share = load(sys.argv[4]), float(sys.argv[5])
    weights = {k: share * weights[k] + (1 - share) * other[k] for k in weights}
with open(out + ".bin", "wb") as f:
    for name in names():
        f.write(struct.pack("<I", 0))  # raw float32 tag
        f.write(weights[name + ".weight"].astype("<f4").tobytes())
        f.write(weights[name + ".bias"].astype("<f4").tobytes())
shutil.copyfile(reference, out + ".param")
