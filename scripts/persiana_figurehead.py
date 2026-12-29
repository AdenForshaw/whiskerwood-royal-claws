"""Lady Persiana's clipper without the teapot figurehead (Aden 29 Dec: "not in love with the teapot ... it doesn't look great").

The Meshy teapot sat in front of the stem, fused to it, with no proper hull behind it. This script:
  - takes out every hull face in front of the stem line under the bowsprit (the teapot, its gold bracket and the shards
    Meshy left behind it), keeping long faces (the bowsprit, stays) and the far-forward rigging;
  - lays a new cutwater over the bow front in her hull colour, from the forefoot up to the rail, so the stem is closed;
  - adds the head ornament, gilded with the same pixels as her gold hull stripe:
      A  a gilded crescent moon (her topsails' emblem) rising from a carved scroll at the head of the stem;
      B  the classic clipper finish: the scroll alone, with slim gold trailboards running back along the bow.
Everything else in the model and the maps is unchanged, and the bounding box is kept (RcShipPass fits by it).

Reads the clipper as committed at SOURCE_REV (after rebuild_persiana_sails.py), writes Portraits/SM_RCShip_Persiana.obj.
Then runs the tidy pass in persiana_tidy.py (see-through gaps closed, a clean gold stripe and bow rail cap) unless --no-tidy.
usage: python3 scripts/persiana_figurehead.py [--option A|B|teapot] [--no-tidy] [--out Portraits]
"""

from __future__ import annotations

import argparse
import math
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image

import persiana_tidy as tidy

SOURCE_REV = "09077a0"  # the clipper with the teapot, as in build 7
REPO = Path(__file__).resolve().parent.parent
OBJ = "Portraits/SM_RCShip_Persiana.obj"
TEX = "Portraits/T_RCShip_Persiana_D.png"
SPRIT_UNDER = (169.0, 0.30)  # the bowsprit's underside: z at the stem (x 326) and its rise per cm forward


def under_sprit(x: float) -> float:
    return SPRIT_UNDER[0] + SPRIT_UNDER[1] * (x - 326.0)

UV_GOLD = (0.6276, 0.7337)  # inside her gold hull stripe (246, 202, 129)
UV_HULL = (0.4035, 0.4165)  # inside her plum hull paint (78, 33, 52)

# The stem's front edge (x, z), measured from the hull with the teapot gone.
STEM = [(258.0, 0.0), (284.0, 30.0), (300.0, 50.0), (312.0, 70.0), (320.0, 90.0), (326.0, 110.0), (327.0, 150.0),
        (327.0, 190.0), (329.0, 206.0)]


def stem_x(z: float) -> float:
    zs = [p[1] for p in STEM]; xs = [p[0] for p in STEM]
    return float(np.interp(z, zs, xs))


class Add:
    """New geometry, appended to the hull material group with one uv per face."""

    def __init__(self) -> None:
        self.v: list = []; self.vn: list = []; self.f: list = []  # f: (v idx list, vn idx, uv key)

    def poly(self, pts, uv, out_hint=None) -> None:
        pts = [np.asarray(p, float) for p in pts]
        for k in range(1, len(pts) - 1):
            a, b, c = pts[0], pts[k], pts[k + 1]
            n = np.cross(b - a, c - a); ln = np.linalg.norm(n)
            if ln < 1e-6:
                continue
            n /= ln
            if out_hint is not None and n @ np.asarray(out_hint, float) < 0:
                b, c = c, b; n = -n
            base = len(self.v)
            self.v += [a, b, c]; self.vn.append(n)
            self.f.append(([base, base + 1, base + 2], len(self.vn) - 1, uv))

    def prism(self, outline, y0: float, y1: float, uv) -> None:
        """An outline in the xz plane (counter-clockwise seen from +y), extruded from y0 to y1, all faces outward."""
        o = [np.asarray(p, float) for p in outline]
        c = np.mean(o, 0)
        P = lambda p, y: (p[0], y, p[1])  # noqa: E731
        self.poly([P(p, y1) for p in o], uv, (0, 1, 0))
        self.poly([P(p, y0) for p in o], uv, (0, -1, 0))
        for a, b in zip(o, o[1:] + o[:1]):
            mid = (a + b) / 2 - c
            self.poly([P(a, y0), P(b, y0), P(b, y1), P(a, y1)], uv, (mid[0], 0, mid[1]))

    def ribbon(self, path, half_w, thick, uv, side=None) -> None:
        """A flat strip along a 3D path: half_w across (along `side`, default y), thick along the path normal."""
        path = [np.asarray(p, float) for p in path]
        for i in range(len(path) - 1):
            a, b = path[i], path[i + 1]
            t = b - a; t /= np.linalg.norm(t)
            s = np.asarray(side if side is not None else (0, 1, 0), float)
            nrm = np.cross(t, s); nrm /= (np.linalg.norm(nrm) or 1)
            s = np.cross(nrm, t)
            q = lambda p, u, w: p + s * u * half_w + nrm * w * thick  # noqa: E731
            box = [q(a, -1, -1), q(b, -1, -1), q(b, 1, -1), q(a, 1, -1), q(a, -1, 1), q(b, -1, 1), q(b, 1, 1), q(a, 1, 1)]
            for idx, h in (((4, 5, 6, 7), nrm), ((0, 3, 2, 1), -nrm), ((0, 1, 5, 4), -s), ((3, 7, 6, 2), s)):
                self.poly([box[j] for j in idx], uv, h)
            if i == 0:
                self.poly([box[j] for j in (0, 4, 7, 3)], uv, -t)
            if i == len(path) - 2:
                self.poly([box[j] for j in (1, 2, 6, 5)], uv, t)


def cutwater(add: Add) -> None:
    """Closes the bow front: a solid stem piece in her hull colour, 10 cm wide, standing 7 cm proud of the stem line."""
    zs = np.linspace(20.0, 172.0, 14)
    front = [(stem_x(z) + 7.0, z) for z in zs]
    back = [(stem_x(z) - 12.0, z) for z in zs[::-1]]
    add.prism(front + back, -6.5, 6.5, UV_HULL)


def scroll(add: Add, cx: float, cz: float, r0: float, turns: float, half_w: float) -> list:
    """A carved volute in the xz plane, curling aft and down from its outer end; returns its outer end point."""
    pts = []
    n = 28
    for i in range(n + 1):
        t = i / n
        ang = math.radians(100) - t * turns * 2 * math.pi  # start at the top, curl forward and down
        r = r0 * (1 - 0.72 * t)
        pts.append((cx + r * math.cos(ang), 0.0, cz + r * math.sin(ang)))
    add.ribbon(pts, half_w, 1.4, UV_GOLD)
    return pts


def head_knee(add: Add, z_top: float) -> None:
    """A gold ribbon down the front of the cutwater from the scroll, the carved knee of the head."""
    zs = np.linspace(z_top, 112.0, 9)
    add.ribbon([(stem_x(z) + 7.8, 0.0, z) for z in zs], 3.2, 0.9, UV_GOLD)


def crescent(add: Add, cx: float, cz: float, r: float, facing_deg: float) -> None:
    """A thick crescent moon in the xz plane: the part of a disc of radius r outside a disc of 0.78 r shifted 0.42 r
    towards facing_deg (0 = forward, 90 = up), so the horns point that way."""
    f = np.array([math.cos(math.radians(facing_deg)), math.sin(math.radians(facing_deg))])
    c0 = np.array([cx, cz]); c1 = c0 + f * 0.42 * r; r1 = 0.78 * r
    # the horns: where the two circles cross
    d = 0.42 * r; aa = (r * r - r1 * r1 + d * d) / (2 * d); hh = math.sqrt(max(r * r - aa * aa, 0.0))
    perp = np.array([-f[1], f[0]])
    h1, h2 = c0 + f * aa + perp * hh, c0 + f * aa - perp * hh
    def ang(p, c):
        return math.atan2(p[1] - c[1], p[0] - c[0])
    n = 16
    a1, a2 = ang(h1, c0), ang(h2, c0)
    if a2 < a1:
        a2 += 2 * math.pi
    a_back = math.atan2(-f[1], -f[0])  # the outer arc goes round the back
    while a_back < a1:
        a_back += 2 * math.pi
    if not (a1 < a_back < a2):
        a1, a2 = a2, a1 + 2 * math.pi
    outer = [c0 + r * np.array([math.cos(t), math.sin(t)]) for t in np.linspace(a1, a2, n + 1)]
    b1, b2 = ang(h1, c1), ang(h2, c1)
    if b2 < b1:
        b2 += 2 * math.pi
    bb = math.atan2(-f[1], -f[0])
    while bb < b1:
        bb += 2 * math.pi
    if not (b1 < bb < b2):
        b1, b2 = b2, b1 + 2 * math.pi
    inner = [c1 + r1 * np.array([math.cos(t), math.sin(t)]) for t in np.linspace(b1, b2, n + 1)]
    if np.linalg.norm(outer[0] - inner[0]) > np.linalg.norm(outer[0] - inner[-1]):
        inner = inner[::-1]
    for k in range(n):
        add.prism([tuple(outer[k]), tuple(outer[k + 1]), tuple(inner[k + 1]), tuple(inner[k])][::-1], -2.6, 2.6, UV_GOLD)


def hull_y_ray(H: list, x: float, z: float, sg: int) -> float:
    """The hull's half-breadth at (x, z) on side sg: a ray from outside towards the centreline, outermost hit."""
    o = np.array([x, sg * 300.0, z]); dvec = np.array([0.0, -sg, 0.0]); best = None
    for a, b, c in H:
        e1, e2 = b - a, c - a; pv = np.cross(dvec, e2); det = e1 @ pv
        if abs(det) < 1e-9:
            continue
        tv = o - a; u = (tv @ pv) / det
        if u < 0 or u > 1:
            continue
        qv = np.cross(tv, e1); v = (dvec @ qv) / det
        if v < 0 or u + v > 1:
            continue
        t = (e2 @ qv) / det
        if t > 0 and (best is None or t < best):
            best = t
    return 300.0 - best if best is not None else 0.0


def hull_y(V: np.ndarray, x: float, z: float) -> float:
    m = (np.abs(V[:, 0] - x) < 9) & (np.abs(V[:, 2] - z) < 9)
    return float(np.abs(V[m, 1]).max()) if m.any() else 0.0


def trailboards(add: Add, H: list) -> None:
    """Two slim gold boards on each side, from the head of the stem back along the bow, on the hull's skin."""
    for z0, z1, x1 in ((160.0, 158.0, 270.0), (146.0, 141.0, 282.0)):
        for sg in (1, -1):
            path = []
            for t in np.linspace(0, 1, 12):
                x = stem_x(z0) + 4 + (x1 - stem_x(z0) - 4) * t
                z = z0 + (z1 - z0) * t
                path.append((x, sg * (max(hull_y_ray(H, x, z, sg), 6.5) + 1.0), z))
            add.ribbon(path, 1.7, 0.9, UV_GOLD, side=(0, 0, 1))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--option", default="A", choices=["A", "B", "teapot"])
    ap.add_argument("--out", type=Path, default=REPO / "Portraits")
    ap.add_argument("--no-tidy", action="store_true", help="figurehead only, without the tidy pass")
    a = ap.parse_args()
    src = subprocess.run(["git", "show", f"{SOURCE_REV}:{OBJ}"], cwd=REPO, check=True, capture_output=True, text=True).stdout
    L = src.splitlines()
    if a.option == "teapot":
        (a.out / "SM_RCShip_Persiana.obj").write_text(src)
        return
    V = np.array([list(map(float, l.split()[1:4])) for l in L if l.startswith("v ")])
    nv, nvt, nvn = (sum(1 for l in L if l.startswith(p)) for p in ("v ", "vt ", "vn "))
    lo0, hi0 = V.min(0), V.max(0)

    T = np.asarray(Image.open(REPO / TEX).convert("RGB")).astype(float); TH, TW = T.shape[:2]
    VT = np.array([list(map(float, l.split()[1:3])) for l in L if l.startswith("vt ")])
    out, cur, gone, H = [], None, 0, []
    for l in L:
        if l.startswith("usemtl"):
            cur = l.split()[1]
        if l.startswith("f ") and cur == "RCShipHull":
            q = [x.split("/") for x in l.split()[1:]]
            P = V[[int(x[0]) - 1 for x in q]]
            c = P.mean(0); ext = P.max(0) - P.min(0)
            uv = VT[[int(x[1]) - 1 for x in q]].mean(0)
            pale = T[int((1 - uv[1] % 1) * (TH - 1)), int((uv[0] % 1) * (TW - 1))].mean() > 110
            ahead = c[0] > stem_x(c[2]) + 2.0 or (pale and c[0] > stem_x(c[2]) - 10.0 and 95 < c[2] < 170)
            zone = (40 < c[2] < 186) or (186 <= c[2] < 206 and c[0] < 345)
            if ahead and zone and abs(c[1]) < 30 and ext[0] < 45:
                gone += 1
                continue
            if 250 < c[0] < 340 and 120 < c[2] < 175:
                H.append(P)
        out.append(l)

    add = Add()
    cutwater(add)
    if a.option == "A":
        scroll(add, 340.0, 147.0, 8.0, 1.25, 3.6)
        head_knee(add, 141.0)
        crescent(add, 354.0, 151.5, 16.0, 40.0)
    else:
        scroll(add, 341.0, 157.0, 9.5, 1.3, 4.0)
        head_knee(add, 150.0)
        trailboards(add, H)
    notes = []
    if not a.no_tidy:
        st = tidy.stripe(add, out, T)
        uv_cream = tidy.find_uv(out, T, tidy.cream_mask, (250.0, 60.0, 175.0))
        rc = tidy.rail_cap(add, out, T, uv_cream)
        notes.append(f"stripe x {st}; rail cap {rc}, cream uv {uv_cream}")

    vlines = [f"v {p[0]:.3f} {p[1]:.3f} {p[2]:.3f}" for p in add.v]
    uvs = list(dict.fromkeys([UV_GOLD, UV_HULL] + [uv for _, _, uv in add.f]))
    vtl = [f"vt {u[0]} {u[1]}" for u in uvs]
    vnl = [f"vn {n[0]:.4f} {n[1]:.4f} {n[2]:.4f}" for n in add.vn]
    fl = []
    for idx, ni, uv in add.f:
        t = nvt + uvs.index(uv) + 1
        fl.append("f " + " ".join(f"{nv + i + 1}/{t}/{nvn + ni + 1}" for i in idx))
    last_vn = max(i for i, l in enumerate(out) if l.startswith("vn "))
    out = out[:last_vn + 1] + vlines + vtl + vnl + out[last_vn + 1:]
    sails = next(i for i, l in enumerate(out) if l.startswith("usemtl RCShipSails"))
    out = out[:sails] + fl + out[sails:]

    if not a.no_tidy:
        out, flipped, backed = tidy.close_gaps(out)
        notes.append(f"gaps: {flipped} faces turned round, {backed} back faces added")
    allv = np.vstack([V, np.array(add.v)])
    lo, hi = allv.min(0), allv.max(0)
    if not (np.allclose(lo, lo0, atol=0.05) and np.allclose(hi, hi0, atol=0.05)):
        raise SystemExit(f"bounds would change: {lo0}..{hi0} -> {lo}..{hi}")
    (a.out / "SM_RCShip_Persiana.obj").write_text("\n".join(out) + "\n")
    tris = sum(len(l.split()) - 3 for l in out if l.startswith("f "))
    print(f"option {a.option}: removed {gone} teapot faces, added {len(add.f)}; {tris} triangles; bounds kept")
    for n in notes:
        print("  " + n)


if __name__ == "__main__":
    main()
