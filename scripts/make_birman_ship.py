"""Admiral Birman's two-decker, built in code. Second design (Aden 29 Dec: the first "looks more like a bathtub").

The first design (git history, commit 2aed956) had a fat round hull, a white lower hull, a bare deck and flat sails.
This one keeps the same frame so nothing in the game code changes:

  Z-up, centimetres, bow on +X, keel at z = 0, 1000 cm from the rudder to the bowsprit tip (RcShipPass scales the model
  by its length to the vanilla tax ship, so the ship stays the same size), two material groups: RCShipHull (slot 0)
  and RCShipSails (slot 1). ShipDeckZBirman stays 143: RcShipPass puts model z 143 on the top of the game's gangplank
  piece Boat4, which sits on the centreline about 97 cm aft of the middle of the model. That piece showed as a dark
  plank lying on the old deck (its top was exactly at deck height); the waist deck is now at 146.5, so it and Boat5
  (3.7 cm lower, near the middle) stay under the planks. The waterline then falls at model z of about 41.

What changed (coordinator's brief from Aden's 12:38 screenshots):
  - hull: longer and leaner (half beam 128 against 150), a pointed raked stem with a cutwater and head rails, an upward
    sheer fore and aft, tumblehome above the gun band, a narrow raked transom with a window gallery and sill;
  - colours: mostly navy, one cream gun band edged in gold with closed lids, a tarred boot-top to just above the
    waterline. All painted darker than wanted, as the game shows the colour map at about 0.9 x value + 52;
  - deck: thick bulwarks with a capped rail and timberheads, entry ports on both sides at the gangplank, real stairs
    at the quarterdeck and forecastle breaks with breast rails, a grated hatch, a capstan and a ship's wheel, dark
    weathered planks matching Baron Maine's;
  - rig: bellied two-sided sails in warm canvas (a navy anchor on the main course), a spanker on the mizzen, two jibs
    on the bowsprit, channels at each mast, and shrouds, stays and backstays that end on a mast, a top, a channel or
    the bowsprit; a stern lantern and a small ensign.

Writes Portraits/SM_RCShip_Birman.obj, T_RCShip_Birman_D.png (2048, colour), _N.png and _MS.png (flat, 256).
usage: python3 scripts/make_birman_ship.py [--out Portraits]
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

TEX = 2048

# --- Hull lines (cm) ----------------------------------------------------------------------------------------------
X_TR = -430.0  # transom at the counter (z 60); it rakes aft as it rises
TR_RAKE = 0.09
STEM_Z = [0.0, 20.0, 60.0, 120.0, 215.0, 240.0]  # the stem: forefoot curving up into a raked bow
STEM_X = [215.0, 250.0, 282.0, 310.0, 338.0, 342.0]
PROF_Z = [0.0, 10.0, 22.0, 38.0, 60.0, 88.0, 120.0, 150.0, 183.0, 215.0, 250.0]  # half section amidships
PROF_Y = [8.0, 50.0, 85.0, 108.0, 121.0, 128.0, 126.0, 119.0, 112.0, 107.0, 102.0]
DECK_W, DECK_Q, DECK_F = 146.5, 202.0, 180.0  # waist, quarterdeck, forecastle
X_Q, X_F = -262.0, 175.0  # quarterdeck aft of X_Q, forecastle forward of X_F
GAP = (-123.0, -72.0)  # entry ports, round the gangplank piece at x -97.5
BULWARK = 9.0
Z_TOP = 260.0  # broadside v range
Z_LOW = [0.0, 10.0, 22.0, 38.0, 52.0, 70.0, 88.0, 108.0, 128.0, DECK_W]
Z_UP = [DECK_W, 165.0, 183.0, 205.0, 228.0]  # then the rail
STATIONS = [X_TR, -425, -415, -400, -380, -355, -330, -300, X_Q, -230, -190, -160, GAP[0], -97.5, GAP[1], -40, 0, 40,
            80, 120, 150, X_F, 200, 225, 250, 270, 290, 305, 318, 328, 335, 338]

# Masts: x, foot z, top z.
MASTS = {"fore": (215.0, DECK_F, 640.0), "main": (-30.0, DECK_W, 735.0), "mizzen": (-335.0, DECK_Q, 590.0)}
BOWSPRIT = ((322.0, 0.0, 206.0), (497.0, 0.0, 298.0))

# --- Atlas regions (u0, v0, u1, v1), v up from the bottom as in the OBJ --------------------------------------------
R_SIDE = (0.0, 0.62, 1.0, 1.0)
R_INNER = (0.0, 0.565, 1.0, 0.62)
R_CAP = (0.0, 0.55, 1.0, 0.565)
R_DECK = (0.0, 0.335, 1.0, 0.55)
R_TRANS = (0.0, 0.0, 0.2, 0.33)
R_SAILM = (0.21, 0.0, 0.40, 0.33)
R_SAIL = (0.41, 0.0, 0.58, 0.33)
R_JIB = (0.59, 0.0, 0.70, 0.33)
R_BULK = (0.71, 0.12, 0.84, 0.33)
R_FLAG = (0.71, 0.0, 0.745, 0.11)
R_LID = (0.75, 0.0, 0.785, 0.11)
R_HATCH = (0.79, 0.0, 0.84, 0.11)


def _cell(c: int, r: int) -> tuple:
    return (0.85 + 0.05 * c, 0.047 * r, 0.85 + 0.05 * (c + 1), 0.047 * (r + 1))


# Solid colours: 100-pixel cells, always sampled at their centre, so mip levels never bleed a neighbour in.
R_MAST, R_YARD, R_ROPE = _cell(0, 0), _cell(1, 0), _cell(2, 0)
R_GOLD, R_NAVY, R_CREAM = _cell(0, 1), _cell(1, 1), _cell(2, 1)
R_DARK, R_TREAD, R_IRON = _cell(0, 2), _cell(1, 2), _cell(2, 2)
R_WALE, R_LAMP, R_NAVYD = _cell(0, 3), _cell(1, 3), _cell(2, 3)
SOLIDS = {R_MAST, R_YARD, R_ROPE, R_GOLD, R_NAVY, R_CREAM, R_DARK, R_TREAD, R_IRON, R_WALE, R_LAMP, R_NAVYD}

# --- Colours, painted for the game's lift (shown ~ 0.9 x + 52) ----------------------------------------------------
NAVY = (3, 12, 40)  # build 6's (8, 15, 64) showed a bright royal blue in full sun; deeper and less purple now
NAVY_DARK = (1, 4, 20)
WALE_C = (12, 10, 9)  # tarred black, so the wales stand out from the navy
IRON = (28, 28, 30)
LAMP = (236, 190, 100)
CREAM = (176, 160, 118)  # near (210, 196, 158)
GOLD = (170, 120, 24)  # near (205, 160, 74)
TAR = (20, 15, 12)
WOOD = (76, 52, 34)  # Baron Maine's deck
WOOD_DARK = (50, 33, 21)
SPAR = (88, 62, 40)
CANVAS = (186, 168, 130)  # near (219, 203, 169), warm, not white
ROPE = (38, 28, 20)
GLASS = (34, 44, 60)


def smoothstep(a: float, b: float, x: float) -> float:
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def stem_x(z: float) -> float:
    return float(np.interp(z, STEM_Z, STEM_X))


def stem_z(x: float) -> float:
    return float(np.interp(x, STEM_X, STEM_Z))


def tr_x(z: float) -> float:
    return X_TR - TR_RAKE * max(0.0, z - 60.0)


def rail_z(x: float) -> float:
    return 183.0 + 6.0 * ((x + 20.0) / 300.0) ** 2 + 52.0 * smoothstep(-240.0, -300.0, x) + 30.0 * smoothstep(150.0, 215.0, x)


def keel_z(x: float) -> float:
    if x > STEM_X[0]:
        return stem_z(x)
    return 60.0 * smoothstep(-405.0, X_TR, x)


def prof_y(z: float) -> float:
    return float(np.interp(z, PROF_Z, PROF_Y))


def plan(x: float, z: float) -> float:
    """Share of the midship half beam at (x, z): a fine pointed entry forward, a narrowing run to the transom aft."""
    if x > 60.0:
        t = min(1.0, max(0.0, (x - 60.0) / (stem_x(z) - 60.0)))
        return max(0.0, 1.0 - t ** 1.7)
    if x < -230.0:
        t = min(1.0, max(0.0, (-230.0 - x) / (-230.0 - tr_x(z))))
        a = float(np.interp(z, [0.0, 60.0, 240.0], [0.75, 0.62, 0.26]))
        return 1.0 - a * t ** 1.6
    return 1.0


def half_at(x: float, z: float) -> float:
    return prof_y(z) * plan(x, z)


def deck_z(x: float) -> float:
    return DECK_Q if x < X_Q else DECK_F if x > X_F else DECK_W


def y_top(x: float) -> float:
    return half_at(x, rail_z(x))


def y_in(x: float) -> float:
    return max(0.0, y_top(x) - BULWARK)


SHROUD_DX = (-32.0, -14.0, 4.0, 22.0)


def channel(mx: float) -> tuple[float, float, float]:
    """(top z, hull half beam there, outer edge) of the channel at mast x: just under the rail, 8 cm proud."""
    zc = rail_z(mx) - 13.0
    ya = half_at(mx, zc)
    return zc, ya, ya + 8.0


def in_gap(x0: float, x1: float) -> bool:
    return x0 >= GAP[0] - 0.01 and x1 <= GAP[1] + 0.01


def region_uv(r: tuple, a: float, b: float) -> tuple[float, float]:
    if r in SOLIDS:
        a = b = 0.5
    u = r[0] + (r[2] - r[0]) * min(max(a, 0.0), 1.0)
    v = r[1] + (r[3] - r[1]) * min(max(b, 0.0), 1.0)
    return (min(max(u, 0.0005), 0.9995), min(max(v, 0.0005), 0.9995))


def mid(r: tuple) -> tuple[float, float]:
    return region_uv(r, 0.5, 0.5)


# --- Mesh ---------------------------------------------------------------------------------------------------------
class Mesh:
    def __init__(self) -> None:
        self.v: list[tuple] = []
        self.vt: list[tuple] = []
        self.vn: list[tuple] = []
        self.groups: dict[str, list] = {"RCShipHull": [], "RCShipSails": []}

    def tri(self, g: str, p, uv, hint=None, n=None) -> None:
        """One triangle. Winding is set from hint (the outward direction) or from n (corner normals); flat shading
        unless n is given."""
        a, b, c = (np.asarray(q, float) for q in p)
        fn = np.cross(b - a, c - a)
        ln = float(np.linalg.norm(fn))
        if ln < 1e-4:
            return
        fn /= ln
        want = np.asarray(hint, float) if hint is not None else (np.sum(np.asarray(n, float), 0) if n is not None else fn)
        if fn @ want < 0:
            p = [p[0], p[2], p[1]]; uv = [uv[0], uv[2], uv[1]]; fn = -fn
            if n is not None:
                n = [n[0], n[2], n[1]]
        corners = n if n is not None else [fn, fn, fn]
        face = []
        for q, t, nn in zip(p, uv, corners):
            nn = np.asarray(nn, float); nn = nn / (np.linalg.norm(nn) or 1.0)
            self.v.append(tuple(float(c) for c in q)); self.vt.append(t); self.vn.append(tuple(nn))
            k = len(self.v)
            face.append((k, k, k))
        self.groups[g].append(face)

    def quad(self, g, p, uv, hint=None, n=None, two=False):
        self.tri(g, [p[0], p[1], p[2]], [uv[0], uv[1], uv[2]], hint, None if n is None else [n[0], n[1], n[2]])
        self.tri(g, [p[0], p[2], p[3]], [uv[0], uv[2], uv[3]], hint, None if n is None else [n[0], n[2], n[3]])
        if two:
            h = None if hint is None else -np.asarray(hint, float)
            nn = None if n is None else [-np.asarray(q, float) for q in n]
            self.tri(g, [p[0], p[1], p[2]], [uv[0], uv[1], uv[2]], h, None if nn is None else [nn[0], nn[1], nn[2]])
            self.tri(g, [p[0], p[2], p[3]], [uv[0], uv[2], uv[3]], h, None if nn is None else [nn[0], nn[2], nn[3]])

    def poly(self, g, pts, uvf, hint):
        """Fan from the centroid; uvf(point) gives each corner's UV."""
        c = np.mean(np.asarray(pts, float), 0)
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            self.tri(g, [c, a, b], [uvf(c), uvf(a), uvf(b)], hint)

    def sheet(self, g, grid: np.ndarray, uvs, hint) -> None:
        """A two-sided cloth, rows x cols of points, smooth normals; front side faces hint."""
        du = np.gradient(grid, axis=1); dv = np.gradient(grid, axis=0)
        nrm = np.cross(du, dv)
        ln = np.linalg.norm(nrm, axis=2, keepdims=True); ln[ln == 0] = 1
        nrm /= ln
        h = np.asarray(hint, float)
        if np.sum(nrm.reshape(-1, 3) @ h) < 0:
            nrm = -nrm
        rows, cols = grid.shape[0] - 1, grid.shape[1] - 1
        for side in (1, -1):
            for j in range(rows):
                for i in range(cols):
                    q = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
                    p = [grid[a, b] for a, b in q]
                    t = [uvs[a][b] for a, b in q]
                    n = [nrm[a, b] * side for a, b in q]
                    self.quad(g, p, t, h * side, n)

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


def box(m: Mesh, lo, hi, r, g="RCShipHull", skip_bottom=False) -> None:
    x0, y0, z0 = lo; x1, y1, z1 = hi
    c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    faces = [((0, 1, 2, 3), (0, 0, -1)), ((4, 5, 6, 7), (0, 0, 1)), ((0, 1, 5, 4), (0, -1, 0)), ((3, 2, 6, 7), (0, 1, 0)),
             ((1, 2, 6, 5), (1, 0, 0)), ((0, 3, 7, 4), (-1, 0, 0))]
    uv = [region_uv(r, 0.1, 0.1), region_uv(r, 0.9, 0.1), region_uv(r, 0.9, 0.9), region_uv(r, 0.1, 0.9)]
    for f, h in faces:
        if skip_bottom and h == (0, 0, -1):
            continue
        m.quad(g, [c[i] for i in f], uv, h)


def cylinder(m: Mesh, a, b, ra, rb, n, r, caps=True, g="RCShipHull") -> None:
    a = np.array(a, float); b = np.array(b, float)
    ax = b - a; ax /= np.linalg.norm(ax)
    ref = np.array([0, 0, 1.0]) if abs(ax[2]) < 0.9 else np.array([1.0, 0, 0])
    e1 = np.cross(ax, ref); e1 /= np.linalg.norm(e1); e2 = np.cross(ax, e1)
    dirs = [math.cos(2 * math.pi * i / n) * e1 + math.sin(2 * math.pi * i / n) * e2 for i in range(n + 1)]
    for i in range(n):
        p = [a + ra * dirs[i], a + ra * dirs[i + 1], b + rb * dirs[i + 1], b + rb * dirs[i]]
        uv = [region_uv(r, i / n, 0), region_uv(r, (i + 1) / n, 0), region_uv(r, (i + 1) / n, 1), region_uv(r, i / n, 1)]
        m.quad(g, p, uv, None, [dirs[i], dirs[i + 1], dirs[i + 1], dirs[i]])
    if caps:
        for c, rad, h in ((a, ra, -ax), (b, rb, ax)):
            for i in range(1, n - 1):
                m.tri(g, [c + rad * dirs[0], c + rad * dirs[i], c + rad * dirs[i + 1]], [mid(r)] * 3, h)


def rope(m: Mesh, a, b, rad=1.5) -> None:
    cylinder(m, a, b, rad, rad * 0.9, 4, R_ROPE, caps=False)


# --- Hull ---------------------------------------------------------------------------------------------------------
def hull_grid():
    xs = STATIONS
    nlow = len(Z_LOW)
    grid = []
    for x in xs:
        top = rail_z(x if x != X_TR else X_TR)
        zb = keel_z(x)
        col = []
        rows = [min(max(z, zb), max(zb, DECK_W)) for z in Z_LOW] + [min(max(z, zb, DECK_W), top) for z in Z_UP[1:]] + [top]
        for z in rows:
            xv = tr_x(z) if x == X_TR else x
            col.append((xv, half_at(xv, z), z))
        grid.append(col)
    return np.array(grid), nlow


def hull_normals(G: np.ndarray) -> np.ndarray:
    ni, nk = G.shape[:2]
    N = np.zeros_like(G)
    for i in range(ni - 1):
        for k in range(nk - 1):
            a, b, d = G[i, k], G[i + 1, k], G[i, k + 1]
            c = G[i + 1, k + 1]
            n = np.cross(d - a, b - a) + np.cross(b - c, d - c)  # both outward on the starboard grid
            for q in ((i, k), (i + 1, k), (i, k + 1), (i + 1, k + 1)):
                N[q] += n
    ln = np.linalg.norm(N, axis=2, keepdims=True); ln[ln == 0] = 1
    return N / ln


def build_hull(m: Mesh) -> float:
    G, nlow = hull_grid()
    N = hull_normals(G)
    xs = STATIONS
    s = [0.0]
    for i in range(1, len(xs)):
        s.append(s[-1] + math.hypot(xs[i] - xs[i - 1], half_at(xs[i], 100) - half_at(xs[i - 1], 100)))
    s_len = s[-1] + 2.0
    side_uv = lambda si, z: region_uv(R_SIDE, si / s_len, z / Z_TOP)  # noqa: E731
    ni, nk = G.shape[:2]
    for i in range(ni - 1):
        for k in range(nk - 1):
            if k >= nlow - 1 and in_gap(xs[i], xs[i + 1]):
                continue
            q = [(i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1)]
            for sg in (1, -1):
                p = [G[a] * (1, sg, 1) for a in q]
                fn = (np.cross(p[3] - p[0], p[1] - p[0]) + np.cross(p[1] - p[2], p[3] - p[2])) * sg
                n = [N[a] * (1, sg, 1) for a in q]
                n = [nn if nn @ fn > 0 else fn for nn in n]
                uv = [side_uv(s[a[0]], G[a][2]) for a in q]
                m.quad("RCShipHull", p, uv, fn, n)
    # keel bottom
    for i in range(ni - 1):
        a, b = G[i, 0], G[i + 1, 0]
        p = [a, b, b * (1, -1, 1), a * (1, -1, 1)]
        m.quad("RCShipHull", p, [mid(R_DARK)] * 4, (0, 0, -1))
    # transom: the last station, both sides
    col = [tuple(G[0, k]) for k in range(nk)]
    star = []
    for q in col:
        if not star or np.linalg.norm(np.subtract(q, star[-1])) > 0.5:
            star.append(q)
    pts = star + [(x, -y, z) for x, y, z in reversed(star) if y > 0.5]
    tuv = lambda p: region_uv(R_TRANS, 0.5 + p[1] / 160.0, p[2] / Z_TOP)  # noqa: E731
    m.poly("RCShipHull", pts, tuv, (-1, 0, 0.1))
    return s_len


def deck_stations():
    """(x, deck z, half width) along the decks, with steps doubled at the breaks and the entry ports."""
    xs = [x for x in STATIONS if x != X_TR]
    out = [(tr_x(DECK_Q) + BULWARK, DECK_Q, y_in(-425.0) - 4)]
    for x in xs:
        if x == X_Q:
            out += [(x, DECK_Q, y_in(x)), (x, DECK_W, y_in(x))]
        elif x == X_F:
            out += [(x, DECK_W, y_in(x)), (x, DECK_F, y_in(x))]
        elif x == GAP[0]:
            out += [(x, DECK_W, y_in(x)), (x, DECK_W, half_at(x, DECK_W))]
        elif x == GAP[1]:
            out += [(x, DECK_W, half_at(x, DECK_W)), (x, DECK_W, y_in(x))]
        elif GAP[0] < x < GAP[1]:
            out.append((x, DECK_W, half_at(x, DECK_W)))
        else:
            out.append((x, deck_z(x), y_in(x)))
    return out


def build_decks(m: Mesh) -> None:
    ds = deck_stations()
    du = lambda x: (x + 450.0) / 800.0  # noqa: E731
    dv = lambda y: 0.5 + y / 280.0  # noqa: E731
    for (x0, z0, w0), (x1, z1, w1) in zip(ds, ds[1:]):
        if abs(x1 - x0) < 0.01 or z0 != z1:
            continue
        p = [(x0, -w0, z0), (x1, -w1, z1), (x1, w1, z1), (x0, w0, z0)]
        uv = [region_uv(R_DECK, du(x0), dv(-w0)), region_uv(R_DECK, du(x1), dv(-w1)), region_uv(R_DECK, du(x1), dv(w1)),
              region_uv(R_DECK, du(x0), dv(w0))]
        m.quad("RCShipHull", p, uv, (0, 0, 1))
    # bulkheads at the breaks
    for x, zlo, zhi, h in ((X_Q, DECK_W, DECK_Q, (1, 0, 0)), (X_F, DECK_W, DECK_F, (-1, 0, 0))):
        w = y_in(x)
        p = [(x, -w, zlo), (x, w, zlo), (x, w, zhi), (x, -w, zhi)]
        hh = (zhi - zlo) / (DECK_Q - DECK_W)
        uv = [region_uv(R_BULK, 0, 0), region_uv(R_BULK, 1, 0), region_uv(R_BULK, 1, hh), region_uv(R_BULK, 0, hh)]
        m.quad("RCShipHull", p, uv, h)
    # inner bulwarks and the rail cap
    xs = [x for x in STATIONS if x != X_TR]
    xs = [tr_x(rail_z(-430)) + BULWARK] + xs
    for x0, x1 in zip(xs, xs[1:]):
        if in_gap(x0, x1):
            continue
        r0, r1 = rail_z(x0), rail_z(x1)
        w0, w1 = y_in(x0), y_in(x1)
        o0, o1 = y_top(x0), y_top(x1)
        if x0 < -425:
            w0, o0 = y_in(-425.0) - 4, y_top(-425.0) - 3
        d0 = deck_z(x0 + 0.02); d1 = deck_z(x1 - 0.02)
        iu = lambda x: (x + 450.0) / 800.0  # noqa: E731
        for sg in (1, -1):
            p = [(x0, sg * w0, d0), (x1, sg * w1, d1), (x1, sg * w1, r1), (x0, sg * w0, r0)]
            uv = [region_uv(R_INNER, iu(x0), 0), region_uv(R_INNER, iu(x1), 0), region_uv(R_INNER, iu(x1), (r1 - d1) / 60),
                  region_uv(R_INNER, iu(x0), (r0 - d0) / 60)]
            m.quad("RCShipHull", p, uv, (0, -sg, 0))
            # cap: top, outer lip, inner lip
            ca = [(x0, sg * (o0 + 3), r0 + 5), (x1, sg * (o1 + 3), r1 + 5), (x1, sg * max(w1 - 3, 0), r1 + 5), (x0, sg * max(w0 - 3, 0), r0 + 5)]
            m.quad("RCShipHull", ca, [region_uv(R_CAP, iu(x0), 1), region_uv(R_CAP, iu(x1), 1), region_uv(R_CAP, iu(x1), 0), region_uv(R_CAP, iu(x0), 0)], (0, 0, 1))
            m.quad("RCShipHull", [(x0, sg * (o0 + 3), r0), (x1, sg * (o1 + 3), r1), ca[1], ca[0]], [mid(R_DARK)] * 4, (0, sg, 0))
            m.quad("RCShipHull", [(x0, sg * max(w0 - 3, 0), r0), (x1, sg * max(w1 - 3, 0), r1), ca[2], ca[3]], [mid(R_DARK)] * 4, (0, -sg, 0))
    # bulwark ends at the entry ports
    for x, h in ((GAP[0], (1, 0, 0)), (GAP[1], (-1, 0, 0))):
        r = rail_z(x)
        for sg in (1, -1):
            p = [(x, sg * y_in(x), DECK_W), (x, sg * half_at(x, DECK_W), DECK_W), (x, sg * y_top(x), r), (x, sg * y_in(x), r)]
            m.quad("RCShipHull", p, [mid(R_NAVY)] * 4, h)
        # entry port stanchions
        for sg in (1, -1):
            yc = sg * (y_top(x) - 4)
            xc = x + (3 if h[0] > 0 else -3)
            box(m, (xc - 3, yc - 3, DECK_W), (xc + 3, yc + 3, r + 22), R_DARK, skip_bottom=True)
            box(m, (xc - 4, yc - 4, r + 22), (xc + 4, yc + 4, r + 25), R_GOLD, skip_bottom=True)
    # stern: inner face of the transom bulwark, and its cap
    xi = tr_x(DECK_Q) + BULWARK
    rt = rail_z(-430.0)
    w = y_in(-425.0) - 4
    m.quad("RCShipHull", [(xi, -w, DECK_Q), (xi, w, DECK_Q), (xi, w, rt), (xi, -w, rt)], [mid(R_BULK)] * 4, (1, 0, 0))
    box(m, (tr_x(rt) - 3, -y_top(-425.0), rt), (xi + 3, y_top(-425.0), rt + 5), R_DARK, skip_bottom=True)
    # timberheads along the cap
    for x in np.arange(-410.0, 320.0, 40.0):
        if GAP[0] - 8 < x < GAP[1] + 8 or y_in(x) < 14:
            continue
        r = rail_z(x) + 5
        for sg in (1, -1):
            yc = sg * (y_top(x) + y_in(x)) / 2
            box(m, (x - 2.5, yc - 2.5, r), (x + 2.5, yc + 2.5, r + 4), R_DARK, skip_bottom=True)


def build_fittings(m: Mesh) -> None:
    # stairs at the quarterdeck break (two, going forward and down) and at the forecastle break (two, going aft)
    for xb, z_hi, nsteps, sign in ((X_Q, DECK_Q, 5, 1), (X_F, DECK_F, 3, -1)):
        rise = (z_hi - DECK_W) / nsteps
        w = y_in(xb)
        for yc in (w - 26, -(w - 26)):
            for j in range(nsteps):
                k = nsteps - 1 - j  # j = 0 is the bottom step, furthest out
                xa = xb + sign * 14 * k
                xb2 = xb + sign * 14 * (k + 1)
                box(m, (min(xa, xb2), yc - 17, DECK_W), (max(xa, xb2), yc + 17, DECK_W + rise * (j + 1)), R_TREAD, skip_bottom=True)
                xn = xa + sign * 1.5
                box(m, (min(xa, xn), yc - 17.5, DECK_W + rise * (j + 1) - 1.5), (max(xa, xn), yc + 17.5, DECK_W + rise * (j + 1) + 0.3), R_DARK, skip_bottom=True)
        # breast rail along the break, open over the stairs
        zr = z_hi
        posts = [y for y in np.linspace(-w + 4, w - 4, 11) if abs(abs(y) - (w - 26)) > 20]
        for y in posts:
            box(m, (xb - sign * 4 - 2, y - 2, zr), (xb - sign * 4 + 2, y + 2, zr + 32), R_DARK, skip_bottom=True)
        for a, b in ((-w + 4, -(w - 26) - 20), (-(w - 26) + 20, (w - 26) - 20), ((w - 26) + 20, w - 4)):
            cylinder(m, (xb - sign * 4, a, zr + 32), (xb - sign * 4, b, zr + 32), 2.6, 2.6, 6, R_DARK)
    # grated hatch on the waist
    box(m, (35, -30, DECK_W), (95, 30, DECK_W + 8), R_DARK, skip_bottom=True)
    m.quad("RCShipHull", [(37, -28, DECK_W + 8.2), (93, -28, DECK_W + 8.2), (93, 28, DECK_W + 8.2), (37, 28, DECK_W + 8.2)],
           [region_uv(R_HATCH, 0, 0), region_uv(R_HATCH, 1, 0), region_uv(R_HATCH, 1, 1), region_uv(R_HATCH, 0, 1)], (0, 0, 1))
    # capstan: a drum with whelps, a cap, and eight short bars
    cx, z0 = -175.0, DECK_W
    cylinder(m, (cx, 0, z0), (cx, 0, z0 + 4), 19, 19, 12, R_DARK)  # foot
    cylinder(m, (cx, 0, z0 + 4), (cx, 0, z0 + 22), 12, 10, 12, R_TREAD)  # drum
    for i in range(6):  # whelps
        a = 2 * math.pi * i / 6
        d = np.array([math.cos(a), math.sin(a), 0])
        c = np.array([cx, 0, 0]) + d * 11
        box(m, (c[0] - 2, c[1] - 2, z0 + 4), (c[0] + 2, c[1] + 2, z0 + 20), R_DARK, skip_bottom=True)
    cylinder(m, (cx, 0, z0 + 22), (cx, 0, z0 + 29), 16, 16, 12, R_DARK)  # drumhead
    for i in range(8):
        a = 2 * math.pi * (i + 0.5) / 8
        d = np.array([math.cos(a), math.sin(a), 0])
        cylinder(m, np.array([cx, 0, z0 + 25.5]) + d * 15, np.array([cx, 0, z0 + 25.5]) + d * 30, 1.6, 1.4, 5, R_YARD)
    # ship's wheel on the quarterdeck, facing aft: rim, eight spokes with handles, hub, two stanchions
    wx, wz, wr = -392.0, DECK_Q + 36, 19.0
    for yy in (-9.0, 9.0):
        box(m, (wx - 3, yy - 2.5, DECK_Q), (wx + 3, yy + 2.5, wz + 4), R_DARK, skip_bottom=True)
    cylinder(m, (wx, -11, wz), (wx, 11, wz), 2.2, 2.2, 6, R_DARK)  # axle
    rim = [np.array([wx - 6, wr * math.cos(2 * math.pi * i / 16), wz + wr * math.sin(2 * math.pi * i / 16)]) for i in range(17)]
    for p0, p1 in zip(rim, rim[1:]):
        cylinder(m, p0, p1, 1.8, 1.8, 5, R_TREAD, caps=False)
    for i in range(8):
        a = 2 * math.pi * i / 8
        d = np.array([0, math.cos(a), math.sin(a)])
        c = np.array([wx - 6, 0, wz])
        cylinder(m, c, c + d * wr, 1.1, 1.1, 4, R_TREAD, caps=False)
        cylinder(m, c + d * wr, c + d * (wr + 7), 1.6, 1.0, 5, R_GOLD)
    cylinder(m, (wx - 9, 0, wz), (wx - 3, 0, wz), 4, 4, 8, R_GOLD)  # hub
    # channels: slim dark planks tight under the rail, iron chain plates below each shroud
    for name, (mx, _, _) in MASTS.items():
        zc, ya, yo = channel(mx)
        for sg in (1, -1):
            y0, y1 = sorted((sg * (ya - 3), sg * yo))
            box(m, (mx - 44, y0, zc - 3), (mx + 26, y1, zc), R_DARK)
            for dx in SHROUD_DX + (-40.0,):
                yb = sg * (half_at(mx + dx, zc - 28) + 0.8)
                cylinder(m, (mx + dx, sg * (yo - 1.5), zc - 3), (mx + dx, yb, zc - 30), 0.9, 0.9, 4, R_IRON, caps=False)
    # rudder
    box(m, (tr_x(60) - 14, -5, 3), (-412.0, 5, 200), R_NAVY)  # hugs the sternpost; its fore part is inside the hull
    # stern gallery sill and cornice
    for z0, z1, dx in ((154.0, 159.0, 9.0), (198.0, 203.0, 7.0)):
        wv = half_at(-428.0, z1) - 4
        x = tr_x(z0)
        box(m, (x - dx, -wv, z0), (x + 1, wv, z1), R_GOLD)
    # stern lantern on the taffrail: bracket, base, six glazed sides between dark posts, roof, finial
    rt = rail_z(-430.0) + 5
    lx = tr_x(rt) + 3
    cylinder(m, (lx, 0, rt), (lx - 4, 0, rt + 14), 2.2, 2.2, 6, R_DARK)
    zb = rt + 14
    cylinder(m, (lx - 4, 0, zb), (lx - 4, 0, zb + 3), 9, 9, 6, R_DARK)
    cylinder(m, (lx - 4, 0, zb + 3), (lx - 4, 0, zb + 19), 7, 8.5, 6, R_LAMP)
    for i in range(6):
        a = 2 * math.pi * i / 6 + math.pi / 6
        dy, dx = 8.2 * math.sin(a), 8.2 * math.cos(a)
        r0 = np.array([lx - 4 + dx * 0.85, dy * 0.85, zb + 3]); r1 = np.array([lx - 4 + dx, dy, zb + 19])
        cylinder(m, r0, r1, 0.9, 0.9, 4, R_DARK, caps=False)
    cylinder(m, (lx - 4, 0, zb + 19), (lx - 4, 0, zb + 21), 10.5, 10.5, 6, R_GOLD)
    cylinder(m, (lx - 4, 0, zb + 21), (lx - 4, 0, zb + 30), 10, 1.5, 6, R_DARK)
    cylinder(m, (lx - 4, 0, zb + 30), (lx - 4, 0, zb + 34), 1.8, 0.6, 5, R_GOLD)
    # cutwater and knee of the head: a thin navy blade along the stem, gilded on its leading edge
    zs = np.linspace(12, 214, 14)
    front = [(stem_x(z) + 4 + 36 * smoothstep(90, 205, z), z) for z in zs]
    back = [(stem_x(z) - 12, z) for z in zs]
    for (fa, za), (fb, zb2), (ba, _), (bb, _) in zip(front, front[1:], back, back[1:]):
        for sg in (1, -1):
            m.quad("RCShipHull", [(ba, sg * 4, za), (fa, sg * 4, za), (fb, sg * 4, zb2), (bb, sg * 4, zb2)], [mid(R_NAVY)] * 4, (0, sg, 0))
        m.quad("RCShipHull", [(fa, -4, za), (fa, 4, za), (fb, 4, zb2), (fb, -4, zb2)], [mid(R_GOLD)] * 4, (1, 0, -0.2))
    ft, zt = front[-1]
    m.quad("RCShipHull", [(back[-1][0], -4, zt), (ft, -4, zt), (ft, 4, zt), (back[-1][0], 4, zt)], [mid(R_GOLD)] * 4, (0, 0, 1))
    # head rails from the bow to the knee
    for sg in (1, -1):
        for z, k in ((196.0, 0.0), (176.0, 10.0)):
            xb = 300.0 - k
            cylinder(m, (xb, sg * half_at(xb, z), z), (ft - 8 - k, sg * 4.5, zt - 6 - k), 2.2, 2.0, 5, R_GOLD, caps=False)


LOWER_PORTS = np.arange(-385.0, 262.0, 40.0)
LOWER_Z = 95.0
UPPER_PORTS = [x for x in np.arange(-245.0, 170.0, 40.0) if not (GAP[0] - 14 < x < GAP[1] + 14)]
UPPER_Z = 137.5
WALES = ((119.0, 124.0), (151.0, 156.0))  # above the gun band, following it


def obox(m: Mesh, c, t, n, ht: float, hz: float, hn: float, r) -> None:
    """A box at c with half sizes ht along t (horizontal), hz up, hn along n (outward); the back face is left off."""
    c, t, n = (np.asarray(q, float) for q in (c, t, n))
    u = np.array([0.0, 0.0, 1.0])
    P = lambda a, b, d: c + a * ht * t + b * hz * u + d * hn * n  # noqa: E731
    uv = [region_uv(r, 0, 0), region_uv(r, 1, 0), region_uv(r, 1, 1), region_uv(r, 0, 1)]
    m.quad("RCShipHull", [P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1)], uv, n)
    m.quad("RCShipHull", [P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1)], [mid(R_NAVYD)] * 4, -u)
    m.quad("RCShipHull", [P(-1, 1, -1), P(1, 1, -1), P(1, 1, 1), P(-1, 1, 1)], [mid(R_NAVYD)] * 4, u)
    m.quad("RCShipHull", [P(-1, -1, -1), P(-1, 1, -1), P(-1, 1, 1), P(-1, -1, 1)], [mid(R_NAVYD)] * 4, -t)
    m.quad("RCShipHull", [P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1)], [mid(R_NAVYD)] * 4, t)


def hull_frame(x: float, z: float, sg: int):
    """Point on the hull at (x, z) on side sg, its horizontal tangent and outward normal."""
    y = half_at(x, z)
    dy = (half_at(x + 2, z) - half_at(x - 2, z)) / 4.0
    t = np.array([1.0, sg * dy, 0.0]); t /= np.linalg.norm(t)
    n = np.array([-dy, 1.0, 0.0]) * (1, sg, 1); n /= np.linalg.norm(n)
    if sg < 0:
        n = np.array([-dy, -1.0, 0.0]) / math.hypot(dy, 1.0)
    return np.array([x, sg * y, z]), t, n


def build_hull_detail(m: Mesh) -> None:
    # raised wales: two thin dark strakes standing 2.5 cm proud, following the gun band's sheer
    from_x = [x for x in STATIONS if x != X_TR] + []
    for z0r, z1r in WALES:
        for sg in (1, -1):
            pts = []
            for x in from_x:
                o = band_off(x)
                z0, z1 = z0r + o, z1r + o
                y0, y1 = half_at(x, z0), half_at(x, z1)
                if min(y0, y1) < 8:
                    break
                pts.append((x, y0, y1, z0, z1))
            for (xa, a0, a1, za0, za1), (xb, b0, b1, zb0, zb1) in zip(pts, pts[1:]):
                out = lambda x, y, z: (x, sg * (y + 2.5), z)  # noqa: E731
                inn = lambda x, y, z: (x, sg * (y - 0.5), z)  # noqa: E731
                m.quad("RCShipHull", [out(xa, a0, za0), out(xb, b0, zb0), out(xb, b1, zb1), out(xa, a1, za1)], [mid(R_WALE)] * 4, (0, sg, 0))
                m.quad("RCShipHull", [inn(xa, a1, za1), inn(xb, b1, zb1), out(xb, b1, zb1), out(xa, a1, za1)], [mid(R_WALE)] * 4, (0, 0, 1))
                m.quad("RCShipHull", [inn(xa, a0, za0), inn(xb, b0, zb0), out(xb, b0, zb0), out(xa, a0, za0)], [mid(R_WALE)] * 4, (0, 0, -1))
    # raised gunport lids on the cream band, hinged at the top
    for x in LOWER_PORTS:
        z = LOWER_Z + band_off(x)
        for sg in (1, -1):
            p, t, n = hull_frame(x, z, sg)
            obox(m, p + n * 0.7, t, n, 8.0, 8.0, 1.2, R_LID)
    # catheads at the bow, each with a small anchor hanging from it
    for sg in (1, -1):
        xc = 280.0
        zc = rail_z(xc) - 5
        a = np.array([xc - 6, sg * (y_in(xc) - 2), zc])
        b = np.array([xc + 14, sg * (y_top(xc) + 30), zc + 3])
        cylinder(m, a, b, 4.2, 4.0, 4, R_DARK)
        cylinder(m, b, b + (b - a) / np.linalg.norm(b - a) * 1.5, 4.6, 4.6, 4, R_GOLD)
        anchor_model(m, b + np.array([0, -sg * 2, -6]), sg)


def anchor_model(m: Mesh, top, sg: int) -> None:
    """A small iron anchor hanging from a ring: shank, wooden stock, two arms with flukes."""
    top = np.asarray(top, float)
    ring_c = top + np.array([0, 0, -4])
    for i in range(8):
        a0, a1 = 2 * math.pi * i / 8, 2 * math.pi * (i + 1) / 8
        p0 = ring_c + np.array([4 * math.cos(a0), 0, 4 * math.sin(a0)])
        p1 = ring_c + np.array([4 * math.cos(a1), 0, 4 * math.sin(a1)])
        cylinder(m, p0, p1, 0.9, 0.9, 4, R_IRON, caps=False)
    s0 = ring_c + np.array([0, 0, -4])
    s1 = s0 + np.array([0, 0, -52])
    cylinder(m, s0, s1, 1.8, 2.2, 6, R_IRON)
    st = s0 + np.array([0, 0, -6])
    cylinder(m, st + np.array([-17, 0, 0]), st + np.array([17, 0, 0]), 2.4, 2.4, 4, R_DARK)
    for side in (-1, 1):
        tip = s1 + np.array([side * 17, 0, 13])
        cylinder(m, s1, tip, 2.0, 1.6, 5, R_IRON)
        d = (tip - s1) / np.linalg.norm(tip - s1)
        f0 = tip - d * 7
        m.tri("RCShipHull", [f0 + np.array([0, 3, 0]), tip + d * 2, f0 + np.array([side * 5, 0, -4])], [mid(R_IRON)] * 3, (0, 1, 0))
        m.tri("RCShipHull", [f0 + np.array([0, -3, 0]), tip + d * 2, f0 + np.array([side * 5, 0, -4])], [mid(R_IRON)] * 3, (0, -1, 0))
        m.tri("RCShipHull", [f0 + np.array([0, 3, 0]), f0 + np.array([0, -3, 0]), tip + d * 2], [mid(R_IRON)] * 3, (-side, 0, 0.5))
    del sg


# ---- Model parts: optional pieces that sit on top of the coded ship. Each has one switch; off, the ship is exactly
# the coded one. Hull, decks, masts and sails are always coded.
USE_BOAT_MODEL = True
PARTS = Path(__file__).resolve().parent / "model_parts"
R_BOAT_MODEL = (0.862, 0.197, 0.993, 0.323)  # free corner of the atlas the boat's texture is packed into
BOAT = dict(x=94.0, length=146.0, z=DECK_W + 9.0)  # stowed on chocks over the waist hatch, clear of the gangplank


def load_part(path: Path):
    """Exported OBJ (Y up, metres-ish) -> lists of Z-up positions, uvs, normals and triangle corner indices."""
    V, T, N, F = [], [], [], []
    for line in open(path):
        k = line.split()
        if not k:
            continue
        if k[0] == "v":
            x, y, z = map(float, k[1:4]); V.append((x, -z, y))
        elif k[0] == "vt":
            T.append(tuple(map(float, k[1:3])))
        elif k[0] == "vn":
            x, y, z = map(float, k[1:4]); N.append((x, -z, y))
        elif k[0] == "f":
            c = [tuple(int(i) - 1 if i else -1 for i in q.split("/")) for q in k[1:]]
            for j in range(1, len(c) - 1):
                F.append((c[0], c[j], c[j + 1]))
    return np.array(V), np.array(T), np.array(N), F


def build_boat_model(m: Mesh) -> None:
    V, T, N, F = load_part(PARTS / "birman_jolly_boat.obj")
    lo, hi = V.min(0), V.max(0)
    s = BOAT["length"] / (hi[0] - lo[0])
    P = (V - [(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, lo[2]]) * s + [BOAT["x"], 0.0, BOAT["z"]]
    r = R_BOAT_MODEL
    for f in F:
        p = [P[c[0]] for c in f]
        uv = [(r[0] + (r[2] - r[0]) * T[c[1]][0], r[1] + (r[3] - r[1]) * T[c[1]][1]) for c in f]
        n = [N[c[2]] for c in f]
        # two-sided: the export leaves some rim faces one-sided, and the game culls back faces
        m.tri("RCShipHull", p, uv, n=n)
        m.tri("RCShipHull", [p[0], p[2], p[1]], [uv[0], uv[2], uv[1]], n=[-np.asarray(q) for q in (n[0], n[2], n[1])])
    # two chocks under it
    for dx in (-40.0, 40.0):
        box(m, (BOAT["x"] + dx - 4, -16, DECK_W), (BOAT["x"] + dx + 4, 16, BOAT["z"] + 4), R_DARK, skip_bottom=True)


def pack_boat_model(img: Image.Image) -> None:
    """Packs the boat's own map into R_BOAT_MODEL, with its islands grown outwards so mip levels don't show seams."""
    _, T, _, F = load_part(PARTS / "birman_jolly_boat.obj")
    x0, y0 = px(R_BOAT_MODEL, 0, 1); x1, y1 = px(R_BOAT_MODEL, 1, 0)
    w, h = x1 - x0, y1 - y0
    src = Image.open(PARTS / "birman_jolly_boat_D.png").convert("RGB").resize((w, h), Image.LANCZOS)
    mask = Image.new("L", (w, h), 0)
    md = ImageDraw.Draw(mask)
    for f in F:
        md.polygon([(T[c[1]][0] * w, (1 - T[c[1]][1]) * h) for c in f], fill=255)
    a = np.asarray(src).astype(np.float32); k = np.asarray(mask) > 0
    # The part's blue paint runs teal: put it on the ship's navy, keeping its light and dark
    blue = (a[..., 2] > a[..., 0] + 12) & (a[..., 2] > a[..., 1])
    lum = a.mean(-1, keepdims=True) / max(np.mean(NAVY), 1.0)
    a = np.where(blue[..., None], (np.asarray(NAVY, np.float32) * np.clip(lum * 0.6, 0.6, 2.2)), a)
    for _ in range(12):  # grow the islands into the gaps
        grow = np.zeros_like(k); acc = np.zeros_like(a); cnt = np.zeros(k.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            ks = np.roll(k, (dy, dx), (0, 1)); as_ = np.roll(a, (dy, dx), (0, 1))
            acc += as_ * ks[..., None]; cnt += ks
        new = (~k) & (cnt > 0)
        a[new] = acc[new] / cnt[new][:, None]; k = k | new
    img.paste(Image.fromarray(a.clip(0, 255).astype(np.uint8)), (x0, y0))


def build_rig(m: Mesh) -> None:
    S = "RCShipSails"
    tops = {}
    for name, (mx, z0, top) in MASTS.items():
        zt = z0 + 0.5 * (top - z0)
        zx = z0 + 0.78 * (top - z0)
        tops[name] = (zt, zx)
        cylinder(m, (mx, 0, z0 - 1), (mx, 0, zt + 6), 9.5, 8.0, 8, R_MAST)
        cylinder(m, (mx + 3, 0, zt), (mx + 3, 0, top), 6.5, 3.5, 8, R_MAST)
        box(m, (mx - 22, -27, zt), (mx + 24, 27, zt + 5), R_DARK)  # top
        box(m, (mx - 9, -20, zx), (mx + 11, 20, zx + 3), R_DARK)  # crosstrees
        cylinder(m, (mx, 0, z0), (mx, 0, z0 + 6), 13, 12, 8, R_DARK)  # partners
    # square sails: (mast, yard z, yard half span) bottom to top; sail from one yard down to the next (course to foot)
    yards = {
        "fore": [(395.0, 135.0), (520.0, 105.0), (615.0, 72.0)],
        "main": [(425.0, 150.0), (585.0, 118.0), (700.0, 82.0)],
        "mizzen": [(381.0, 105.0), (490.0, 88.0), (570.0, 60.0)],
    }
    feet = {"fore": 238.0, "main": 228.0}
    for name, ys in yards.items():
        mx = MASTS[name][0] + 3
        for k, (yz, half) in enumerate(ys):
            cylinder(m, (mx + 8, -half - 8, yz), (mx + 8, half + 8, yz), 4.6, 4.6, 6, R_YARD)
            if k == 0 and name not in feet:
                continue  # mizzen: crossjack yard, no course
            if k == 0:
                foot_z, foot_half = feet[name], half * 1.02
            else:
                foot_z, foot_half = ys[k - 1][0] + 6, ys[k - 1][1] * 0.92
            square_sail(m, mx + 13, yz - 4, foot_z, half * 0.96, foot_half, R_SAILM if (name == "main" and k == 0) else R_SAIL)
    # spanker on the mizzen: gaff and boom
    mzx = MASTS["mizzen"][0]
    gaff = ((mzx - 8, 372.0), (-468.0, 408.0))
    boom = ((mzx - 8, 252.0), (-492.0, 258.0))
    for (xa, za), (xb, zb) in (gaff, boom):
        cylinder(m, (xa, 0, za), (xb, 0, zb), 4.2, 3.2, 6, R_YARD)
    spanker(m, gaff, boom)
    # bowsprit and jibs
    (bx0, _, bz0), (bx1, _, bz1) = BOWSPRIT
    cylinder(m, BOWSPRIT[0], BOWSPRIT[1], 8.5, 4.0, 8, R_MAST)
    at = lambda x: (x, 0.0, bz0 + (x - bx0) * (bz1 - bz0) / (bx1 - bx0))  # noqa: E731
    fx = MASTS["fore"][0]
    fzt, fzx = tops["fore"]
    jibs = [(at(489.0), (fx + 6, 0.0, 600.0), (340.0, 0.0, 262.0)), (at(425.0), (fx + 6, 0.0, fzt + 90), (305.0, 0.0, 238.0))]
    for tack, head, clew in jibs:
        jib(m, tack, head, clew)
        rope(m, (tack[0], 0, tack[2] + 2), (head[0], 0, head[2] + 3), 1.3)
    # standing rigging: shrouds from the channels to the tops, topmast shrouds to the crosstrees, backstays, stays
    for name, (mx, z0, top) in MASTS.items():
        zt, zx = tops[name]
        zc, _, yo = channel(mx)
        for sg in (1, -1):
            low = [np.array([mx + dx, sg * (yo - 1.5), zc]) for dx in SHROUD_DX]
            high = [np.array([mx + dx * 0.25, sg * 25.0, zt]) for dx in SHROUD_DX]
            for a, b in zip(low, high):
                rope(m, a, b)
            # ratlines: rungs across the four shrouds every 30 cm
            n = int((zt - zc) / 30)
            for k in range(1, n):
                t = k / n
                pts = [a + (b - a) * t for a, b in zip(low, high)]
                for p0, p1 in zip(pts, pts[1:]):
                    cylinder(m, p0, p1, 0.7, 0.7, 3, R_ROPE, caps=False)
            for dy in (14.0, 24.0):
                rope(m, (mx - 6, sg * dy, zt + 5), (mx + 3, sg * 5.0, zx), 1.2)
            rope(m, (mx - 40, sg * (yo - 1.5), zc), (mx + 3, sg * 5.0, zx + 2), 1.3)  # backstay
    mzx_, mz0, _ = MASTS["mizzen"]
    stays = [
        ((fx, 0, fzt + 2), at(395.0)),  # fore stay to the bowsprit
        ((MASTS["main"][0], 0, tops["main"][0] + 2), (fx - 12, 0, DECK_F + 12)),  # main stay to the foremast foot
        ((MASTS["main"][0] + 3, 0, tops["main"][1]), (fx, 0, fzt + 3)),  # main topmast stay
        ((mzx_, 0, tops["mizzen"][0] + 2), (MASTS["main"][0] - 9, 0, DECK_W + 150)),  # mizzen stay
        ((mzx_ + 3, 0, tops["mizzen"][1]), (MASTS["main"][0], 0, tops["main"][0] + 3)),  # mizzen topmast stay
        (at(450.0), (stem_x(110.0) + 6, 0, 110.0)),  # bobstay
    ]
    for a, b in stays:
        rope(m, a, b, 1.5)
    # ensign staff and ensign at the stern
    rt = rail_z(-430.0) + 5
    sx = tr_x(rt) - 6
    cylinder(m, (sx, 0, rt - 10), (sx - 4, 0, rt + 70), 1.8, 1.4, 5, R_DARK)
    flag(m, (sx - 4, 0, rt + 68), 38.0, 25.0)
    del S


def square_sail(m: Mesh, x: float, z_head: float, z_foot: float, half_head: float, half_foot: float, r) -> None:
    nu, nv = 8, 6
    height = z_head - z_foot
    grid = np.zeros((nv + 1, nu + 1, 3))
    uvs = []
    for j in range(nv + 1):
        t = 1 - j / nv
        row = []
        for i in range(nu + 1):
            s = i / nu
            half = half_foot + (half_head - half_foot) * t
            y = -half + 2 * half * s
            bulge = 0.16 * height * math.sin(math.pi * min(1.0, t * 1.08 + 0.0)) * (0.5 + 0.5 * math.sin(math.pi * s))
            bulge += 0.05 * height * math.sin(math.pi * s) * (1 - t)  # the foot bellies too
            grid[j, i] = (x + bulge, y, z_foot + height * t)
            row.append(region_uv(r, s, t))
        uvs.append(row)
    m.sheet("RCShipSails", grid, uvs, (1, 0, 0))


def spanker(m: Mesh, gaff, boom) -> None:
    (gx0, gz0), (gx1, gz1) = gaff
    (bx0, bz0), (bx1, bz1) = boom
    nu, nv = 7, 6
    grid = np.zeros((nv + 1, nu + 1, 3))
    uvs = []
    for j in range(nv + 1):
        t = 1 - j / nv
        row = []
        for i in range(nu + 1):
            s = i / nu
            top = np.array([gx0 + (gx1 + 6 - gx0) * s * 0.96, gz0 - 5 + (gz1 - gz0) * s * 0.96])
            bot = np.array([bx0 + (bx1 + 20 - bx0) * s * 0.92, bz0 + 6 + (bz1 - bz0) * s])
            x, z = bot + (top - bot) * t
            belly = 16.0 * math.sin(math.pi * t) * math.sin(math.pi * min(1.0, s * 1.1))
            grid[j, i] = (x, 2.0 + belly, z)
            row.append(region_uv(R_SAIL, s, t))
        uvs.append(row)
    m.sheet("RCShipSails", grid, uvs, (0, 1, 0))


def jib(m: Mesh, tack, head, clew) -> None:
    nu, nv = 5, 6
    tack, head, clew = (np.array(q, float) for q in (tack, head, clew))
    grid = np.zeros((nv + 1, nu + 1, 3))
    uvs = []
    for j in range(nv + 1):
        t = 1 - j / nv  # 1 at the head
        row = []
        for i in range(nu + 1):
            s = i / nu  # 0 on the luff (stay), 1 at the leech
            foot = tack + (clew - tack) * s
            p = foot + (head - foot) * t
            p[1] += 14.0 * math.sin(math.pi * s) * math.sin(math.pi * min(1.0, t + 0.15)) * (1 - t * 0.6)
            grid[j, i] = p
            row.append(region_uv(R_JIB, s * (1 - t) + 0.02, t))
        uvs.append(row)
    # make the head a tiny triangle rather than a point, so its last row keeps an area
    grid[0] = grid[0] + np.linspace(0, 1, nu + 1)[:, None] * np.array([-4.0, 0, -6.0])
    m.sheet("RCShipSails", grid, uvs, (0, 1, 0))


def flag(m: Mesh, top, w: float, h: float) -> None:
    nu, nv = 4, 2
    grid = np.zeros((nv + 1, nu + 1, 3))
    uvs = []
    for j in range(nv + 1):
        t = 1 - j / nv
        row = []
        for i in range(nu + 1):
            s = i / nu
            grid[j, i] = (top[0] - w * s, 4.0 * math.sin(math.pi * 1.6 * s) * s, top[2] - h * (1 - t) - 3 * s)
            row.append(region_uv(R_FLAG, s, t))
        uvs.append(row)
    m.sheet("RCShipSails", grid, uvs, (0, 1, 0))


# --- Painting -----------------------------------------------------------------------------------------------------
def px(r, a, b):
    u, v = r[0] + (r[2] - r[0]) * a, r[1] + (r[3] - r[1]) * b
    return round(u * TEX), round((1 - v) * TEX)


def rect(dr, r, a0, b0, a1, b1, fill):
    x0, y0 = px(r, a0, b1); x1, y1 = px(r, a1, b0)
    dr.rectangle([min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1)], fill=fill)


def band_off(x: float) -> float:
    """How far the gun band rises above its midship height: it follows the sheer, more gently than the rail."""
    return 9.0 * ((x + 20.0) / 300.0) ** 2 + 12.0 * smoothstep(-200.0, -430.0, x) + 9.0 * smoothstep(120.0, 330.0, x)


def paint(s_len: float) -> Image.Image:
    img = Image.new("RGB", (TEX, TEX), NAVY)
    dr = ImageDraw.Draw(img)
    xs = STATIONS
    s = [0.0]
    for i in range(1, len(xs)):
        s.append(s[-1] + math.hypot(xs[i] - xs[i - 1], half_at(xs[i], 100) - half_at(xs[i - 1], 100)))
    x_of = lambda si: float(np.interp(si, s, xs))  # noqa: E731
    s_of = lambda x: float(np.interp(x, xs, s))  # noqa: E731
    r = R_SIDE
    x0p, _ = px(r, 0, 0); x1p, _ = px(r, 1, 0)
    _, ytop = px(r, 0, 1); _, ybot = px(r, 0, 0)
    zpix = lambda z: px(r, 0, z / Z_TOP)[1]  # noqa: E731
    for col in range(x0p, x1p):
        si = (col - x0p) / (x1p - x0p) * s_len
        x = x_of(si)
        o = band_off(x)
        segs = [(0, 52, TAR), (52, 54, (40, 30, 22)), (78 + o, 81 + o, GOLD), (81 + o, 109 + o, CREAM), (109 + o, 112 + o, GOLD),
                (rail_z(x) - 12, rail_z(x) - 9, GOLD)]
        for za, zb, c in segs:
            dr.line([col, zpix(zb), col, zpix(za)], fill=c)
    # closed gunport lids in the cream band, and a quieter upper row on the waist and quarterdeck
    sw = (x1p - x0p) / s_len

    def lid(x, zc, size, frame, inner, edge=None):
        sc = s_of(x)
        a = (x0p + sc * sw)
        half_px = size / 2 * sw
        y0, y1 = zpix(zc + size / 2), zpix(zc - size / 2)
        dr.rectangle([a - half_px - 2, y0 - 2, a + half_px + 2, y1 + 2], fill=frame)
        dr.rectangle([a - half_px, y0, a + half_px, y1], fill=inner)
        if edge:
            dr.line([a - half_px, y0 + 3, a + half_px, y0 + 3], fill=edge, width=2)

    for x in LOWER_PORTS:  # the port's dark surround; the raised lid sits on it
        lid(x, LOWER_Z + band_off(x), 18, NAVY_DARK, NAVY_DARK)
    for x in UPPER_PORTS:  # the upper tier: closed navy lids in thin gold frames, between the two wales
        lid(x, UPPER_Z + band_off(x), 13, GOLD, NAVY_DARK)
    for x in (-415.0, -388.0):  # quarter windows, framed whole, clear of the gold line under the rail
        lid(x, 214.0, 14, GOLD, GLASS)
    # plank seams following the band
    arr = np.asarray(img).astype(np.float32)
    for col in range(x0p, x1p, 2):
        x = x_of((col - x0p) / (x1p - x0p) * s_len)
        o = band_off(x)
        for z in np.arange(60.0, 250.0, 9.0):
            y = zpix(z + o)
            if ytop <= y < ybot:
                arr[y:y + 1, col:col + 2] *= 0.74
    img = Image.fromarray(arr.clip(0, 255).astype(np.uint8))
    dr = ImageDraw.Draw(img)
    # inner bulwarks: dark red-brown boards, a darker waterway at the foot; cap: dark wood
    rect(dr, R_INNER, 0, 0, 1, 1, (70, 40, 30))
    rect(dr, R_INNER, 0, 0, 1, 0.12, WOOD_DARK)
    for a in np.arange(0, 1, 0.012):
        x, ya = px(R_INNER, a, 0); _, yb = px(R_INNER, a, 1)
        dr.line([x, ya, x, yb], fill=(56, 32, 24), width=1)
    rect(dr, R_CAP, 0, 0, 1, 1, WOOD_DARK)
    # decks: planks along the length, staggered butts
    rng = np.random.default_rng(7)
    rect(dr, R_DECK, 0, 0, 1, 1, WOOD)
    n_planks = 22
    for j in range(n_planks):
        b0, b1 = j / n_planks, (j + 1) / n_planks
        tone = 0.9 + 0.18 * ((j * 37) % 7) / 6
        rect(dr, R_DECK, 0, b0, 1, b1, tuple(int(c * tone) for c in WOOD))
        xa, ya = px(R_DECK, 0, b0); xb, _ = px(R_DECK, 1, b0)
        dr.line([xa, ya, xb, ya], fill=(44, 29, 19), width=2)
        off = rng.uniform(0, 0.1)
        for a in np.arange(off, 1, 0.1):
            xq, y0 = px(R_DECK, a, b0); _, y1 = px(R_DECK, a, b1)
            dr.line([xq, y0, xq, y1], fill=(52, 35, 23), width=2)
    # transom: navy, the cream band and gold lines, the window gallery, a gold taffrail band
    tr = R_TRANS
    rect(dr, tr, 0, 0, 1, 1, NAVY)
    zt = lambda z: z / Z_TOP  # noqa: E731
    o = band_off(-430.0)
    rect(dr, tr, 0, 0, 1, zt(52), TAR)
    rect(dr, tr, 0, zt(78 + o), 1, zt(112 + o), GOLD)
    rect(dr, tr, 0, zt(81 + o), 1, zt(109 + o), CREAM)
    rect(dr, tr, 0, zt(160), 1, zt(198), CREAM)
    rect(dr, tr, 0, zt(236), 1, zt(242), GOLD)
    for yc in (-52.0, -26.0, 0.0, 26.0, 52.0):
        a0, a1 = 0.5 + (yc - 10) / 160, 0.5 + (yc + 10) / 160
        rect(dr, tr, a0, zt(163), a1, zt(195), GOLD)
        rect(dr, tr, a0 + 0.012, zt(166), a1 - 0.012, zt(192), GLASS)
        xm, y0 = px(tr, 0.5 + yc / 160, zt(166)); _, y1 = px(tr, 0, zt(192))
        dr.line([xm, y0, xm, y1], fill=GOLD, width=3)
        xa, yh = px(tr, a0, zt(179)); xb, _ = px(tr, a1, zt(179))
        dr.line([xa, yh, xb, yh], fill=GOLD, width=3)
    for yc in (-40.0, 40.0):  # stern chase ports, closed
        rect(dr, tr, 0.5 + (yc - 8) / 160, zt(87 + o), 0.5 + (yc + 8) / 160, zt(103 + o), NAVY)
    # bulkheads: navy panels, two cabin doors, gold mouldings
    bk = R_BULK
    rect(dr, bk, 0, 0, 1, 1, NAVY)
    rect(dr, bk, 0, 0.93, 1, 1, GOLD)
    for a in np.arange(0.04, 1, 0.12):
        rect(dr, bk, a, 0.15, a + 0.09, 0.85, (14, 24, 80))
    for a in (0.3, 0.62):
        rect(dr, bk, a, 0, a + 0.08, 0.8, GOLD)
        rect(dr, bk, a + 0.01, 0, a + 0.07, 0.77, (60, 38, 26))
    # hatch grating
    rect(dr, R_HATCH, 0, 0, 1, 1, (30, 20, 13))
    for a in np.arange(0.06, 1, 0.1):
        rect(dr, R_HATCH, a, 0, a + 0.035, 1, (70, 48, 31))
        rect(dr, R_HATCH, 0, a, 1, a + 0.035, (70, 48, 31))
    # sails: warm canvas with cloths, bolt rope, reef points
    for rr in (R_SAIL, R_SAILM, R_JIB):
        rect(dr, rr, 0, 0, 1, 1, CANVAS)
        for a in np.arange(0.0625, 1, 0.0625):
            x, y0 = px(rr, a, 0); _, y1 = px(rr, a, 1)
            dr.line([x, y0, x, y1], fill=(168, 150, 114), width=2)
        x0, y0 = px(rr, 0, 1); x1, y1 = px(rr, 1, 0)
        dr.rectangle([x0, y0, x1, y1], outline=(140, 122, 90), width=5)
    for rr in (R_SAIL, R_SAILM):
        for a in np.arange(0.06, 1, 0.07):
            x, y = px(rr, a, 0.86)
            dr.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(130, 112, 84))
    anchor(dr, R_SAILM)
    # ensign: navy field, a cream canton with a navy anchor's shank, gold fringe
    rect(dr, R_FLAG, 0, 0, 1, 1, NAVY)
    rect(dr, R_FLAG, 0.0, 0.5, 0.45, 1.0, CREAM)
    rect(dr, R_FLAG, 0.0, 0.0, 1.0, 0.06, GOLD)
    rect(dr, R_FLAG, 0.0, 0.94, 1.0, 1.0, GOLD)
    # solids
    rect(dr, R_MAST, 0, 0, 1, 1, SPAR)
    rect(dr, R_YARD, 0, 0, 1, 1, (60, 42, 28))
    rect(dr, R_ROPE, 0, 0, 1, 1, ROPE)
    rect(dr, R_GOLD, 0, 0, 1, 1, GOLD)
    rect(dr, R_NAVY, 0, 0, 1, 1, NAVY)
    rect(dr, R_CREAM, 0, 0, 1, 1, CREAM)
    rect(dr, R_DARK, 0, 0, 1, 1, WOOD_DARK)
    rect(dr, R_TREAD, 0, 0, 1, 1, WOOD)
    rect(dr, R_IRON, 0, 0, 1, 1, IRON)
    rect(dr, R_WALE, 0, 0, 1, 1, WALE_C)
    rect(dr, R_LAMP, 0, 0, 1, 1, LAMP)
    rect(dr, R_NAVYD, 0, 0, 1, 1, NAVY_DARK)
    # raised gunport lid: navy, a dark edge, two gold hinge straps from the top edge's hinges
    rect(dr, R_LID, 0, 0, 1, 1, NAVY_DARK)
    rect(dr, R_LID, 0.1, 0.1, 0.9, 0.9, NAVY)
    for v0 in (0.62, 0.3):
        rect(dr, R_LID, 0.12, v0, 0.78, v0 + 0.09, GOLD)
        rect(dr, R_LID, 0.74, v0 - 0.02, 0.86, v0 + 0.11, GOLD)
    return img


def anchor(dr: ImageDraw.ImageDraw, r) -> None:
    """A plain navy fouled-free anchor in the middle of the main course."""
    cx, cy = px(r, 0.5, 0.52)
    x0, _ = px(r, 0, 0); x1, _ = px(r, 1, 0)
    k = (x1 - x0) / 400.0
    W = lambda v: int(v * k)  # noqa: E731
    col = NAVY
    dr.ellipse([cx - W(26), cy - W(170), cx + W(26), cy - W(118)], outline=col, width=W(13))  # ring
    dr.rectangle([cx - W(11), cy - W(122), cx + W(11), cy + W(120)], fill=col)  # shank
    dr.rectangle([cx - W(80), cy - W(92), cx + W(80), cy - W(70)], fill=col)  # stock
    dr.arc([cx - W(115), cy - W(40), cx + W(115), cy + W(140)], 15, 165, fill=col, width=W(26))  # arms
    for sgn in (-1, 1):  # flukes at the arms' tips
        a = math.radians(90 - sgn * 75)
        tx = cx + W(115) * math.cos(a); ty = cy + W(50) + W(90) * math.sin(a)
        dr.polygon([(tx - sgn * W(6), ty + W(14)), (tx + sgn * W(30), ty - W(62)), (tx - sgn * W(34), ty - W(30))], fill=col)


def shade(img: Image.Image) -> Image.Image:
    a = np.asarray(img).astype(np.float32)
    h, w = a.shape[:2]
    rng = np.random.default_rng(11)
    noise = np.zeros((h, w), np.float32)
    for size, amp in ((6, 0.02), (24, 0.03), (96, 0.04)):
        n = rng.normal(0, 1, (h // size + 2, w // size + 2)).astype(np.float32)
        n = np.asarray(Image.fromarray(n).resize((w + size * 2, h + size * 2), Image.BICUBIC))[:h, :w]
        noise += n * amp
    a *= (1 + noise)[..., None]
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.5))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=Path("Portraits"))
    args = ap.parse_args()
    m = Mesh()
    s_len = build_hull(m)
    build_decks(m)
    build_fittings(m)
    build_hull_detail(m)
    if USE_BOAT_MODEL:
        build_boat_model(m)
    build_rig(m)
    tris = m.write(args.out / "SM_RCShip_Birman.obj", "Royal Claws RCShip Birman (scripts/make_birman_ship.py)")
    img = shade(paint(s_len))
    if USE_BOAT_MODEL:
        pack_boat_model(img)
    img.save(args.out / "T_RCShip_Birman_D.png")
    Image.new("RGB", (256, 256), (128, 128, 255)).save(args.out / "T_RCShip_Birman_N.png")
    Image.new("RGBA", (256, 256), (0, 0, 0, 30)).save(args.out / "T_RCShip_Birman_MS.png")
    v = np.array(m.v)
    print(f"SM_RCShip_Birman.obj: {tris} triangles (hull {len(m.groups['RCShipHull'])}, sails {len(m.groups['RCShipSails'])}), "
          f"bounds {v.min(0).round(1)} .. {v.max(0).round(1)}")


if __name__ == "__main__":
    main()
