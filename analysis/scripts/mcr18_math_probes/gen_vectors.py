import random, struct
from mpmath import mp, mpf, workprec
import mpmath
mp.prec = 300
def rd(v): return float(mpf(v))
def rf(v):
    with workprec(24): r = +mpf(v)
    return float(r)
def rl(v):
    with workprec(64): r = +mpf(v)
    hi = float(r); lo = float(r - hi); return hi, lo
P66 = mpmath.floor(mp.pi/2*2**65)/mpf(2)**65
def x87(fn, x):
    k = mpmath.nint(x / P66); r = x - k*P66; q = int(k) % 4
    s, c = mpmath.sin(r), mpmath.cos(r)
    if fn == "sin": v = [s, c, -s, -c][q]
    elif fn == "cos": v = [c, -s, -c, s][q]
    else: v = s/c if q % 2 == 0 else -c/s
    return rl(v)
rng = random.Random(18)
F = float.fromhex
xs = [0.5, 1.0, -2.0, 3.0, 6.0, F("0x1.921fb54442d18p0"), F("-0x1.921fb54442d18p1"), F("0x1.2d97c7f3321d2p2"), 1e-9, F("0x1.128f08c1eca5cp+1"), 100.0, -1234.5678]
xs += [rng.uniform(-8, 8) for _ in range(20)]
ys = [rng.uniform(-8, 8) for _ in xs]
h = lambda d: float.hex(d)
out = []
for x, y in zip(xs, ys):
    xf = rf(x); yf = rf(y)
    t = mpf(x) * mpf("0.09") if False else x * 0.09
    row = [x, y, rd(mpmath.sin(x)), rd(mpmath.cos(x)), rd(mpmath.tan(t)), rd(mpmath.atan(x)), rd(mpmath.atan2(y, x)), rd(mpmath.hypot(x, y)),
           rd(mpmath.power(mpf(abs(x)*0.5+0.25), mpf(1.1))), rf(mpmath.sin(xf)), rf(mpmath.cos(xf)), rf(mpmath.atan2(yf, xf)),
           *x87("sin", x), *x87("cos", x), rl(mpmath.atan2(y, x))[0], rl(mpmath.atan2(y, x))[1]]
    out.append("    {" + ", ".join(h(v) for v in row) + "},")
print("\n".join(out))
