"""The thin flagstone floor every tavern stands on (tavern25).

Aden (20 Dec): fill out each tavern's 5 x 3 plot with a dark grey floor that fits the game's late-stage stone path
(the dark slate slabs). tavern18's 10 cm pale plinth with a step looked wrong ("horrible stone floor"), so this is a
flat slab only 1.5 cm high, laid in 50 cm flagstones, one per grid cell:

  Portraits/SM_RCTavernBase.obj     250 x 150 x 1.5 cm (X -125..125, Y -25..125 here, which is Y -125..25 in the game,
                                    since Unreal's OBJ import negates Y). Z-up, one material, faces counter-clockwise with
                                    normals. The models stand on the ground as before, so their walls sit 1.5 cm into it.
  Portraits/T_RCTavernBase_D.png    1024 px, one texture repeat per metre (2 x 2 slabs): dark cool grey slate sampled from
                                    the game's stone path (median about 81,79,68 lit in Aden's screenshot, so a little darker
                                    and cooler unlit), each slab a slightly different tone with soft mottling, a lighter
                                    worn edge and dark joints. Procedural (numpy), so it tiles exactly.

Run from the repo root: python3 scripts/make_tavern_base.py   (needs pillow and numpy)
"""

from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

OUT = Path(__file__).resolve().parent.parent / "Portraits"
TILE = 100.0  # cm per texture repeat
HEIGHT = 1.5
X0, X1, Y0, Y1 = -125.0, 125.0, -25.0, 125.0
RES, SLABS = 1024, 2


def write_mesh() -> int:
    v: list[tuple[float, float, float]] = []
    vt: list[tuple[float, float]] = []
    vn: list[tuple[float, float, float]] = []
    faces: list[str] = []

    def quad(pts: list[tuple[float, float, float]], normal: tuple[float, float, float]) -> None:
        vn.append(normal)
        ni = len(vn)
        ax = [i for i in range(3) if abs(normal[i]) < 0.5]
        idx = []
        for p in pts:
            v.append(p)
            vt.append(((p[ax[0]] + 25.0) / TILE, (p[ax[1]] + 25.0) / TILE))  # joints on the plot grid lines
            idx.append(len(v))
        faces.append("f " + " ".join(f"{i}/{i}/{ni}" for i in idx))

    z = HEIGHT
    quad([(X0, Y0, z), (X1, Y0, z), (X1, Y1, z), (X0, Y1, z)], (0, 0, 1))
    quad([(X0, Y0, 0), (X1, Y0, 0), (X1, Y0, z), (X0, Y0, z)], (0, -1, 0))
    quad([(X1, Y1, 0), (X0, Y1, 0), (X0, Y1, z), (X1, Y1, z)], (0, 1, 0))
    quad([(X0, Y1, 0), (X0, Y0, 0), (X0, Y0, z), (X0, Y1, z)], (-1, 0, 0))
    quad([(X1, Y0, 0), (X1, Y1, 0), (X1, Y1, z), (X1, Y0, z)], (1, 0, 0))
    lines = ["# Royal Claws tavern floor (scripts/make_tavern_base.py)", "o RCTavernBase"]
    lines += [f"v {x:.2f} {y:.2f} {zz:.2f}" for x, y, zz in v]
    lines += [f"vt {u:.5f} {w:.5f}" for u, w in vt]
    lines += [f"vn {x:.0f} {y:.0f} {zz:.0f}" for x, y, zz in vn]
    lines += faces
    (OUT / "SM_RCTavernBase.obj").write_text("\n".join(lines) + "\n", encoding="utf-8")
    return len(faces)


def tile_noise(rng: np.random.Generator, cells: int) -> np.ndarray:
    """Smooth noise that wraps at the texture edges (bilinear upsampling of a periodic grid)."""
    g = rng.random((cells, cells))
    t = np.arange(RES) * cells / RES
    i0 = np.floor(t).astype(int)
    f = t - i0
    i1 = (i0 + 1) % cells
    f = f * f * (3 - 2 * f)
    a = g[i0][:, i0] * (1 - f)[None, :] + g[i0][:, i1] * f[None, :]
    b = g[i1][:, i0] * (1 - f)[None, :] + g[i1][:, i1] * f[None, :]
    return a * (1 - f)[:, None] + b * f[:, None]


def write_texture() -> None:
    rng = np.random.default_rng(25)
    base = np.array([66.0, 69.0, 68.0])  # dark cool slate
    n = 0.55 * tile_noise(rng, 6) + 0.3 * tile_noise(rng, 16) + 0.15 * tile_noise(rng, 48)
    img = base[None, None, :] * (0.80 + 0.40 * n[..., None])
    s = RES // SLABS
    yy, xx = np.mgrid[0:RES, 0:RES]
    lx, ly = xx % s, yy % s
    sid = (yy // s) * SLABS + (xx // s)
    tone = 0.90 + 0.18 * rng.random(SLABS * SLABS)
    img *= tone[sid][..., None]
    joint, bevel = 6, 18
    d = np.minimum(np.minimum(lx, s - 1 - lx), np.minimum(ly, s - 1 - ly))
    # worn chamfer: lighter on the top and left edges, darker on the bottom and right, as on the game's path slabs
    edge = np.clip(1 - (d - joint) / bevel, 0, 1) * (d >= joint)
    lit = np.where((lx < ly) & (lx < s - 1 - ly) | (ly < lx) & (ly < s - 1 - lx), 1.0, -0.6)
    img *= (1 + 0.16 * edge * lit)[..., None]
    img[d < joint] = base * 0.38
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))
    im.save(OUT / "T_RCTavernBase_D.png", optimize=True)


def main() -> None:
    faces = write_mesh()
    write_texture()
    print(f"SM_RCTavernBase.obj: {faces} quads, {X1 - X0:.0f} x {Y1 - Y0:.0f} x {HEIGHT} cm; T_RCTavernBase_D.png {RES} px")


if __name__ == "__main__":
    main()
