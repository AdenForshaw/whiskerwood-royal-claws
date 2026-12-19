"""Ambient occlusion and lamp spots for the tavern models (tavern18), called by convert_meshy_model.py.

Aden (19 Dec) found Persiana's Wine Salon flat in the game: Meshy's base colour has no shading of its own, and the game
lights a building with one sun and a flat sky. So --shade bakes ambient occlusion into the base colour, from the model as
it stands on its base (a ground plane at z = 0 counts too), and adds a little contrast. Glow is not painted in: the base
colour is lit like any other surface, so painted glow would shine at noon too.

--lights finds the model's lamps instead: texels whose base colour is a warm window glow (Meshy paints the lit windows
and lanterns that way), grouped into lamps by position, plus one at the door. The commandlet moves the eatery's own point
lights (they keep the eatery's night switching) to the first five of these spots. The file is in the game's axes (Y is
negated by Unreal's OBJ import): one line per lamp, "X Y Z label", in cm in the building's own space.

Needs trimesh with embreex, which has wheels for Python 3.12:
  uv run --python 3.12 --with pillow --with numpy --with trimesh --with embreex python3 scripts/convert_meshy_model.py ...
"""

from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

AO_RES = 512  # texels across the AO bake (it is smooth, so it is baked small and scaled up)
AO_RAYS = 24
AO_REACH = 70.0  # cm: hits further away than this do not shade
AO_STRENGTH = 0.55  # share of the light a fully occluded texel loses
CONTRAST = 1.12
SATURATION = 1.06
LAMP_CELL = 8.0  # cm: glowing texels closer than about this are one lamp
MAX_LAMPS = 5


def _load(obj: Path) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    v: list[list[float]] = []
    vt: list[list[float]] = []
    fv: list[list[int]] = []
    ft: list[list[int]] = []
    for line in obj.read_text(encoding="utf-8").splitlines():
        p = line.split()
        if not p:
            continue
        if p[0] == "v":
            v.append([float(x) for x in p[1:4]])
        elif p[0] == "vt":
            vt.append([float(x) for x in p[1:3]])
        elif p[0] == "f":
            c = [q.split("/") for q in p[1:]]
            for i in range(1, len(c) - 1):
                fv.append([int(c[0][0]) - 1, int(c[i][0]) - 1, int(c[i + 1][0]) - 1])
                ft.append([int(c[0][1]) - 1, int(c[i][1]) - 1, int(c[i + 1][1]) - 1])
    return np.array(v), np.array(vt), np.array(fv), np.array(ft)


def _samples(v: np.ndarray, vt: np.ndarray, fv: np.ndarray, ft: np.ndarray, res: int):
    """Every texel centre of a res x res UV grid that a triangle covers: its pixel, 3D point and face normal."""
    tri = v[fv]
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12
    uv = vt[ft] * res
    uv[..., 1] = res - uv[..., 1]
    pix, pts, nrm = [], [], []
    for i in range(len(fv)):
        a, b, c = uv[i]
        x0, x1 = int(max(min(a[0], b[0], c[0]), 0)), int(min(max(a[0], b[0], c[0]), res - 1))
        y0, y1 = int(max(min(a[1], b[1], c[1]), 0)), int(min(max(a[1], b[1], c[1]), res - 1))
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-12:
            continue
        w0 = ((b[1] - c[1]) * (gx - c[0]) + (c[0] - b[0]) * (gy - c[1])) / den
        w1 = ((c[1] - a[1]) * (gx - c[0]) + (a[0] - c[0]) * (gy - c[1])) / den
        w2 = 1 - w0 - w1
        m = (w0 >= -0.02) & (w1 >= -0.02) & (w2 >= -0.02)
        if not m.any():
            continue
        w = np.stack([w0[m], w1[m], w2[m]], 1)
        pix.append(np.stack([gx[m].astype(int), gy[m].astype(int)], 1))
        pts.append(w @ tri[i])
        nrm.append(np.repeat(n[i][None], len(w), 0))
    return np.concatenate(pix), np.concatenate(pts), np.concatenate(nrm)


def _ao(v: np.ndarray, fv: np.ndarray, pts: np.ndarray, nrm: np.ndarray) -> np.ndarray:
    import trimesh

    mesh = trimesh.Trimesh(vertices=v, faces=fv, process=False)
    rng = np.random.default_rng(7)
    k = len(pts)
    hit = np.zeros(k)
    for _ in range(AO_RAYS):
        # Cosine-weighted directions about each normal.
        u1, u2 = rng.random(k), rng.random(k)
        r, phi = np.sqrt(u1), 2 * np.pi * u2
        local = np.stack([r * np.cos(phi), r * np.sin(phi), np.sqrt(1 - u1)], 1)
        t = np.cross(nrm, np.where(np.abs(nrm[:, :1]) < 0.9, [[1, 0, 0]], [[0, 1, 0]]))
        t /= np.linalg.norm(t, axis=1, keepdims=True) + 1e-12
        bt = np.cross(nrm, t)
        d = local[:, :1] * t + local[:, 1:2] * bt + local[:, 2:] * nrm
        o = pts + nrm * 0.4
        idx, ray, loc = mesh.ray.intersects_id(o, d, multiple_hits=False, return_locations=True)
        dist = np.full(k, np.inf)
        dist[ray] = np.linalg.norm(loc - o[ray], axis=1)
        down = d[:, 2] < -1e-6
        ground = np.where(down, -o[:, 2] / np.where(down, d[:, 2], -1), np.inf)
        hit += (np.minimum(dist, ground) < AO_REACH).astype(float)
    return 1.0 - hit / AO_RAYS


def _fill(img: np.ndarray, mask: np.ndarray) -> np.ndarray:
    """Spread values into the texels no triangle covers (UV gutters), so scaling up shows no seams."""
    def box(x: np.ndarray, r: int) -> np.ndarray:
        for ax in (0, 1):
            c = np.cumsum(np.pad(x, [(r + 1, r) if i == ax else (0, 0) for i in (0, 1)], mode="edge"), axis=ax)
            x = (np.take(c, np.arange(2 * r + 1, c.shape[ax]), axis=ax) - np.take(c, np.arange(0, c.shape[ax] - 2 * r - 1), axis=ax)) / (2 * r + 1)
        return x

    out = img.copy()
    have = mask.astype(float)
    for radius in (1, 2, 4, 8, 16):
        num = box(out * have, radius)
        den = box(have, radius)
        new = (den > 1e-4) & (have < 0.5)
        out[new] = num[new] / den[new]
        have = np.maximum(have, new.astype(float))
    out[have < 0.5] = 1.0
    return out


def _lamps(pix: np.ndarray, pts: np.ndarray, nrm: np.ndarray, base: Image.Image, res: int, v: np.ndarray) -> list[tuple[float, float, float, str]]:
    a = np.asarray(base.resize((res, res), Image.Resampling.BILINEAR), dtype=np.float32) / 255.0
    c = a[pix[:, 1], pix[:, 0]]
    r, g, b = c[:, 0], c[:, 1], c[:, 2]
    lift, top = v[:, 2].min(), v[:, 2].max()
    # Ground-floor windows and lanterns only (not dormers or a glowing chimney), on the front and the ends, not the back.
    glow = (r > 0.80) & (g > 0.55) & (b < 0.62) & (r - b > 0.28) & (pts[:, 2] > lift + 8.0)
    glow &= (pts[:, 2] < lift + 0.5 * (top - lift)) & (nrm[:, 1] < 0.3)
    # tavern19: walls only (the wide models' thatch comes down to window height and can glow in the sun).
    glow &= np.abs(nrm[:, 2]) < 0.45
    # and only the front third of the footprint (front is -Y here), where the windows face the street.
    glow &= pts[:, 1] < v[:, 1].min() + 0.35 * (v[:, 1].max() - v[:, 1].min())
    gp, gn = pts[glow], nrm[glow]
    found: list[tuple[int, np.ndarray, np.ndarray]] = []
    if len(gp):
        cell = np.floor(gp / LAMP_CELL).astype(int)
        keys = {tuple(x): i for i, x in enumerate(np.unique(cell, axis=0))}
        parent = list(range(len(keys)))

        def root(i: int) -> int:
            while parent[i] != i:
                parent[i] = parent[parent[i]]
                i = parent[i]
            return i

        for kk, i in keys.items():
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for dz in (-1, 0, 1):
                        j = keys.get((kk[0] + dx, kk[1] + dy, kk[2] + dz))
                        if j is not None:
                            parent[root(i)] = root(j)
        lab = np.array([root(keys[tuple(x)]) for x in cell])
        for l in np.unique(lab):
            m = lab == l
            if 24 <= m.sum() <= 1500:  # tavern19: a larger patch is a sunlit wall or thatch, not a window
                nn = gn[m].mean(0)
                found.append((int(m.sum()), gp[m].mean(0), nn / (np.linalg.norm(nn) + 1e-9)))
    lo = v.min(0)
    # The door: front centre (front is -Y here), a little out from the wall, at lintel height.
    spots: list[tuple[float, float, float, str]] = [(0.0, lo[1] - 18.0, lift + 48.0, "door")]
    # Front-facing lamps first (they light the street side), then the biggest.
    found.sort(key=lambda f: (-int(f[2][1] < -0.5), -f[0]))
    for count, p, n in found:
        if len(spots) >= MAX_LAMPS:
            break
        q = p + n * 18.0
        if any(np.linalg.norm(q - np.array(s[:3])) < 35.0 for s in spots):
            continue
        spots.append((float(q[0]), float(q[1]), float(q[2]), f"glow {count}"))
    # A model whose windows are not painted glowing (Persiana's first model) still gets a lamp at each side of the door.
    hi = v.max(0)
    for side in (-1, 1):
        if len(spots) >= 4:
            break
        spots.append((side * 0.28 * (hi[0] - lo[0]), lo[1] - 12.0, lo[2] + 45.0, "front"))
    # Game axes: the OBJ import negates Y.
    return [(x, -y, z, lab) for x, y, z, lab in spots]


def bake(args: argparse.Namespace, obj: Path, base: Image.Image, lights_out: Path | None, shade: bool) -> Image.Image:
    v, vt, fv, ft = _load(obj)
    pix, pts, nrm = _samples(v, vt, fv, ft, AO_RES)
    if lights_out is not None:
        spots = _lamps(pix, pts, nrm, base, AO_RES, v)
        lights_out.write_text("".join(f"{x:.1f} {y:.1f} {z:.1f} {lab}\n" for x, y, z, lab in spots), encoding="utf-8")
        print(f"lights: {len(spots)} spots -> {lights_out.name}: " + "; ".join(f"{lab} {x:.0f},{y:.0f},{z:.0f}" for x, y, z, lab in spots))
    if not shade:
        return base
    ao = _ao(v, fv, pts, nrm)
    img = np.ones((AO_RES, AO_RES), np.float64)
    acc = np.zeros((AO_RES, AO_RES))
    cnt = np.zeros((AO_RES, AO_RES))
    np.add.at(acc, (pix[:, 1], pix[:, 0]), ao)
    np.add.at(cnt, (pix[:, 1], pix[:, 0]), 1)
    have = cnt > 0
    img[have] = acc[have] / cnt[have]
    img = _fill(img, have)
    aomap = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))
    aomap = aomap.resize(base.size, Image.Resampling.BICUBIC)
    a = np.asarray(base.convert("RGB"), dtype=np.float32) / 255.0
    o = np.asarray(aomap, dtype=np.float32)[..., None] / 255.0
    a = a * (1.0 - AO_STRENGTH * (1.0 - o))
    lum = (a * [0.299, 0.587, 0.114]).sum(-1, keepdims=True)
    a = lum + (a - lum) * SATURATION
    mean = float(lum.mean())
    a = mean + (a - mean) * CONTRAST
    print(f"shade: ambient occlusion from {len(pts)} texels x {AO_RAYS} rays, mean {float(ao.mean()):.2f}, contrast {CONTRAST}")
    aomap.save(obj.parent.parent / "scratch_probe" / "out" / "tavern1" / f"ao_{obj.stem}.png") if (obj.parent.parent / "scratch_probe" / "out" / "tavern1").is_dir() else None
    return Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8))
