"""Drop the plain red cloth from Maine's Meshy flag (frameflag1), keeping the pole, rings, anvil finial and base.

The flag was modelled with a flat blank banner on its rings so Meshy would place the rings; in the game our own portrait
banner flies instead. The cloth is the flat slab (|z| < 0.06, -0.74 < y < 0.86 in Meshy's Y-up units) off the pole's
-X side: a face goes if its centre is past x = --x-cut, or is cloth-red in the base colour map and within 0.2 of it.
Unused vertices, UVs and normals are dropped and the faces renumbered, so the converter's bounding box is the pole's.

  python3 scripts/strip_meshy_flag_cloth.py <meshy>/model.obj <meshy>/base_color.png <out>.obj 0.012

frameflag2 adds options for other cloths (the Maine defaults are unchanged): --z-slab (half-thickness of the cloth slab),
--near (how far past the cut a cloth-coloured face still goes) and --cloth red|plum|lightblue (the colour test).
  Persiana: 0.06 --z-slab 0.012 --near 0.05 --cloth plum
  Birman:   -0.012 --z-slab 0.006 --near 0.03 --cloth lightblue
"""

import sys

import numpy as np
from PIL import Image

import argparse

ap = argparse.ArgumentParser()
ap.add_argument("src"); ap.add_argument("tex"); ap.add_argument("dst"); ap.add_argument("xcut", type=float)
ap.add_argument("--z-slab", type=float, default=0.06)
ap.add_argument("--near", type=float, default=0.2)
ap.add_argument("--cloth", choices=["red", "plum", "lightblue"], default="red")
args = ap.parse_args()
src, tex, dst, xcut = args.src, args.tex, args.dst, args.xcut


def is_cloth(col) -> bool:
    r, g, b = col
    if args.cloth == "plum":
        return r > g * 2 and b > g * 1.6
    if args.cloth == "lightblue":
        return b > 0.5 and b > r * 1.3
    return r > g * 1.6 and r > b * 1.4
lines = open(src).read().splitlines()
V, T, N = [], [], []
for l in lines:
    p = l.split()
    if p and p[0] == "v":
        V.append([float(x) for x in p[1:4]])
    elif p and p[0] == "vt":
        T.append([float(x) for x in p[1:3]])
    elif p and p[0] == "vn":
        N.append(l)
V, T = np.array(V), np.array(T)
A = np.asarray(Image.open(tex).convert("RGB")).astype(float) / 255
H, W, _ = A.shape
faces = []
dropped = 0
for l in lines:
    p = l.split()
    if not p or p[0] != "f":
        continue
    idx = [q.split("/") for q in p[1:]]
    c = V[[int(i[0]) - 1 for i in idx]].mean(0)
    uv = T[[int(i[1]) - 1 for i in idx]].mean(0)
    col = A[int((1 - uv[1] % 1) * (H - 1)), int((uv[0] % 1) * (W - 1))]
    slab = abs(c[2]) < args.z_slab and -0.74 < c[1] < 0.86
    if slab and (c[0] < xcut or (is_cloth(col) and c[0] < xcut + args.near)):
        dropped += 1
        continue
    faces.append(idx)
maps: list[dict[int, int]] = [{}, {}, {}]
def remap(k: int, i: str) -> str:
    if not i:
        return ""
    old = int(i)
    return str(maps[k].setdefault(old, len(maps[k]) + 1))
out_f = ["f " + " ".join("/".join(remap(k, x) for k, x in enumerate(c)) for c in f) for f in faces]
inv = [sorted(m, key=m.get) for m in maps]
vlines = [[l for l in lines if l.startswith("v ")][o - 1] for o in inv[0]]
tlines = [[l for l in lines if l.startswith("vt ")][o - 1] for o in inv[1]]
nlines = [N[o - 1] for o in inv[2]]
out = ["# Flag pole, cloth stripped by scripts/strip_meshy_flag_cloth.py", "o model"] + vlines + tlines + nlines + out_f
open(dst, "w").write("\n".join(out) + "\n")
print(f"kept {len(faces)} faces, dropped {dropped}; {len(vlines)} vertices")
