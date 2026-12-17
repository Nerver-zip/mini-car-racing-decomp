import sys, mpmath, struct
from mpmath import mp, mpf
mp.prec = 200
def rd(v):  # round mpf to nearest double
    return float(mpmath.mpf(v))
def rf(v):  # round to nearest float (via double is double rounding; do it properly)
    return struct.unpack('f', struct.pack('f', float(mpmath.mpf(v))))[0] if False else float(mpmath.nstr(v, 40)) and _rf(v)
def _rf(v):
    m = mpf(v)
    with mpmath.workprec(24):
        r = +m
    return float(r)
def rl(v):  # round to 64-bit mantissa, return (hi double, lo double)
    with mpmath.workprec(64):
        r = +mpf(v)
    hi = float(r); lo = float(r - hi)
    return hi, lo
names = ["sin","cos","tan","atan","atan2","hypot","pow","sinf","cosf","atanf","atan2f","sinl","cosl"]
files = sys.argv[1:]
data = {}
for f in files:
    lines = open(f).read().split("\n")
    rows = []
    for i in range(0, len(lines) - 1, 2):
        a = lines[i].split(); b = lines[i+1].split()
        rows.append([float.fromhex(t) for t in a] + [float.fromhex(b[1])])
    data[f] = rows
N = len(data[files[0]])
mis = {f: {n: 0 for n in names} for f in files}
for i in range(N):
    r0 = data[files[0]][i]
    x, y, z = r0[0], r0[1], r0[2]
    xf = _rf(x); yf = _rf(y)
    ref = {
      "sin": rd(mpmath.sin(x)), "cos": rd(mpmath.cos(x)), "tan": rd(mpmath.tan(z)), "atan": rd(mpmath.atan(x)),
      "atan2": rd(mpmath.atan2(y, x)), "hypot": rd(mpmath.hypot(x, y)), "pow": rd(mpmath.power(mpf(abs(x) * 0.5), mpf(1.1))),
      "sinf": _rf(mpmath.sin(xf)), "cosf": _rf(mpmath.cos(xf)), "atanf": _rf(mpmath.atan(xf)), "atan2f": _rf(mpmath.atan2(yf, xf)),
      "sinl": rl(mpmath.sin(x)), "cosl": rl(mpmath.cos(x)),
    }
    for f in files:
        r = data[f][i]
        got = dict(zip(names[:11], r[3:14]))
        got["sinl"] = (r[14], r[15]); got["cosl"] = (r[16], r[17])
        for n in names:
            if got[n] != ref[n]:
                mis[f][n] += 1
print("inputs", N)
for n in names:
    print(f"{n:7s}", "  ".join(f"{f.split('_')[-1][:-4]}={mis[f][n]}" for f in files))
