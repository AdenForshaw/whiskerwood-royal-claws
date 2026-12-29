"""Lady Persiana's tea clipper with her square sails rebuilt in code (28 Dec, after Maine's sails showed holes).

Seen from behind and from high over the stern, the source model's square sails showed sky: half their cloth faced one way only
(the game culls it from the other side), and the sheets stop short of the yards, leaving slits between the tiers.
Giving the cloth back faces closed the first; patching the slits from the crumpled sheets made stepped walls, so the
square sails are replaced instead, keeping the ship's look:

  - eleven square sails in her pale rose cloth, fore and main from the course up to the royal, mizzen from the
    course to the topgallant, each hung from the front of its yard down to the yard below (the courses hang free
    to where the old ones ended), bellied forward (+X), visible from both sides;
  - the faint gold crescent stays on the fore and main topsails, as on the old sails;
  - the jibs, the spanker and the rest of the fore-and-aft cloth are kept as they were, with back faces added where
    they had none (skipped where the model already has an opposite face within 0.5 cm, so nothing flickers);
  - hull, masts, yards, rigging and figurehead are untouched; the sails stay in their own material group,
    RCShipSails (slot 1).

A face goes only if it is cloth-coloured in the colour map, lies in a square sail's volume and is not a fore-and-aft
sail (thin across the ship and facing sideways). The spars' axes were measured from the model. The script refuses to
write if the bounding box would change (RcShipPass fits the model to the tax ship by it) or a yard would lose faces.

Reads the source model and maps as committed at SOURCE_REV (so it can be run again), writes:
  Portraits/SM_RCShip_Persiana.obj, Portraits/T_RCShip_Persiana_D.png, _N.png, _MS.png
usage: python3 scripts/rebuild_persiana_sails.py [--out Portraits]
"""

from __future__ import annotations

import argparse
import io
import math
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SOURCE_REV = "6d8a4e5"  # the clipper as imported for shipprobe1
REPO = Path(__file__).resolve().parent.parent

# Spars, measured from the source model (cm, Z-up, bow on +X).
MASTS = {"fore": (106.0, 8.0), "main": (-123.0, 8.0), "mizzen": (-308.0, 9.0)}  # x of the axis, radius
YARDS = {  # (x, z of the axis, radius, half span), bottom to top
    "fore": [(114.4, 294.7, 9.5, 131.0), (118.0, 441.5, 9.0, 99.0), (114.7, 523.5, 9.4, 85.0), (108.6, 588.6, 5.2, 65.0)],
    "main": [(-118.1, 295.0, 9.3, 135.0), (-116.1, 459.5, 7.9, 115.0), (-111.4, 555.9, 8.0, 98.0), (-117.7, 623.7, 6.0, 65.0)],
    "mizzen": [(-301.1, 295.1, 9.0, 118.0), (-303.6, 431.7, 9.9, 94.0), (-309.5, 517.4, 5.9, 65.0)],
}
COURSE_FOOT = {"fore": 180.0, "main": 180.0, "mizzen": 215.0}  # z where the old courses ended
CRESTED = {("fore", 1), ("main", 1)}  # (mast, sail index from the course up) carrying the gold crescent

CLOTH = np.array([226.0, 208.0, 203.0])  # the old sails' median colour
GOLD = np.array([240.0, 198.0, 128.0])
SMOOTH = 46  # the old sails' MetallicSmoothness alpha
# Grid per sail (columns across, rows down) and the forward belly as a share of the sail's height.
NU, NV = 8, 6
BELLY = 0.12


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


# --- Which faces are square-sail cloth --------------------------------------------------------------------------
def make_is_cloth(vt: np.ndarray, colour: np.ndarray):
    h, w = colour.shape[:2]

    def is_cloth(face) -> bool:
        uv = vt[np.array(face)[:, 1] - 1]
        pts = np.vstack([uv, uv.mean(0), (uv + uv.mean(0)) / 2])
        c = colour[((1 - np.clip(pts[:, 1], 0, 1)) * (h - 1)).astype(int), (np.clip(pts[:, 0], 0, 1) * (w - 1)).astype(int)]
        return float(np.mean(c.min(1) > 165)) >= 0.5  # the sails are pale rose; spars and rigging are brown

    return is_cloth


def square_mast(c: np.ndarray) -> str | None:
    for mast, (mx, _) in MASTS.items():
        ys = YARDS[mast]
        if (mx - 20 <= c[0] <= mx + 75) and (COURSE_FOOT[mast] - 4 <= c[2] <= ys[-1][1] + 6) \
                and abs(c[1]) <= max(y[3] for y in ys) + 12:
            return mast
    return None


def fore_and_aft(p: np.ndarray) -> bool:
    """A jib or the spanker: thin across the ship and facing sideways."""
    n = np.cross(p[1] - p[0], p[2] - p[0])
    n /= max(np.linalg.norm(n), 1e-9)
    return bool(np.all(np.abs(p[:, 1]) < 14) and abs(n[1]) > 0.5)


# --- New sails --------------------------------------------------------------------------------------------------
class SailMesh:
    def __init__(self) -> None:
        self.v: list[np.ndarray] = []
        self.vt: list[tuple[float, float]] = []
        self.vn: list[np.ndarray] = []
        self.faces: list[list[tuple[int, int, int]]] = []  # 0-based (v, vt, vn) per corner

    def sheet(self, grid: np.ndarray, uvs: list) -> None:
        """grid (rows+1, cols+1, 3), rows from the head down, columns left to right as seen from the front. Two-sided."""
        rows, cols = grid.shape[0] - 1, grid.shape[1] - 1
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
        """Each face's winding must agree with its vertex normals (the game culls by winding)."""
        V = np.array(self.v)
        N = np.array(self.vn)
        for f in self.faces:
            a, b, c = (k[0] for k in f)
            fn = np.cross(V[b] - V[a], V[c] - V[a])
            assert fn @ (N[a] + N[b] + N[c]) > 0, "a sail face is wound against its normal"


def patch_uv(patch, s: float, t: float) -> tuple[float, float]:
    """s across the sail (0..1), t from the foot (0) to the head (1) -> atlas UV inside the patch, 4 px in."""
    x0, y0, n = patch
    return (x0 + 4 + s * (n - 8)) / 1024.0, 1 - (y0 + 4 + (1 - t) * (n - 8)) / 1024.0


def square_sail(m: SailMesh, mast: str, k: int, patch) -> None:
    """Sail k on the mast: 0 is the course (below the lowest yard), k hangs from yard k down to yard k-1."""
    mx, _ = MASTS[mast]
    clear = mx + 11.0  # in front of the mast's widest point
    hx, hz, hr, hh = YARDS[mast][k] if k else YARDS[mast][0]
    head = (max(hx + 0.7 * hr, clear), hz - 0.6 * hr, 0.94 * hh)
    if k:
        fx, fz, fr, fh = YARDS[mast][k - 1]
        foot = (max(fx + 0.8 * fr, clear), fz + 0.5 * fr, 0.94 * fh)
    else:
        foot = (clear + 4.0, COURSE_FOOT[mast], 0.92 * hh)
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
            bulge = BELLY * height * math.sin(math.pi * (t if k else 0.5 + 0.5 * t)) * (0.55 + 0.45 * math.sin(math.pi * s))
            grid[j, i] = (x + bulge, y, z)
            row.append(patch_uv(patch, s, t))
        uvs.append(row)
    m.sheet(grid, uvs)


# --- Canvas ---------------------------------------------------------------------------------------------------
def free_squares(mask: np.ndarray, n: int, count: int) -> list[tuple[int, int, int]]:
    """The first `count` n-pixel squares (on an 8-pixel grid) clear of every mask pixel, scanning row by row."""
    found: list[tuple[int, int, int]] = []
    taken = mask.copy()
    for y in range(8, 1024 - n - 8, 8):
        for x in range(8, 1024 - n - 8, 8):
            if not taken[y:y + n, x:x + n].any():
                found.append((x, y, n))
                taken[y:y + n, x:x + n] = True
                if len(found) == count:
                    return found
    raise SystemExit(f"no room in the colour map for {count} canvas squares of {n} px")


def paint(colour: Image.Image, normal: Image.Image, ms: Image.Image, patch, crest: bool) -> None:
    x0, y0, n = patch
    rng = np.random.default_rng(28 + crest)
    a = np.zeros((n, n, 3))
    for py in range(n):
        for px in range(n):
            s = min(max((px - 4) / (n - 8), 0.0), 1.0)
            t = min(max((py - 4) / (n - 8), 0.0), 1.0)
            seam = 0.965 if abs(s * 7 - round(s * 7)) < 0.035 else 1.0  # cloth panels down the sail
            edge = 0.88 if (py - 4 < 2 or n - 5 - py < 2 or px - 4 < 1 or n - 5 - px < 1) else 1.0  # bolt rope
            c = CLOTH * seam * edge * (0.98 + 0.02 * math.cos(t * 6.0))
            if crest:  # a crescent: a disc less a disc set up and right, softly blended like the old one
                u, v = (s - 0.5) * 2, (t - 0.47) * 2
                ring = math.hypot(u, v) < 0.46 and math.hypot(u - 0.16, v + 0.12) > 0.40
                if ring:
                    c = c * 0.35 + GOLD * 0.65
            a[py, px] = c
    a += rng.normal(0, 2.0, a.shape)
    colour.paste(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)), (x0, y0))
    normal.paste(Image.new("RGB", (n, n), (128, 128, 255)), (x0, y0))
    ms.paste(Image.new("RGBA", (n, n), (0, 0, 0, SMOOTH)), (x0, y0))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", type=Path, default=REPO / "Portraits")
    args = ap.parse_args()

    V, VT, VN, groups = load_obj(git_blob("Portraits/SM_RCShip_Persiana.obj").decode())
    colour = Image.open(io.BytesIO(git_blob("Portraits/T_RCShip_Persiana_D.png"))).convert("RGB")
    normal = Image.open(io.BytesIO(git_blob("Portraits/T_RCShip_Persiana_N.png"))).convert("RGB")
    ms = Image.open(io.BytesIO(git_blob("Portraits/T_RCShip_Persiana_MS.png"))).convert("RGBA")
    is_cloth = make_is_cloth(VT, np.asarray(colour).astype(float))

    kept: dict[str, list] = {}
    removed = 0
    for g, faces in groups.items():
        kept[g] = []
        for f in faces:
            p = V[np.array(f)[:, 0] - 1]
            if square_mast(p.mean(0)) and is_cloth(f) and not fore_and_aft(p):
                removed += 1
            else:
                kept[g].append(f)

    # Checks: same bounding box, every yard still there along its length.
    used = np.unique(np.concatenate([np.array(fs)[:, :, 0].ravel() for fs in kept.values()])) - 1
    lo, hi = V[used].min(0), V[used].max(0)
    assert np.allclose(lo, V.min(0), atol=0.5) and np.allclose(hi, V.max(0), atol=0.5), f"bounds changed: {lo} {hi}"
    P = V[np.concatenate([np.array(fs)[:, :, 0] for fs in kept.values()]) - 1]
    C, plo, phi = P.mean(1), P.min(1), P.max(1)
    for mast, ys in YARDS.items():
        for x, z, r, h in ys:
            near = np.hypot(C[:, 0] - x, C[:, 2] - z) < r + 6
            gaps = [y for y in np.arange(-h * 0.9, h * 0.9, 3) if not np.any(near & (plo[:, 1] <= y) & (phi[:, 1] >= y))]
            assert not gaps, f"{mast} yard at z {z} lost faces at y {gaps[:5]}"

    # Back faces for the kept fore-and-aft cloth in the sails group, where it has none within 0.5 cm.
    sails_kept = np.array(kept["RCShipSails"])
    allf = np.array(kept["RCShipHull"] + kept["RCShipSails"])
    AP = V[allf[:, :, 0] - 1]
    e1, e2 = AP[:, 1] - AP[:, 0], AP[:, 2] - AP[:, 0]
    nrm = np.cross(e1, e2)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1), 1e-9)[:, None]
    n_hull = len(kept["RCShipHull"])

    def has_twin(i: int) -> bool:
        o, d = AP[i].mean(0), -nrm[i]
        pv = np.cross(d, e2)
        det = (e1 * pv).sum(1)
        ok = np.abs(det) > 1e-9
        inv = np.where(ok, 1 / np.where(ok, det, 1), 0)
        tv = o - AP[:, 0]
        u = (tv * pv).sum(1) * inv
        q = np.cross(tv, e1)
        v = (d * q).sum(1) * inv
        t = (e2 * q).sum(1) * inv
        hit = ok & (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1 + 1e-4) & (t > 1e-3) & (t < 0.5) & (nrm @ nrm[i] < -0.3)
        hit[i] = False
        return bool(hit.any())

    backs = []
    for j, f in enumerate(sails_kept):
        if is_cloth(f) and not has_twin(n_hull + j):
            a, b, c = f
            backs.append((a, c, b))  # reversed winding; its normals are negated below

    # Canvas squares, clear of every kept face's UVs.
    mask = Image.new("L", (1024, 1024), 0)
    d = ImageDraw.Draw(mask)
    for fs in kept.values():
        for f in fs:
            uv = VT[np.array(f)[:, 1] - 1]
            d.polygon([(u * 1024, (1 - v) * 1024) for u, v in uv], fill=255, outline=255)
    plain, crest = free_squares(np.asarray(mask.filter(ImageFilter.MaxFilter(5))) > 0, 72, 2)

    sails = SailMesh()
    for mast, ys in YARDS.items():
        for k in range(len(ys)):
            square_sail(sails, mast, k, crest if (mast, k) in CRESTED else plain)
    sails.orient_check()

    # Write: kept vertices renumbered, then the back faces and the new sails appended to RCShipSails.
    vmap, tmap, nmap, negmap = {}, {}, {}, {}
    out_v, out_t, out_n, lines = [], [], [], []

    def corner(a: int, b: int, c: int, neg: bool = False) -> str:
        if a not in vmap:
            vmap[a] = len(out_v) + 1
            out_v.append(V[a - 1])
        if b not in tmap:
            tmap[b] = len(out_t) + 1
            out_t.append(VT[b - 1])
        nm = negmap if neg else nmap
        if c not in nm:
            nm[c] = len(out_n) + 1
            out_n.append(-VN[c - 1] if neg else VN[c - 1])
        return f"{vmap[a]}/{tmap[b]}/{nm[c]}"

    for g in ("RCShipHull", "RCShipSails"):
        lines.append(f"usemtl {g}")
        for f in kept.get(g, []):
            lines.append("f " + " ".join(corner(*q) for q in f))
        if g == "RCShipSails":
            for f in backs:
                lines.append("f " + " ".join(corner(*q, neg=True) for q in f))
            bv, bt, bn = len(out_v), len(out_t), len(out_n)
            out_v += sails.v
            out_t += sails.vt
            out_n += sails.vn
            for f in sails.faces:
                lines.append("f " + " ".join(f"{a + 1 + bv}/{b + 1 + bt}/{c + 1 + bn}" for a, b, c in f))
    text = ["# Royal Claws RCShip Persiana (scripts/convert_model.py from persiana_ship.obj; square sails by "
            "scripts/rebuild_persiana_sails.py)", "o RCShipPersiana"]
    text += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in out_v]
    text += [f"vt {u:.6f} {v:.6f}" for u, v in out_t]
    text += [f"vn {x:.4f} {y:.4f} {z:.4f}" for x, y, z in out_n]
    (args.out / "SM_RCShip_Persiana.obj").write_text("\n".join(text + lines) + "\n")

    paint(colour, normal, ms, plain, False)
    paint(colour, normal, ms, crest, True)
    colour.save(args.out / "T_RCShip_Persiana_D.png")
    normal.save(args.out / "T_RCShip_Persiana_N.png")
    ms.save(args.out / "T_RCShip_Persiana_MS.png")
    tris = sum(len(fs) for fs in kept.values()) + len(backs) + len(sails.faces)
    print(f"SM_RCShip_Persiana.obj: {tris} triangles ({removed} square-sail faces removed, {len(sails.faces)} new, "
          f"{len(backs)} back faces on the jibs and spanker), hull {len(kept['RCShipHull'])}, "
          f"canvas squares {plain} {crest}, bounds {lo.round(1)} .. {hi.round(1)}")


if __name__ == "__main__":
    main()
