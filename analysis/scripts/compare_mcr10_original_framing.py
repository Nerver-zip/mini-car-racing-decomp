#!/usr/bin/env python3
"""Background-raster framing agreement, original screenshots vs native frames.

For each captured course the original runner screenshot (*-picker-146s.ppm,
1024x768, viewport at the top-left) is compared with the native
`mcr_race_viewer --drive --drive-capture-at 0` frame (640x460, files
mat_n<course>.ppm, kept by compare_mcr10_original_matrix.py in its temporary
directory). A pixel agrees when every channel is within 8. Negative controls:
the best match of the same screenshot against any other course's native frame,
and the best of an 8-pixel shift in each of the four directions. The metric is
whole-crop agreement (640x460 including the HUD, vehicle and shadow); the
screenshot is not frame-locked, so ~97 percent is expected. This is a framing
check, not full-image parity. Offline aid: needs local raw captures.
"""
import glob,re,sys,numpy as np
import os
REPO=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),"..",".."))
if len(sys.argv)!=2:
    sys.exit("usage: compare_mcr10_original_framing.py <dir with mat_n<course>.ppm native frames>")
NAT=sys.argv[1]
def ppm(p):
    d=open(p,'rb').read(); parts=d.split(b'\n',3); w,h=map(int,parts[1].split())
    return np.frombuffer(parts[3],dtype=np.uint8)[:w*h*3].reshape(h,w,3)
orig={}
dirs=glob.glob(REPO+"/analysis/raw/mcr10-start-grid/matrix/c*-m*")+[d for d in glob.glob(REPO+"/analysis/raw/mcr10-start-grid/seed-c*-m*") if re.search(r"seed-c(\d+)-m(\d)$",d)]
for d in sorted(dirs):
    c=int(re.search(r"c(\d+)-m(\d)$",d).group(1))
    if c in orig: continue
    g=glob.glob(d+"/*picker*.ppm")
    if g: orig[c]=(g[0],d)
nat={c:ppm(f"{NAT}/mat_n{c}.ppm") for c in range(35) if glob.glob(f"{NAT}/mat_n{c}.ppm")}
print(len(orig),"original screenshots,",len(nat),"native frames")
def agree(o,n,shift=(0,0)):
    """Fraction of overlapping pixels within 8 per channel when the native frame is
    placed at (shift) on the original crop (negative shifts crop the native frame)."""
    h,w=n.shape[:2]; dx,dy=shift
    ox0,oy0=max(dx,0),max(dy,0); nx0,ny0=max(-dx,0),max(-dy,0)
    ww=min(w-nx0,o.shape[1]-ox0); hh=min(h-ny0,o.shape[0]-oy0)
    diff=np.abs(o[oy0:oy0+hh,ox0:ox0+ww].astype(int)-n[ny0:ny0+hh,nx0:nx0+ww].astype(int)).max(axis=2)
    return float((diff<=8).mean()*100)
res=[]
for c in sorted(orig):
    o=ppm(orig[c][0])
    if c not in nat: continue
    a=agree(o,nat[c])
    other=[x for x in nat if x!=c]
    ctrl=max(agree(o,nat[x]) for x in other)          # best wrong-course match
    s8=max(agree(o,nat[c],sh) for sh in ((8,0),(-8,0),(0,8),(0,-8)))  # 8-px shift, 4 directions
    res.append((c,a,ctrl,s8))
for c,a,ctrl,s8 in res: print(f"course {c:2d}: match {a:5.1f}%  best-wrong-course {ctrl:5.1f}%  8px-shift {s8:5.1f}%")
print("min match %.1f%%, max wrong-course control %.1f%%, max 8px-shift %.1f%%"%(min(r[1] for r in res),max(r[2] for r in res),max(r[3] for r in res)))
