"""Baron Maine's merchantman with its sails rebuilt in code, its cargo cleared and its colours deepened (Aden 28 Dec).

The source model's sails were one-sided, crumpled sheets: some patches faced the wrong way (so the game culled them and
the sky showed through), some faces were missing, and the anvil emblems in the middle were folded over. This script
keeps the hull, masts, yards, gaff, boom, crane, cargo and gunports exactly as they are, removes only the sail cloth,
and hangs clean two-sided sails in their place, as scripts/make_birman_ship.py does for Birman's ship:

  - six square sails, each from the front of one yard down to the yard below it, bellied forward (+X), and the
    spanker aft of the mizzen between the gaff and the boom;
  - crimson and cream vertical stripes, no emblem, painted into a square of the colour map that no kept face uses
    (flat normal and matte MetallicSmoothness there too);
  - still in their own material group, RCShipSails (slot 1), so the game's snow and the Claw materials work as before.

A face goes if it lies in a sail's volume and is either cloth-coloured in the colour map, or not part of a mast or yard
(all its corners within a few cm of the spar's axis). The spars' axes were measured from the model. The script refuses
to write if the bounding box would change (RcShipPass fits the model to the tax ship by it) or a yard would lose faces.

Second pass (Aden 28 Dec, build 2: "the red ... looks a little washed out", "the barrels on the deck look mangled"):
  - the game's light lifts the colour map a long way (a mid red with green and blue near 60 came out pink, a mid-brown
    deck near white), so the reds are now a deep blood crimson with almost no green or blue, the cream stripes are
    softer, and the light wood (deck, masts, yards, crane) a weathered dark brown; the soot-black hull is untouched;
  - all the deck cargo is gone (the midships pile and the barrels round the mizzen), the waist gets a clean deck of
    planks, and one low cargo hatch sits midships, both built here in the hull group (slot 0).

Reads the source model and maps as committed at SOURCE_REV (so it can be run again), writes:
  Portraits/SM_RCShip_Maine.obj, Portraits/T_RCShip_Maine_D.png, _N.png, _MS.png
usage: python3 scripts/rebuild_maine_ship.py [--out Portraits]
"""

from __future__ import annotations

import argparse
import io
import math
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SOURCE_REV = "b73db3d"  # the closed-gunport model (Aden 23 Dec)
REPO = Path(__file__).resolve().parent.parent

# Spars, measured from the source model (cm, Z-up, bow on +X).
MASTS = {"fore": (154.8, 9.0), "main": (-100.9, 9.3), "mizzen": (-320.6, 10.0)}  # x of the axis, radius
YARDS = {  # (x, z of the axis, radius, half span), bottom to top
    "fore": [(159.0, 328.3, 9.1, 125.0), (159.7, 480.5, 8.7, 109.0), (154.2, 582.7, 8.4, 72.0)],
    "main": [(-84.7, 333.9, 9.8, 146.0), (-96.1, 515.2, 10.8, 128.0), (-98.4, 634.6, 6.0, 93.0)],
    "mizzen": [(-306.9, 319.3, 7.0, 125.0), (-307.9, 473.9, 9.3, 104.0), (-320.0, 579.0, 9.9, 73.0)],
}
GAFF = ((-318.0, 447.0), (-462.0, 523.5))  # (x, z) ends, the spanker's head spar
BOOM = ((-312.0, 312.5), (-505.0, 317.5))  # its foot spar

# Sail canvas: a square of the 1024 colour map (pixels, x0, y0 from the top-left, size) that no kept face uses.
PATCH = (825, 488, 94)
# In game the colour map comes out roughly 0.9 x value + 52 on the sails (Aden's 28 Dec screenshots: the old crimson
# (172, 58, 70) showed as (207, 104, 112), pink), and brighter still on faces turned to the sun (the deck, 138 -> 236).
CRIMSON = np.array([112.0, 6.0, 12.0])  # shows near (153, 57, 63); was (172, 58, 70)
CREAM = np.array([190.0, 176.0, 154.0])  # shows near (223, 210, 191); was (232, 218, 196), which clipped to white
# Colour-map recolouring (second pass). Red texels (bands, gunport frames) keep their shading but take BLOOD; light
# wood texels (deck, masts, yards, crane) take WOOD. Dark hull and grey iron texels are left alone.
BLOOD = np.array([100.0, 6.0, 10.0])
WOOD = np.array([76.0, 52.0, 34.0])

# Deck cargo (second pass): every hull-group face in these boxes goes, except the masts' own faces.
CARGO_BOXES = [  # (x0, x1, half width, z0, z1)
    (-140.0, 191.5, 110.0, 168.0, 265.0),  # the waist: the midships pile, down to and including the old deck under it
    (-468.0, -385.0, 75.0, 231.0, 280.0),  # the quarterdeck: the barrels round the mizzen
]
# Third pass (Aden 28 Dec, build 3 screenshots): the old fore and quarter decks and the aft end of the waist were lumpy
# source surfaces with scraps on them, so every deck level gets coded planks. Each deck: x range, (x, z) points of its
# height, how far below and above that height an old face may lie and still be taken as deck, and boxes whose faces
# stay (x0, x1, y0, y1): the aft stairs and the cabin bulkhead. The width follows the old deck at each station.
DECKS = {
    "waist": ((-276.0, 192.0), [(-276.0, 175.6), (-140.0, 175.6), (192.0, 179.0)], (5.0, 4.0),
              [(-300.0, -205.0, 56.0, 200.0), (-300.0, -256.0, -200.0, 200.0)]),
    "quarter": ((-472.0, -268.0), [(-472.0, 229.4), (-268.0, 229.4)], (6.0, 3.5), []),
    "fore": ((215.0, 432.0), [(215.0, 208.0), (432.0, 208.0)], (6.0, 4.0),
             [(312.0, 388.0, -38.0, 38.0)]),  # the crane's foot
}
# The pale grey painted round the crane's foot and the mast feet shows as snow in game: those faces take the planks.
FEET = [(312.0, 388.0, -38.0, 38.0, 200.0, 235.0)] + [  # x0, x1, y0, y1, z0, z1
    (mx - mr - 15, mx + mr + 15, -mr - 15, mr + 15, z - 3, z + 15)
    for (mx, mr), z in ((MASTS["fore"], 179.0), (MASTS["main"], 175.0), (MASTS["mizzen"], 229.4))]
DECK_MIN = {"waist": 116.0}  # the waist runs full width under the aft stairs, where the source model left only a strip
DECK_TUCK = 2.0  # cm the planks run on under the bulwarks beyond the old deck's edge
STRIP = 20.75  # cm of deck per strip of planks
# The source model's main mast stops 7 cm above the waist (its foot sat in the cargo pile): a wooden step carries it to the deck.
MAST_STEP = (-100.6, 0.6, 12.5, 188.0)  # x, y, radius, top
HATCH = (30.0, 45.0, 36.0, 10.0)  # centre x, half length, half width, height above the waist deck
STRIPES = 9  # crimson at both edges
# Grid per sail (columns across, rows down) and the forward belly as a share of the sail's height.
NU, NV = 8, 6
BELLY = 0.15


def git_blob(path: str) -> bytes:
    return subprocess.run(["git", "show", f"{SOURCE_REV}:{path}"], cwd=REPO, check=True, capture_output=True).stdout


def load_obj(text: str):
    v, vt, vn, groups, cur = [], [], [], {}, None
    for line in text.splitlines():
        if line.startswith("v "):
            v.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("vt "):
            vt.append([float(x) for x in line.split()[1:3]])
        elif line.startswith("vn "):
            vn.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("usemtl"):
            cur = line.split()[1]
            groups.setdefault(cur, [])
        elif line.startswith("f "):
            p = [[int(a) for a in q.split("/")] for q in line.split()[1:]]
            for k in range(1, len(p) - 1):
                groups[cur].append([p[0], p[k], p[k + 1]])
    return np.array(v), np.array(vt), np.array(vn), groups


# --- Which faces are sail cloth ---------------------------------------------------------------------------------
def make_is_cloth(vt: np.ndarray, colour: np.ndarray):
    h, w = colour.shape[:2]

    def is_cloth(face) -> bool:
        uv = vt[np.array(face)[:, 1] - 1]
        pts = np.vstack([uv, uv.mean(0), (uv + uv.mean(0)) / 2])
        c = colour[((1 - np.clip(pts[:, 1], 0, 1)) * (h - 1)).astype(int), (np.clip(pts[:, 0], 0, 1) * (w - 1)).astype(int)]
        r, g, b = c[:, 0], c[:, 1], c[:, 2]
        red = (r - g > 38) & (b >= g - 6)
        white = (c.min(1) > 170) & (r - b < 45)
        return float(np.mean(red | white)) >= 0.5

    return is_cloth


def seg_dist(p: np.ndarray, a, b) -> np.ndarray:
    a, b = np.array(a), np.array(b)
    q = p[:, [0, 2]]
    t = np.clip(((q - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
    return np.linalg.norm(q - (a + t[:, None] * (b - a)), axis=1)


def on_square_spar(p: np.ndarray, mast: str, pad: float = 5.0) -> bool:
    mx, mr = MASTS[mast]
    if np.all(np.hypot(p[:, 0] - mx, p[:, 1]) <= mr + pad):
        return True
    return any(np.all((np.hypot(p[:, 0] - x, p[:, 2] - z) <= r + pad) & (np.abs(p[:, 1]) <= h + 8)) for x, z, r, h in YARDS[mast])


def in_square_volume(c: np.ndarray, mast: str) -> bool:
    mx, mr = MASTS[mast]
    ys = YARDS[mast]
    return (mx - mr - 4 <= c[0] <= max(y[0] for y in ys) + 70) and (ys[0][1] - 4 <= c[2] <= ys[-1][1] + 4) \
        and abs(c[1]) <= max(y[3] for y in ys) + 10


def in_spanker_volume(c: np.ndarray) -> bool:
    x, y, z = c
    if abs(y) > 35 or not -505 <= x <= -330:
        return False
    top = 457 + (516 - 457) * (x + 337) / (-448 + 337) if x > -448 else 516 - (516 - 319) * (x + 448) / (-499 + 448)
    return 300 <= z <= top + 6


def on_spanker_spar(p: np.ndarray) -> bool:
    return bool(np.all(seg_dist(p, *GAFF) <= 13) or np.all(seg_dist(p, *BOOM) <= 13)
                or np.all(np.hypot(p[:, 0] - MASTS["mizzen"][0], p[:, 1]) <= 15))


# --- New sails --------------------------------------------------------------------------------------------------
def patch_uv(s: float, t: float) -> tuple[float, float]:
    """s across the sail (0..1), t from the foot (0) to the head (1) -> atlas UV inside PATCH, 4 px in from its edge."""
    x0, y0, n = PATCH
    px = x0 + 4 + s * (n - 8)
    py = y0 + 4 + (1 - t) * (n - 8)
    return px / 1024.0, 1 - py / 1024.0


class SailMesh:
    def __init__(self) -> None:
        self.v: list[np.ndarray] = []
        self.vt: list[tuple[float, float]] = []
        self.vn: list[np.ndarray] = []
        self.faces: list[list[tuple[int, int, int]]] = []  # 0-based (v, vt, vn) per corner

    def sheet(self, grid: np.ndarray, uvs: list) -> None:
        """grid (rows+1, cols+1, 3), rows from the head down, columns left to right as seen from the front. Two-sided."""
        rows, cols = grid.shape[0] - 1, grid.shape[1] - 1
        # smooth normals from the grid's partial derivatives
        du = np.gradient(grid, axis=1)
        dv = np.gradient(grid, axis=0)
        n = np.cross(dv, du)
        n /= np.linalg.norm(n, axis=2, keepdims=True)
        for side in (1, -1):
            off = len(self.v)
            for j in range(rows + 1):
                for i in range(cols + 1):
                    self.v.append(grid[j, i])
                    self.vt.append(uvs[j][i])
                    self.vn.append(n[j, i] * side)
            idx = lambda j, i: off + j * (cols + 1) + i  # noqa: E731
            for j in range(rows):
                for i in range(cols):
                    a, b, c, d = idx(j, i), idx(j, i + 1), idx(j + 1, i + 1), idx(j + 1, i)
                    tris = [(a, d, c), (a, c, b)] if side == 1 else [(a, c, d), (a, b, c)]
                    for t in tris:
                        self.faces.append([(k, k, k) for k in t])

    def orient_check(self) -> None:
        """Each front face's winding must agree with its vertex normals (the game culls by winding)."""
        V = np.array(self.v)
        N = np.array(self.vn)
        for f in self.faces:
            a, b, c = (k[0] for k in f)
            fn = np.cross(V[b] - V[a], V[c] - V[a])
            assert fn @ (N[a] + N[b] + N[c]) > 0, "a sail face is wound against its normal"


def square_sail(m: SailMesh, mast: str, lower: int) -> None:
    foot_yard, head_yard = YARDS[mast][lower], YARDS[mast][lower + 1]
    mx, _ = MASTS[mast]
    clear = mx + 11.0  # in front of the mast's widest point
    hx, hz, hr, hh = head_yard
    fx, fz, fr, fh = foot_yard
    head = (max(hx + 0.7 * hr, clear), hz - 0.6 * hr, 0.94 * hh)
    foot = (max(fx + 0.8 * fr, clear), fz + 0.5 * fr, 0.94 * fh)
    height = head[1] - foot[1]
    grid = np.zeros((NV + 1, NU + 1, 3))
    uvs = []
    for j in range(NV + 1):
        t = 1 - j / NV  # 1 at the head
        row = []
        for i in range(NU + 1):
            s = i / NU
            x = foot[0] + (head[0] - foot[0]) * t
            z = foot[1] + height * t
            half = foot[2] + (head[2] - foot[2]) * t
            y = -half + 2 * half * s
            bulge = BELLY * height * math.sin(math.pi * t) * (0.55 + 0.45 * math.sin(math.pi * s))
            grid[j, i] = (x + bulge, y, z)
            row.append(patch_uv(s, t))
        uvs.append(row)
    m.sheet(grid, uvs)


def spanker(m: SailMesh) -> None:
    def gaff_z(x: float) -> float:
        (x0, z0), (x1, z1) = GAFF
        return z0 + (x - x0) * (z1 - z0) / (x1 - x0)

    def boom_z(x: float) -> float:
        (x0, z0), (x1, z1) = BOOM
        return z0 + (x - x0) * (z1 - z0) / (x1 - x0)

    luff_x, peak_x, clew_x = -334.0, -445.0, -494.0
    tack = np.array([luff_x, boom_z(luff_x) + 6])
    throat = np.array([luff_x, gaff_z(luff_x) - 6])
    peak = np.array([peak_x, gaff_z(peak_x) - 6])
    clew = np.array([clew_x, boom_z(clew_x) + 6])
    grid = np.zeros((NV + 1, NU + 1, 3))
    uvs = []
    for j in range(NV + 1):
        t = 1 - j / NV  # 1 along the head (gaff)
        row = []
        for i in range(NU + 1):
            s = i / NU  # 0 at the luff (mast), 1 at the leech
            top = throat + (peak - throat) * s
            bot = tack + (clew - tack) * s
            x, z = bot + (top - bot) * t
            belly = 0.10 * 120 * math.sin(math.pi * t) * math.sin(math.pi * min(1.0, s * 1.1))
            grid[j, i] = (x, -2.0 + belly, z)  # columns run aft, so the front faces +Y, the side it bellies to
            row.append(patch_uv(s, t))
        uvs.append(row)
    m.sheet(grid, uvs)


# --- Canvas ---------------------------------------------------------------------------------------------------
def paint(colour: Image.Image, normal: Image.Image, ms: Image.Image) -> None:
    x0, y0, n = PATCH
    rng = np.random.default_rng(28)
    a = np.zeros((n, n, 3))
    for py in range(n):
        for px in range(n):
            s = min(max((px - 4) / (n - 8), 0.0), 0.9999)
            k = int(s * STRIPES)
            c = CRIMSON if k % 2 == 0 else CREAM
            frac = s * STRIPES - k
            shade = 1.0 - 0.05 * (abs(frac - 0.5) < 0.04)  # a faint seam down the middle of each cloth
            t = min(max((py - 4) / (n - 8), 0.0), 1.0)
            edge = 0.86 if (py - 4 < 2 or n - 5 - py < 2 or px - 4 < 1 or n - 5 - px < 1) else 1.0  # bolt rope
            a[py, px] = c * shade * edge * (0.97 + 0.03 * math.cos(t * 7.0))
    a += rng.normal(0, 2.2, a.shape)
    colour.paste(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)), (x0, y0))
    normal.paste(Image.new("RGB", (n, n), (128, 128, 255)), (x0, y0))
    ms.paste(Image.new("RGBA", (n, n), (0, 0, 0, 14)), (x0, y0))


# --- Second pass: cargo, deck, hatch, colours -------------------------------------------------------------------
def is_cargo(p: np.ndarray) -> bool:
    c = p.mean(0)
    # Scraps of the pile left standing against the waist's bulwarks (Aden's build 3 screenshot: dark spikes by the rail):
    # any face there that is neither the bulwark's inner wall nor lying flat.
    if -140.0 <= c[0] <= 192.0 and 100.0 <= abs(c[1]) <= 116.0 and 174.0 <= c[2] <= 226.0:
        n = np.cross(p[1] - p[0], p[2] - p[0])
        n = n / max(np.linalg.norm(n), 1e-9)
        if n[1] * np.sign(c[1]) > -0.6 and abs(n[2]) < 0.9:
            return True
    for x0, x1, hw, z0, z1 in CARGO_BOXES:
        if x0 <= c[0] <= x1 and abs(c[1]) <= hw and z0 <= c[2] <= z1:
            return not any(np.all(np.hypot(p[:, 0] - mx, p[:, 1]) <= mr + 6) for mx, mr in MASTS.values())
    return False


def deck_z(x: float, deck: str = "waist") -> float:
    xs, zs = zip(*DECKS[deck][1])
    return float(np.interp(x, xs, zs))


def deck_widths(V: np.ndarray, faces: list) -> dict[str, tuple[np.ndarray, np.ndarray]]:
    """Half width of each old deck at stations STRIP apart: the widest old deck face in each slice, then the narrower
    of each pair of neighbours so a strip never runs out past the hull where it curves in."""
    P = V[np.array(faces)[:, :, 0] - 1]
    C = P.mean(1)
    n = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    up = n[:, 2] > 0.8 * np.linalg.norm(n, axis=1)
    out = {}
    for name, ((x0, x1), _, (below, above), _) in DECKS.items():
        z = np.array([deck_z(c, name) for c in C[:, 0]])
        flat = up & np.all(np.abs(P[:, :, 2] - z[:, None]) <= np.array([below, above]).max(), axis=1)
        flat &= (P[:, :, 2].min(1) >= z - below) & (P[:, :, 2].max(1) <= z + above)
        k = max(1, round((x1 - x0) / STRIP))
        edges = np.linspace(x0, x1, k + 1)
        w = np.full(k, np.nan)
        for i in range(k):
            m = flat & (C[:, 0] >= edges[i] - 4) & (C[:, 0] < edges[i + 1] + 4)
            if m.any():
                w[i] = np.abs(P[m][:, :, 1]).max()
        good = ~np.isnan(w)
        assert good.sum() >= 2, f"{name}: no old deck found"
        w = np.interp(np.arange(k), np.where(good)[0], w[good])
        w = np.maximum(w, DECK_MIN.get(name, 0.0))
        st = np.concatenate([[w[0]], np.minimum(w[:-1], w[1:]), [w[-1]]]) + DECK_TUCK
        out[name] = (edges, st)
    return out


def is_old_deck(p: np.ndarray, widths) -> bool:
    c = p.mean(0)
    for name, ((x0, x1), _, (below, above), keep) in DECKS.items():
        if not x0 <= c[0] <= x1:
            continue
        if any(a <= c[0] <= b and lo <= c[1] <= hi for a, b, lo, hi in keep):
            return False
        if any(np.all(np.hypot(p[:, 0] - mx, p[:, 1]) <= mr + 2) for mx, mr in MASTS.values()):
            return False
        z = np.array([deck_z(x, name) for x in p[:, 0]])
        edges, st = widths[name]
        if abs(c[1]) <= np.interp(c[0], edges, st) + 1 and np.all((p[:, 2] >= z - below) & (p[:, 2] <= z + above)):
            return True
    return False


class Props:
    """Deck and hatch, one-sided (seen from above and outside only), with flat face normals."""

    def __init__(self) -> None:
        self.v: list[np.ndarray] = []
        self.vt: list[tuple[float, float]] = []
        self.vn: list[np.ndarray] = []
        self.faces: list[list[tuple[int, int, int]]] = []

    def quad(self, pts, uvs, out: np.ndarray) -> None:
        """Four corners in order round the quad; out is the side it faces (the winding is chosen to match)."""
        pts = [np.array(q, float) for q in pts]
        n = np.cross(pts[1] - pts[0], pts[3] - pts[0])
        if n @ out < 0:
            pts, uvs = pts[::-1], uvs[::-1]
            n = -n
        n /= np.linalg.norm(n)
        o = len(self.v)
        self.v += pts
        self.vt += list(uvs)
        self.vn += [n] * 4
        self.faces += [[(o + k, o + k, o + k) for k in t] for t in ((0, 1, 2), (0, 2, 3))]


def uv_in(patch, s: float, t: float) -> tuple[float, float]:
    x0, y0, n = patch
    return (x0 + 2 + s * (n - 4)) / 1024.0, 1 - (y0 + 2 + (1 - t) * (n - 4)) / 1024.0


def build_props(m: Props, deck_patch, hatch_patch, widths) -> None:
    span = 118.0  # planks keep one width on every deck: t runs across a fixed beam
    for name in DECKS:
        edges, st = widths[name]
        for i in range(len(edges) - 1):  # strips along the ship, each the patch once, following the deck's sheer
            a, b = edges[i], edges[i + 1]
            za, zb = deck_z(a, name), deck_z(b, name)
            wa, wb = st[i], st[i + 1]
            t = lambda y: (y + span) / (2 * span)
            m.quad([(a, -wa, za), (b, -wb, zb), (b, wb, zb), (a, wa, za)],
                   [uv_in(deck_patch, 0, t(-wa)), uv_in(deck_patch, 1, t(-wb)), uv_in(deck_patch, 1, t(wb)), uv_in(deck_patch, 0, t(wa))],
                   np.array([0, 0, 1.0]))
    sx, sy, sr, stop = MAST_STEP
    sbot = deck_z(sx) - 1.0
    for k in range(8):
        a0, a1 = 2 * np.pi * k / 8, 2 * np.pi * (k + 1) / 8
        p0 = (sx + sr * np.cos(a0), sy + sr * np.sin(a0))
        p1 = (sx + sr * np.cos(a1), sy + sr * np.sin(a1))
        mid = (a0 + a1) / 2
        m.quad([(p0[0], p0[1], sbot), (p1[0], p1[1], sbot), (p1[0], p1[1], stop), (p0[0], p0[1], stop)],
               [uv_in(hatch_patch, 0.1 * k, 0.02), uv_in(hatch_patch, 0.1 * k + 0.1, 0.02), uv_in(hatch_patch, 0.1 * k + 0.1, 0.1),
                uv_in(hatch_patch, 0.1 * k, 0.1)], np.array([np.cos(mid), np.sin(mid), 0.0]))
    cx, hl, hwid, h = HATCH
    lo_z = min(deck_z(cx - hl), deck_z(cx + hl)) - 1.0  # sunk 1 cm into the deck so no gap shows
    top = max(deck_z(cx - hl), deck_z(cx + hl)) + h
    xa, xb, ya, yb = cx - hl, cx + hl, -hwid, hwid
    m.quad([(xa, ya, top), (xb, ya, top), (xb, yb, top), (xa, yb, top)],
           [uv_in(hatch_patch, 0, 0), uv_in(hatch_patch, 1, 0), uv_in(hatch_patch, 1, 1), uv_in(hatch_patch, 0, 1)], np.array([0, 0, 1.0]))
    rim = [uv_in(hatch_patch, 0, 0), uv_in(hatch_patch, 1, 0), uv_in(hatch_patch, 1, 0.08), uv_in(hatch_patch, 0, 0.08)]
    for (pa, pb), out in ((((xa, ya), (xb, ya)), (0, -1, 0)), (((xb, ya), (xb, yb)), (1, 0, 0)),
                          (((xb, yb), (xa, yb)), (0, 1, 0)), (((xa, yb), (xa, ya)), (-1, 0, 0))):
        m.quad([(pa[0], pa[1], lo_z), (pb[0], pb[1], lo_z), (pb[0], pb[1], top), (pa[0], pa[1], top)], rim, np.array(out, float))


def free_squares(mask: np.ndarray, sizes: list[int]) -> list[tuple[int, int, int]]:
    found = []
    taken = mask.copy()
    for n in sizes:
        for y in range(8, 1024 - n - 8, 8):
            hit = next((x for x in range(8, 1024 - n - 8, 8) if not taken[y:y + n, x:x + n].any()), None)
            if hit is not None:
                found.append((hit, y, n))
                taken[y:y + n, hit:hit + n] = True
                break
        else:
            raise SystemExit(f"no room in the colour map for a {n} px square")
    return found


def recolour(colour: Image.Image) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    """Reds to BLOOD and light wood to WOOD, keeping each texel's shading relative to its group. Returns the old and
    new medians of the two groups."""
    a = np.asarray(colour).astype(float)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    lum = 0.3 * r + 0.59 * g + 0.11 * b
    red = (r - g > 40) & (b > g - 4)  # the painted reds lean to magenta; reddish wood has less blue than green
    wood = ~red & (r > 95) & (r - b > 12) & (r - b < 90) & (g >= b - 4) & (r >= g)
    x0, y0, n = PATCH
    red[y0:y0 + n, x0:x0 + n] = False
    wood[y0:y0 + n, x0:x0 + n] = False
    old_red, old_wood = np.median(a[red], 0), np.median(a[wood], 0)
    for m, target, k in ((red, BLOOD, 0.8), (wood, WOOD, 0.6)):
        rel = lum[m] / np.median(lum[m])
        a[m] = target * (1 + k * (rel - 1))[:, None]
    colour.paste(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)))
    return old_red, np.median(a[red], 0), old_wood, np.median(a[wood], 0)


def paint_props(colour: Image.Image, normal: Image.Image, ms: Image.Image, deck_patch, hatch_patch) -> None:
    rng = np.random.default_rng(29)
    x0, y0, n = deck_patch  # planks along the ship (s across the patch is along x), 12 across the beam
    a = np.zeros((n, n, 3))
    for py in range(n):
        t = py / n
        plank = int(t * 12)
        tone = 0.92 + 0.16 * ((plank * 37) % 7) / 6
        for px in range(n):
            seam = 0.7 if (t * 12 - plank) < 0.06 else 1.0
            butt = 0.8 if ((px + plank * 23) % 48) < 1 else 1.0
            a[py, px] = WOOD * tone * seam * butt
    a *= (1 + rng.normal(0, 0.03, (n, n)))[..., None]
    colour.paste(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)), (x0, y0))
    x0, y0, n = hatch_patch  # a dark coaming round a grating
    a = np.zeros((n, n, 3))
    for py in range(n):
        for px in range(n):
            edge = min(px, py, n - 1 - px, n - 1 - py) < n * 0.14
            grid = (px % 8 < 2) or (py % 8 < 2)
            a[py, px] = WOOD * (0.62 if edge else (0.75 if grid else 0.32))
    colour.paste(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)), (x0, y0))
    for x0, y0, n in (deck_patch, hatch_patch):
        normal.paste(Image.new("RGB", (n, n), (128, 128, 255)), (x0, y0))
        ms.paste(Image.new("RGBA", (n, n), (0, 0, 0, 14)), (x0, y0))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=REPO / "Portraits")
    args = ap.parse_args()

    V, VT, VN, groups = load_obj(git_blob("Portraits/SM_RCShip_Maine.obj").decode())
    colour = Image.open(io.BytesIO(git_blob("Portraits/T_RCShip_Maine_D.png"))).convert("RGB")
    normal = Image.open(io.BytesIO(git_blob("Portraits/T_RCShip_Maine_N.png"))).convert("RGB")
    ms = Image.open(io.BytesIO(git_blob("Portraits/T_RCShip_Maine_MS.png"))).convert("RGBA")
    is_cloth = make_is_cloth(VT, np.asarray(colour).astype(float))

    widths = deck_widths(V, groups["RCShipHull"])
    kept: dict[str, list] = {}
    removed = cleared = 0
    for g, faces in groups.items():
        kept[g] = []
        for f in faces:
            p = V[np.array(f)[:, 0] - 1]
            c = p.mean(0)
            hit = [mm for mm in MASTS if in_square_volume(c, mm)]
            if hit:
                gone = is_cloth(f) or not on_square_spar(p, hit[0])
            elif in_spanker_volume(c):
                gone = is_cloth(f) or not on_spanker_spar(p)
            else:
                gone = False
            cargo = g == "RCShipHull" and not gone and (is_cargo(p) or is_old_deck(p, widths))
            if cargo:
                cleared += 1
            elif gone:
                removed += 1
            else:
                kept[g].append(f)

    # Checks: same bounding box, every yard and mast still there along its length.
    used = np.unique(np.concatenate([np.array(fs)[:, :, 0].ravel() for fs in kept.values()])) - 1
    lo, hi = V[used].min(0), V[used].max(0)
    assert np.allclose(lo, V.min(0), atol=0.5) and np.allclose(hi, V.max(0), atol=0.5), f"bounds changed: {lo} {hi}"
    P = V[np.concatenate([np.array(fs)[:, :, 0] for fs in kept.values()]) - 1]
    C, plo, phi = P.mean(1), P.min(1), P.max(1)
    for mast, ys in YARDS.items():
        for x, z, r, h in ys:
            near = np.hypot(C[:, 0] - x, C[:, 2] - z) < r + 4
            gaps = [y for y in np.arange(-h * 0.95, h * 0.95, 3) if not np.any(near & (plo[:, 1] <= y) & (phi[:, 1] >= y))]
            assert not gaps, f"{mast} yard at z {z} lost faces at y {gaps[:5]}"

    # The canvas square must be free of every kept face's UVs.
    mask = Image.new("L", (1024, 1024), 0)
    d = ImageDraw.Draw(mask)
    for fs in kept.values():
        for f in fs:
            uv = VT[np.array(f)[:, 1] - 1]
            d.polygon([(u * 1024, (1 - v) * 1024) for u, v in uv], fill=255, outline=255)
    x0, y0, n = PATCH
    taken = np.asarray(mask.filter(ImageFilter.MaxFilter(5))) > 0
    assert not taken[y0:y0 + n, x0:x0 + n].any(), "canvas square is in use"
    taken = taken.copy()
    taken[y0:y0 + n, x0:x0 + n] = True
    deck_patch, hatch_patch = free_squares(taken, [96, 48])
    props = Props()
    build_props(props, deck_patch, hatch_patch, widths)

    # Snow-grey feet: point those faces' UVs at the plank patch.
    d0 = np.asarray(colour).astype(float)
    feet = 0
    for i, f in enumerate(kept["RCShipHull"]):
        c = V[np.array(f)[:, 0] - 1].mean(0)
        if not any(a <= c[0] <= b and lo <= c[1] <= hi and z0 <= c[2] <= z1 for a, b, lo, hi, z0, z1 in FEET):
            continue
        uv = VT[np.array(f)[:, 1] - 1]
        r, g, b = d0[np.clip(((1 - uv[:, 1]) * 1024).astype(int), 0, 1023), np.clip((uv[:, 0] * 1024).astype(int), 0, 1023)].mean(0)
        if b >= g - 12 and r - b < 45:
            base = len(VT)
            VT = np.vstack([VT, [uv_in(deck_patch, 0.3 + 0.2 * k, 0.5) for k in range(3)]])
            kept["RCShipHull"][i] = [(a, base + 1 + k, nn) for k, (a, _, nn) in enumerate(f)]
            feet += 1

    sails = SailMesh()
    for mast in YARDS:
        square_sail(sails, mast, 0)
        square_sail(sails, mast, 1)
    spanker(sails)
    sails.orient_check()

    # Write: kept vertices renumbered, then the new sails appended to RCShipSails.
    vmap, tmap, nmap = {}, {}, {}
    out_v, out_t, out_n, lines = [], [], [], []
    for g in ("RCShipHull", "RCShipSails"):
        lines.append(f"usemtl {g}")
        for f in kept.get(g, []):
            corner = []
            for a, b, c in f:
                if a not in vmap:
                    vmap[a] = len(out_v) + 1
                    out_v.append(V[a - 1])
                if b not in tmap:
                    tmap[b] = len(out_t) + 1
                    out_t.append(VT[b - 1])
                if c not in nmap:
                    nmap[c] = len(out_n) + 1
                    out_n.append(VN[c - 1])
                corner.append(f"{vmap[a]}/{tmap[b]}/{nmap[c]}")
            lines.append("f " + " ".join(corner))
        extra = {"RCShipHull": props, "RCShipSails": sails}[g]
        bv, bt, bn = len(out_v), len(out_t), len(out_n)
        out_v += extra.v
        out_t += extra.vt
        out_n += extra.vn
        for f in extra.faces:
            lines.append("f " + " ".join(f"{a + 1 + bv}/{b + 1 + bt}/{c + 1 + bn}" for a, b, c in f))
    text = ["# Royal Claws RCShip Maine (scripts/convert_model.py from maine_ship2.obj; sails, deck and colours by scripts/rebuild_maine_ship.py)",
            "o RCShipMaine"]
    text += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in out_v]
    text += [f"vt {u:.6f} {v:.6f}" for u, v in out_t]
    text += [f"vn {x:.4f} {y:.4f} {z:.4f}" for x, y, z in out_n]
    (args.out / "SM_RCShip_Maine.obj").write_text("\n".join(text + lines) + "\n")

    old_red, new_red, old_wood, new_wood = recolour(colour)
    paint(colour, normal, ms)
    paint_props(colour, normal, ms, deck_patch, hatch_patch)
    colour.save(args.out / "T_RCShip_Maine_D.png")
    normal.save(args.out / "T_RCShip_Maine_N.png")
    ms.save(args.out / "T_RCShip_Maine_MS.png")
    tris = sum(len(fs) for fs in kept.values()) + len(sails.faces) + len(props.faces)
    print(f"colour map: reds {old_red.round()} -> {new_red.round()}, light wood {old_wood.round()} -> {new_wood.round()}; "
          f"deck patch {deck_patch}, hatch patch {hatch_patch}")
    print(f"SM_RCShip_Maine.obj: {tris} triangles ({removed} sail faces removed, {len(sails.faces)} new; {cleared} cargo faces "
          f"removed, {len(props.faces)} deck and hatch faces new, {feet} snow-grey feet repainted), "
          f"hull {len(kept['RCShipHull']) + len(props.faces)}, sails group {len(kept['RCShipSails']) + len(sails.faces)}, bounds {lo.round(1)} .. {hi.round(1)}")


if __name__ == "__main__":
    main()
