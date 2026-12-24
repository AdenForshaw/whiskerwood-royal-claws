"""Admiral Birman's two-decker, built in code (ships4, Aden 24 Dec): a flat, simple hull like the base game's ship, with
the detail in the texture instead of the polygons.

Writes, in the same form as scripts/convert_meshy_model.py's ships (Z-up, centimetres, bow on +X, keel at z = 0,
1000 cm from stern to bowsprit tip, main deck at z = 143 amidships so ShipDeckZBirman stays right):
  Portraits/SM_RCShip_Birman.obj      two material groups: RCShipHull (slot 0) and RCShipSails (slot 1)
  Portraits/T_RCShip_Birman_D.png     2048 colour atlas, painted here with baked shading (see paint_*)
  Portraits/T_RCShip_Birman_N.png     flat normal map (256): the detail is in the paint
  Portraits/T_RCShip_Birman_MS.png    flat matte MetallicSmoothness (256)

Atlas (v up from the bottom, as in the OBJ):
  v 0.66-1.00  broadside, u = distance along the hull from the transom, v = height: both sides share it, so they match
  v 0.60-0.66  inner bulwarks, v 0.58-0.60 rail tops, v 0.36-0.58 decks seen from above
  v 0.00-0.36  transom (u 0-0.25), square sail (u 0.25-0.55), jib (u 0.55-0.70), spars and rope (u 0.75-1)
usage: python3 scripts/make_birman_ship.py [--out Portraits]
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

TEX = 2048
# Hull plan (cm). Stations run from the transom to the stem.
X_STERN, X_STEM = -478.0, 318.0
BEAM = 150.0  # half beam
DECK_MAIN, DECK_QUARTER, DECK_FORE = 143.0, 200.0, 176.0
X_QUARTER, X_FORE = -300.0, 205.0  # quarterdeck aft of X_QUARTER, forecastle forward of X_FORE
RAIL_T = 9.0
Z_HULL_TOP = 255.0  # the broadside's v range is 0..Z_HULL_TOP

# Atlas regions (u0, v0, u1, v1).
R_SIDE = (0.0, 0.66, 1.0, 1.0)
R_INNER = (0.0, 0.60, 1.0, 0.66)
R_RAIL = (0.0, 0.58, 1.0, 0.60)
R_DECK = (0.0, 0.36, 1.0, 0.58)
R_TRANSOM = (0.0, 0.0, 0.25, 0.36)
R_SAIL = (0.27, 0.01, 0.55, 0.35)
R_JIB = (0.57, 0.01, 0.72, 0.35)
R_MAST = (0.75, 0.0, 0.85, 0.36)
R_YARD = (0.86, 0.0, 0.94, 0.36)
R_ROPE = (0.95, 0.0, 1.0, 0.36)


def smoothstep(a: float, b: float, x: float) -> float:
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def half_beam(x: float) -> float:
    if x >= 110.0:
        t = (x - 110.0) / (X_STEM - 110.0)
        return BEAM * max(0.0, 1 - t * t) ** 0.62
    if x <= -330.0:
        t = (-330.0 - x) / (-330.0 - X_STERN)
        return BEAM - 22.0 * t ** 1.6
    return BEAM


def keel_z(x: float) -> float:
    """Bottom of the hull at x: flat keel, rising to the transom and up the stem."""
    z = 0.0
    if x < -400.0:
        z = 38.0 * smoothstep(-400.0, X_STERN, x)
    if x > 200.0:
        t = (x - 200.0) / (X_STEM - 200.0)
        z = 118.0 * t ** 1.8
    return z


def rail_z(x: float) -> float:
    return 181.0 + 58.0 * smoothstep(-270.0, -320.0, x) + 33.0 * smoothstep(195.0, 245.0, x)


def deck_z(x: float) -> float:
    return DECK_QUARTER if x < X_QUARTER else DECK_FORE if x > X_FORE else DECK_MAIN


def region_uv(r: tuple[float, float, float, float], a: float, b: float) -> tuple[float, float]:
    u = r[0] + (r[2] - r[0]) * min(max(a, 0.0), 1.0)
    v = r[1] + (r[3] - r[1]) * min(max(b, 0.0), 1.0)
    return (min(max(u, 0.0005), 0.9995), min(max(v, 0.0005), 0.9995))


class Mesh:
    def __init__(self) -> None:
        self.v: list[tuple[float, float, float]] = []
        self.vt: list[tuple[float, float]] = []
        self.vn: list[tuple[float, float, float]] = []
        self.groups: dict[str, list[list[tuple[int, int, int]]]] = {"RCShipHull": [], "RCShipSails": []}

    def tri(self, g: str, p: list[tuple[float, float, float]], uv: list[tuple[float, float]]) -> None:
        a, b, c = (np.array(q, float) for q in p)
        n = np.cross(b - a, c - a)
        ln = float(np.linalg.norm(n))
        if ln < 1e-6:
            return
        n /= ln
        self.vn.append(tuple(n))
        ni = len(self.vn)
        face = []
        for q, t in zip(p, uv):
            self.v.append(tuple(q))
            self.vt.append(t)
            face.append((len(self.v), len(self.vt), ni))
        self.groups[g].append(face)

    def quad(self, g: str, p: list, uv: list, two_sided: bool = False) -> None:
        """p in counter-clockwise order seen from the front."""
        self.tri(g, [p[0], p[1], p[2]], [uv[0], uv[1], uv[2]])
        self.tri(g, [p[0], p[2], p[3]], [uv[0], uv[2], uv[3]])
        if two_sided:
            self.tri(g, [p[0], p[2], p[1]], [uv[0], uv[2], uv[1]])
            self.tri(g, [p[0], p[3], p[2]], [uv[0], uv[3], uv[2]])

    def write(self, path: Path, header: str) -> int:
        out = [f"# {header}", "o RCShipBirman"]
        out += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in self.v]
        out += [f"vt {u:.6f} {v:.6f}" for u, v in self.vt]
        out += [f"vn {x:.4f} {y:.4f} {z:.4f}" for x, y, z in self.vn]
        tris = 0
        for g, faces in self.groups.items():
            out.append(f"usemtl {g}")
            for f in faces:
                out.append("f " + " ".join(f"{a}/{b}/{c}" for a, b, c in f))
                tris += 1
        path.write_text("\n".join(out) + "\n")
        return tris


def stations() -> list[float]:
    xs = [X_STERN, -470, -455, -430, -400, -370, X_QUARTER - 0.01, X_QUARTER + 0.01, -250, -190, -130, -60, 0, 60, 110,
          150, X_FORE - 0.01, X_FORE + 0.01, 235, 260, 280, 296, 308, 315, X_STEM]
    return sorted(xs)


def hull_profile(x: float) -> list[tuple[float, float]]:
    """Half section at x: (y, z) from the keel up to the rail top. Rounded bilge, then a straight flat side."""
    b, zb, zr = half_beam(x), keel_z(x), rail_z(x)
    bilge_top = max(zb + 8.0, min(zr - 10.0, zb + 85.0))
    pts = []
    for u in (0.0, 0.12, 0.3, 0.55, 0.8, 1.0):
        pts.append((b * math.sin(u * math.pi / 2) ** 0.55, zb + (bilge_top - zb) * u))
    pts.append((b, zr))
    return pts


def build() -> Mesh:
    m = Mesh()
    xs = stations()
    # Distance along the hull (plan view) from the transom: the broadside's u, so the bow is not squashed.
    s = [0.0]
    for i in range(1, len(xs)):
        s.append(s[-1] + math.hypot(xs[i] - xs[i - 1], half_beam(xs[i]) - half_beam(xs[i - 1])))
    s_len = s[-1] + 4.0
    profs = [hull_profile(x) for x in xs]

    def side_uv(si: float, z: float) -> tuple[float, float]:
        return region_uv(R_SIDE, si / s_len, z / Z_HULL_TOP)

    for i in range(len(xs) - 1):
        x0, x1 = xs[i], xs[i + 1]
        p0, p1 = profs[i], profs[i + 1]
        for k in range(len(p0) - 1):
            for sgn in (1, -1):
                a = (x0, sgn * p0[k][0], p0[k][1]); b = (x1, sgn * p1[k][0], p1[k][1])
                c = (x1, sgn * p1[k + 1][0], p1[k + 1][1]); d = (x0, sgn * p0[k + 1][0], p0[k + 1][1])
                uv = [side_uv(s[i], a[2]), side_uv(s[i + 1], b[2]), side_uv(s[i + 1], c[2]), side_uv(s[i], d[2])]
                if sgn == 1:  # starboard (+y) faces +y: a, d, c, b is counter-clockwise from outside
                    m.quad("RCShipHull", [a, d, c, b], [uv[0], uv[3], uv[2], uv[1]])
                else:
                    m.quad("RCShipHull", [a, b, c, d], uv)
        # Rail top, inner bulwark and deck for this span.
        b0, b1 = max(p0[-1][0] - RAIL_T, 0.0), max(p1[-1][0] - RAIL_T, 0.0)
        zr0, zr1 = p0[-1][1], p1[-1][1]
        dz = deck_z((x0 + x1) / 2)
        u0, u1 = (x0 - X_STERN) / (X_STEM - X_STERN), (x1 - X_STERN) / (X_STEM - X_STERN)
        for sgn in (1, -1):
            o0, o1 = (x0, sgn * p0[-1][0], zr0), (x1, sgn * p1[-1][0], zr1)
            i0, i1 = (x0, sgn * b0, zr0), (x1, sgn * b1, zr1)
            ruv = [region_uv(R_RAIL, u0, 1), region_uv(R_RAIL, u1, 1), region_uv(R_RAIL, u1, 0), region_uv(R_RAIL, u0, 0)]
            if sgn == 1:
                m.quad("RCShipHull", [o0, o1, i1, i0], ruv)
            else:
                m.quad("RCShipHull", [o0, i0, i1, o1], [ruv[0], ruv[3], ruv[2], ruv[1]])
            d0, d1 = (x0, sgn * b0, dz), (x1, sgn * b1, dz)
            iuv = [region_uv(R_INNER, u0, (zr0 - dz) / 60), region_uv(R_INNER, u1, (zr1 - dz) / 60), region_uv(R_INNER, u1, 0), region_uv(R_INNER, u0, 0)]
            if sgn == 1:  # inner wall faces -y
                m.quad("RCShipHull", [i0, i1, d1, d0], iuv)
            else:
                m.quad("RCShipHull", [i0, d0, d1, i1], [iuv[0], iuv[3], iuv[2], iuv[1]])
        dv = lambda y: 0.5 + y / (2 * BEAM)
        m.quad("RCShipHull", [(x0, -b0, dz), (x1, -b1, dz), (x1, b1, dz), (x0, b0, dz)],
               [region_uv(R_DECK, u0, dv(-b0)), region_uv(R_DECK, u1, dv(-b1)), region_uv(R_DECK, u1, dv(b1)), region_uv(R_DECK, u0, dv(b0))])
    # Deck steps: quarterdeck front (faces +x) and forecastle back (faces -x).
    for xstep, z_lo, z_hi, face_plus in ((X_QUARTER, DECK_MAIN, DECK_QUARTER, True), (X_FORE, DECK_MAIN, DECK_FORE, False)):
        bb = half_beam(xstep) - RAIL_T
        q = [(xstep, -bb, z_lo), (xstep, bb, z_lo), (xstep, bb, z_hi), (xstep, -bb, z_hi)]
        uv = [region_uv(R_INNER, 0.02, 0), region_uv(R_INNER, 0.12, 0), region_uv(R_INNER, 0.12, (z_hi - z_lo) / 60), region_uv(R_INNER, 0.02, (z_hi - z_lo) / 60)]
        if face_plus:
            m.quad("RCShipHull", q, uv)
        else:
            m.quad("RCShipHull", [q[0], q[3], q[2], q[1]], [uv[0], uv[3], uv[2], uv[1]])
    # Transom: the stern section, flat, facing -x; inner face of the stern bulwark facing +x.
    p = profs[0]
    pts = [(-y, z) for y, z in reversed(p)] + [(y, z) for y, z in p[1:]]
    tb = BEAM
    tuv = lambda y, z: region_uv(R_TRANSOM, 0.5 + y / (2 * tb), z / Z_HULL_TOP)
    cy, cz = 0.0, (keel_z(X_STERN) + rail_z(X_STERN)) / 2
    for k in range(len(pts) - 1):
        (ya, za), (yb, zb) = pts[k], pts[k + 1]
        m.tri("RCShipHull", [(X_STERN, cy, cz), (X_STERN, yb, zb), (X_STERN, ya, za)], [tuv(cy, cz), tuv(yb, zb), tuv(ya, za)])
    (ya, za), (yb, zb) = pts[-1], pts[0]  # close the fan across the top
    m.tri("RCShipHull", [(X_STERN, cy, cz), (X_STERN, yb, zb), (X_STERN, ya, za)], [tuv(cy, cz), tuv(yb, zb), tuv(ya, za)])
    top = (X_STERN, -p[-1][0], p[-1][1]), (X_STERN, p[-1][0], p[-1][1])
    bi = p[-1][0] - RAIL_T
    xi = X_STERN + RAIL_T
    # rail strip over the transom and the inner face
    m.quad("RCShipHull", [top[0], top[1], (xi, bi, p[-1][1]), (xi, -bi, p[-1][1])],
           [region_uv(R_RAIL, 0, 1), region_uv(R_RAIL, 0.02, 1), region_uv(R_RAIL, 0.02, 0), region_uv(R_RAIL, 0, 0)])
    m.quad("RCShipHull", [(xi, -bi, DECK_QUARTER), (xi, bi, DECK_QUARTER), (xi, bi, p[-1][1]), (xi, -bi, p[-1][1])],
           [region_uv(R_INNER, 0.02, 0), region_uv(R_INNER, 0.12, 0), region_uv(R_INNER, 0.12, (p[-1][1] - DECK_QUARTER) / 60), region_uv(R_INNER, 0.02, (p[-1][1] - DECK_QUARTER) / 60)])
    # Rudder: a flat slab behind the transom.
    box(m, (X_STERN - 16, -5, 12), (X_STERN - 1, 5, 150), R_YARD)

    # Spars.
    masts = ((210.0, 640.0, 0.92), (-55.0, 732.0, 1.0), (-335.0, 560.0, 0.8))  # x, top, sail scale
    for mx, top_z, k in masts:
        z0 = deck_z(mx)
        cylinder(m, (mx, 0, z0), (mx, 0, top_z), 10.0 * k, 5.0 * k, 8, R_MAST)
        # fighting top
        tz = z0 + (top_z - z0) * 0.52
        box(m, (mx - 22 * k, -30 * k, tz), (mx + 22 * k, 30 * k, tz + 5), R_YARD)
        # square sails: course, topsail, topgallant
        levels = ((z0 + 75, tz - 8, 1.0), (tz + 12, tz + (top_z - tz) * 0.62, 0.8), (tz + (top_z - tz) * 0.66, top_z - 22, 0.58))
        for zs0, zs1, w in levels:
            half = 140.0 * k * w
            cylinder(m, (mx + 9, -half - 10, zs1 + 6), (mx + 9, half + 10, zs1 + 6), 4.5 * k, 3.5 * k, 6, R_YARD)
            sail(m, mx + 14, zs0, zs1, half * 0.97, half * 0.9, 16.0 * k * w)
    # Bowsprit and jibs.
    tip = (500.0, 0.0, 268.0)
    cylinder(m, (300.0, 0, 200.0), tip, 8.0, 4.0, 6, R_MAST)
    fore_x, fore_top = masts[0][0], masts[0][1]
    jib(m, (tip[0] - 6, 0, tip[2] + 2), (fore_x + 6, 0, fore_top - 30), (318.0, 0, 214.0))
    jib(m, (430.0, 0, 248.0), (fore_x + 6, 0, fore_top - 150), (300.0, 0, 205.0), shrink=0.0)
    # A few shrouds and stays.
    for mx, top_z, k in masts:
        z0 = deck_z(mx)
        for sgn in (1, -1):
            for dx in (-40.0, 25.0):
                bx = mx + dx
                rope(m, (bx, sgn * (half_beam(bx) - 2), rail_z(bx)), (mx, sgn * 6, z0 + (top_z - z0) * 0.52))
    rope(m, (masts[1][0], 0, masts[1][1] - 10), (masts[0][0], 0, masts[0][1] * 0.86))
    rope(m, (masts[2][0], 0, masts[2][1] - 10), (masts[1][0], 0, masts[1][1] * 0.8))
    rope(m, (masts[0][0], 0, masts[0][1] - 10), tip)
    return m


def box(m: Mesh, lo: tuple, hi: tuple, r: tuple) -> None:
    x0, y0, z0 = lo; x1, y1, z1 = hi
    c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    faces = ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (3, 0, 4, 7))
    uv = [region_uv(r, 0, 0), region_uv(r, 1, 0), region_uv(r, 1, 1), region_uv(r, 0, 1)]
    for f in faces:
        m.quad("RCShipHull", [c[i] for i in f], uv)


def cylinder(m: Mesh, a: tuple, b: tuple, ra: float, rb: float, n: int, r: tuple) -> None:
    a = np.array(a, float); b = np.array(b, float)
    ax = b - a; ax /= np.linalg.norm(ax)
    ref = np.array([0, 0, 1.0]) if abs(ax[2]) < 0.9 else np.array([1.0, 0, 0])
    e1 = np.cross(ax, ref); e1 /= np.linalg.norm(e1); e2 = np.cross(ax, e1)
    ring = lambda c, rad, i: tuple(c + rad * (math.cos(2 * math.pi * i / n) * e1 + math.sin(2 * math.pi * i / n) * e2))
    for i in range(n):
        p = [ring(a, ra, i), ring(a, ra, i + 1), ring(b, rb, i + 1), ring(b, rb, i)]
        uv = [region_uv(r, i / n, 0), region_uv(r, (i + 1) / n, 0), region_uv(r, (i + 1) / n, 1), region_uv(r, i / n, 1)]
        m.quad("RCShipHull", [p[0], p[3], p[2], p[1]], [uv[0], uv[3], uv[2], uv[1]])
    for i in range(1, n - 1):
        m.tri("RCShipHull", [tuple(b + rb * e1), ring(b, rb, i), ring(b, rb, i + 1)], [region_uv(r, 0, 1)] * 3)


def rope(m: Mesh, a: tuple, b: tuple) -> None:
    cylinder(m, a, b, 1.6, 1.4, 4, R_ROPE)


def sail(m: Mesh, x: float, z0: float, z1: float, half_top: float, half_bot: float, belly: float) -> None:
    """A square sail facing +x, bellied forward, two-sided, on a 4 x 3 grid."""
    nu, nv = 4, 3
    grid = []
    for j in range(nv + 1):
        t = j / nv
        z = z1 + (z0 - z1) * t
        half = half_top + (half_bot - half_top) * t
        row = []
        for i in range(nu + 1):
            sv = i / nu
            y = -half + 2 * half * sv
            bulge = belly * math.sin(math.pi * sv) * (0.35 + 0.65 * math.sin(math.pi * min(1.0, t * 1.15)))
            row.append(((x + bulge, y, z), region_uv(R_SAIL, sv, 1 - t)))
        grid.append(row)
    for j in range(nv):
        for i in range(nu):
            a, b, c, d = grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]
            # front (+x): a(top-left, -y) d(bottom-left) c b is counter-clockwise seen from +x
            m.quad("RCShipSails", [a[0], d[0], c[0], b[0]], [a[1], d[1], c[1], b[1]], two_sided=True)


def jib(m: Mesh, tip: tuple, head: tuple, tack: tuple, shrink: float = 0.0) -> None:
    """A triangular headsail in the xz plane, slightly bellied to +y, two-sided."""
    mid = tuple((np.array(tip) + np.array(head) + np.array(tack)) / 3 + np.array([0, 10.0, 0]))
    uvs = {"tip": region_uv(R_JIB, 1, 0.05), "head": region_uv(R_JIB, 0.05, 1), "tack": region_uv(R_JIB, 0.05, 0.05), "mid": region_uv(R_JIB, 0.37, 0.37)}
    for p, q, up, uq in ((tack, tip, "tack", "tip"), (tip, head, "tip", "head"), (head, tack, "head", "tack")):
        m.tri("RCShipSails", [p, q, mid], [uvs[up], uvs[uq], uvs["mid"]])
        m.tri("RCShipSails", [q, p, mid], [uvs[uq], uvs[up], uvs["mid"]])


# --- Painting ---------------------------------------------------------------------------------------------------
NAVY = (34, 42, 78)
NAVY_DARK = (22, 26, 48)
CREAM = (214, 199, 160)
BRASS = (196, 150, 64)
WOOD = (118, 82, 56)
WOOD_DARK = (84, 58, 40)
CANVAS = (226, 216, 190)
ROPE_C = (70, 55, 40)


def px(r: tuple, a: float, b: float) -> tuple[int, int]:
    """Atlas pixel (x, y from the top) of a point a, b in 0..1 within region r."""
    u, v = r[0] + (r[2] - r[0]) * a, r[1] + (r[3] - r[1]) * b
    return round(u * TEX), round((1 - v) * TEX)


def rect(dr: ImageDraw.ImageDraw, r: tuple, a0: float, b0: float, a1: float, b1: float, fill: tuple) -> None:
    x0, y0 = px(r, a0, b1); x1, y1 = px(r, a1, b0)
    dr.rectangle([min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)], fill=fill)


def paint(s_len: float) -> Image.Image:
    img = Image.new("RGB", (TEX, TEX), NAVY)
    dr = ImageDraw.Draw(img)
    zr = lambda z: z / Z_HULL_TOP
    sa = lambda s: s / s_len
    # Broadside bands (by height).
    side = R_SIDE
    rect(dr, side, 0, 0, 1, 1, NAVY)
    rect(dr, side, 0, zr(0), 1, zr(46), NAVY_DARK)
    for z0, z1 in ((70, 100), (112, 141)):
        rect(dr, side, 0, zr(z0), 1, zr(z1), CREAM)
    rect(dr, side, 0, zr(141), 1, zr(147), BRASS)
    rect(dr, side, 0, zr(176), 1, zr(179), BRASS)
    rect(dr, side, 0, zr(234), 1, zr(237), BRASS)
    # Closed gunport lids: straight rows; distance along the hull from the transom is about x - X_STERN amidships.
    def port_row(zc: float, x_first: float, x_last: float, step: float) -> None:
        x = x_first
        while x <= x_last + 0.1:
            sc = x - X_STERN
            a0, a1 = sa(sc - 9.5), sa(sc + 9.5)
            rect(dr, side, a0, zr(zc - 9.5), a1, zr(zc + 9.5), NAVY_DARK)
            rect(dr, side, sa(sc - 8), zr(zc - 8), sa(sc + 8), zr(zc + 8), NAVY)
            rect(dr, side, sa(sc - 7), zr(zc + 6.2), sa(sc + 7), zr(zc + 7.2), BRASS)  # hinge strap
            x += step
    port_row(85, -320, 184, 42)
    port_row(126.5, -299, 163, 42)
    # Quarter windows by the stern on the raised quarterdeck bulwark.
    for sc in (28, 56):
        rect(dr, side, sa(sc - 9), zr(190), sa(sc + 9), zr(222), BRASS)
        rect(dr, side, sa(sc - 6.5), zr(193), sa(sc + 6.5), zr(219), (40, 52, 70))
    # Plank seams on the navy and the cream.
    rng = np.random.default_rng(7)
    arr = np.asarray(img).astype(np.float32)
    for z in np.arange(10, Z_HULL_TOP, 9.5):
        _, y = px(side, 0, zr(z))
        arr[y:y + 2] *= 0.8
        # staggered butt joints
        for a in np.arange(rng.uniform(0, 0.09), 1, 0.09):
            x, _ = px(side, a, 0)
            arr[y - int(9.5 / Z_HULL_TOP * (R_SIDE[3] - R_SIDE[1]) * TEX) + 2:y, x:x + 2] *= 0.85
    img.paste(Image.fromarray(arr.clip(0, 255).astype(np.uint8)))
    # Rail tops and inner bulwarks.
    rect(dr, R_RAIL, 0, 0, 1, 1, WOOD_DARK)
    rect(dr, R_INNER, 0, 0, 1, 1, (150, 116, 80))
    rect(dr, R_INNER, 0, 0.0, 1, 0.12, WOOD_DARK)
    for a in np.arange(0, 1, 0.012):
        x, y0 = px(R_INNER, a, 0); _, y1 = px(R_INNER, a, 1)
        dr.line([x, y0, x, y1], fill=(120, 90, 62), width=1)
    # Decks: planks along the length, staggered butts, two hatches.
    rect(dr, R_DECK, 0, 0, 1, 1, WOOD)
    n_planks = int(2 * BEAM / 12)
    for j in range(n_planks + 1):
        b = j / n_planks
        x0, y = px(R_DECK, 0, b); x1, _ = px(R_DECK, 1, b)
        dr.line([x0, y, x1, y], fill=WOOD_DARK, width=2)
        if j < n_planks:
            off = rng.uniform(0, 1)
            for a in np.arange(off * 0.12, 1, 0.12):
                xa, ya = px(R_DECK, a, b); _, yb = px(R_DECK, a, b + 1 / n_planks)
                dr.line([xa, ya, xa, yb], fill=WOOD_DARK, width=1)
            tone = int(rng.integers(-10, 11))
            xa, ya = px(R_DECK, 0, b + 1 / n_planks); xb, yb = px(R_DECK, 1, b)
            ov = Image.new("RGB", (xb - xa, max(1, yb - ya - 2)), tuple(max(0, min(255, c + tone)) for c in WOOD))
            img.paste(Image.blend(img.crop((xa, ya + 1, xb, ya + 1 + ov.size[1])), ov, 0.55), (xa, ya + 1))
    deck_a = lambda x: (x - X_STERN) / (X_STEM - X_STERN)
    deck_b = lambda y: 0.5 + y / (2 * BEAM)
    for xc, w, h in ((-150, 70, 60), (80, 55, 50)):
        rect(dr, R_DECK, deck_a(xc - w / 2 - 6), deck_b(-h / 2 - 6), deck_a(xc + w / 2 + 6), deck_b(h / 2 + 6), WOOD_DARK)
        rect(dr, R_DECK, deck_a(xc - w / 2), deck_b(-h / 2), deck_a(xc + w / 2), deck_b(h / 2), (60, 42, 30))
        for g in np.arange(-w / 2 + 6, w / 2, 9):
            for hh in np.arange(-h / 2 + 6, h / 2, 9):
                rect(dr, R_DECK, deck_a(xc + g - 3), deck_b(hh - 3), deck_a(xc + g + 3), deck_b(hh + 3), (30, 22, 16))
    # Transom: bands as on the sides, then a row of gold-framed stern windows under the quarterdeck.
    tr = R_TRANSOM
    rect(dr, tr, 0, 0, 1, 1, NAVY)
    for z0, z1 in ((70, 100), (112, 141)):
        rect(dr, tr, 0, zr(z0), 1, zr(z1), CREAM)
    rect(dr, tr, 0, zr(141), 1, zr(147), BRASS)
    rect(dr, tr, 0, zr(152), 1, zr(198), CREAM)
    rect(dr, tr, 0, zr(198), 1, zr(203), BRASS)
    rect(dr, tr, 0, zr(234), 1, zr(237), BRASS)
    n_win = 5
    for i in range(n_win):
        yc = -BEAM * 0.62 + i * (2 * BEAM * 0.62) / (n_win - 1)
        a0, a1 = 0.5 + (yc - 13) / (2 * BEAM), 0.5 + (yc + 13) / (2 * BEAM)
        rect(dr, tr, a0, zr(158), a1, zr(194), BRASS)
        ia0, ia1 = 0.5 + (yc - 9.5) / (2 * BEAM), 0.5 + (yc + 9.5) / (2 * BEAM)
        rect(dr, tr, ia0, zr(161), ia1, zr(191), (38, 50, 72))
        # mullions
        xm, ym0 = px(tr, 0.5 + yc / (2 * BEAM), zr(161)); _, ym1 = px(tr, 0, zr(191))
        dr.line([xm, ym0, xm, ym1], fill=BRASS, width=3)
        xa, yh = px(tr, ia0, zr(176)); xb, _ = px(tr, ia1, zr(176))
        dr.line([xa, yh, xb, yh], fill=BRASS, width=3)
        # warm glint
        rect(dr, tr, ia0 + 0.004, zr(180), ia0 + 0.012, zr(189), (150, 160, 170))
    for i, yc in enumerate((-55.0, 55.0)):
        rect(dr, tr, 0.5 + (yc - 9) / (2 * BEAM), zr(76), 0.5 + (yc + 9) / (2 * BEAM), zr(94), NAVY)
    # Sails: canvas with vertical cloths, bolt rope edge, a row of reef points.
    for r in (R_SAIL, R_JIB):
        rect(dr, r, 0, 0, 1, 1, CANVAS)
        for a in np.arange(0.0625, 1, 0.0625):
            x, y0 = px(r, a, 0); _, y1 = px(r, a, 1)
            dr.line([x, y0, x, y1], fill=(200, 190, 165), width=2)
        x0, y0 = px(r, 0, 1); x1, y1 = px(r, 1, 0)
        dr.rectangle([x0, y0, x1, y1], outline=(170, 158, 130), width=5)
    for a in np.arange(0.06, 1, 0.07):
        x, y = px(R_SAIL, a, 0.86)
        dr.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(150, 138, 112))
    # Spars and rope.
    rect(dr, R_MAST, 0, 0, 1, 1, WOOD)
    rect(dr, R_YARD, 0, 0, 1, 1, WOOD_DARK)
    for r, base in ((R_MAST, WOOD_DARK), (R_YARD, (60, 42, 30))):
        for a in np.arange(0.07, 1, 0.13):
            x, y0 = px(r, a, 0); _, y1 = px(r, a, 1)
            dr.line([x, y0, x, y1], fill=base, width=2)
    rect(dr, R_ROPE, 0, 0, 1, 1, ROPE_C)
    return img


def shade(img: Image.Image, s_len: float) -> Image.Image:
    """Hand-painted feel and baked shading: soft brush noise, a darker hull bottom, dark lines under the brass and
    the rail, lighter sail middles."""
    a = np.asarray(img).astype(np.float32)
    h, w = a.shape[:2]
    rng = np.random.default_rng(11)
    noise = np.zeros((h, w), np.float32)
    for size, amp in ((6, 0.025), (24, 0.04), (96, 0.05)):
        n = rng.normal(0, 1, (h // size + 2, w // size + 2)).astype(np.float32)
        n = np.asarray(Image.fromarray(n).resize((w + size * 2, h + size * 2), Image.BICUBIC))[:h, :w]
        noise += n * amp
    a *= (1 + noise)[..., None]
    yy = np.arange(h)[:, None].astype(np.float32)
    v = 1 - yy / h
    # broadside: darker toward the keel, slightly lighter at the top
    sv0, sv1 = R_SIDE[1], R_SIDE[3]
    m = (v >= sv0) & (v <= sv1)
    zrel = np.clip((v - sv0) / (sv1 - sv0), 0, 1)
    fac = np.where(m, 0.72 + 0.34 * np.clip(zrel / 0.6, 0, 1), 1.0)
    a *= fac[..., None] if fac.ndim == 2 else fac[:, :, None]
    # sails: lighter in the middle, darker at the edges
    for r in (R_SAIL, R_JIB):
        x0, y0 = px(r, 0, 1); x1, y1 = px(r, 1, 0)
        sub = a[y0:y1, x0:x1]
        gx = np.linspace(-1, 1, x1 - x0)[None, :]; gy = np.linspace(-1, 1, y1 - y0)[:, None]
        sub *= (0.86 + 0.16 * (1 - np.clip(gx * gx * 0.6 + gy * gy * 0.5, 0, 1)))[..., None]
    out = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    return out.filter(ImageFilter.GaussianBlur(0.6))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=Path("Portraits"))
    args = ap.parse_args()
    m = build()
    xs = stations()
    s_len = sum(math.hypot(xs[i] - xs[i - 1], half_beam(xs[i]) - half_beam(xs[i - 1])) for i in range(1, len(xs))) + 4.0
    tris = m.write(args.out / "SM_RCShip_Birman.obj", "Royal Claws RCShip Birman (scripts/make_birman_ship.py)")
    shade(paint(s_len), s_len).save(args.out / "T_RCShip_Birman_D.png")
    Image.new("RGB", (256, 256), (128, 128, 255)).save(args.out / "T_RCShip_Birman_N.png")
    Image.new("RGBA", (256, 256), (0, 0, 0, 30)).save(args.out / "T_RCShip_Birman_MS.png")
    v = np.array(m.v)
    print(f"SM_RCShip_Birman.obj: {tris} triangles, bounds {v.min(0).round(1)} .. {v.max(0).round(1)}")


if __name__ == "__main__":
    main()
