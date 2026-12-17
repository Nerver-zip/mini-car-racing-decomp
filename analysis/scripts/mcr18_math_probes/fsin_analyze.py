import sys
from mpmath import mp, mpf, sin, cos, floor, nint
mp.prec = 300
P66 = mpf(0x1921fb54442d18469) / mpf(2)**64  # 66-bit pi/2 (rounded?) 
P66_x87 = mpf.__new__  # placeholder
def ld(t):
    e, m = t.split(":"); e = int(e, 16); m = int(m, 16)
    s = -1 if e & 0x8000 else 1; e &= 0x7FFF
    if e == 0 and m == 0: return mpf(0)
    return s * mpf(m) * mpf(2) ** (e - 16383 - 63)
def ulp64(v):
    if v == 0: return mpf(0)
    e = int(floor(mp.log(abs(v), 2)))
    return mpf(2) ** (e - 63)
import collections
for pname, P in [("pi66_trunc", floor(mp.pi/2 * 2**65) / mpf(2)**65), ("pi66_round", nint(mp.pi/2 * 2**65) / mpf(2)**65), ("pi68", nint(mp.pi/2*2**67)/mpf(2)**67), ("exact", mp.pi/2)]:
    hist = collections.Counter(); bad = 0; n = 0
    for line in open(sys.argv[1]):
        a = line.split(); x = ld(a[0]); fs = ld(a[1]); fc = ld(a[2])
        k = nint(x / P); r = x - k * P
        q = int(k) % 4
        sv = [sin(r), cos(r), -sin(r), -cos(r)][q]
        cv = [cos(r), -sin(r), -cos(r), sin(r)][q]
        for got, exact in ((fs, sv), (fc, cv)):
            n += 1
            u = ulp64(exact)
            err = (got - exact) / u  # in ulps
            if abs(err) > 0.5: bad += 1
            hist[round(float(err) * 4) / 4] += 1
    print(pname, "not-CR:", bad, "/", n, "err histogram (ulp):", sorted(hist.items()))
