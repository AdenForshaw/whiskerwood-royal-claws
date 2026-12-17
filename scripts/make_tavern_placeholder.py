"""Draw the placeholder tavern model and its texture (tavern step 3).

A stand-in for the Meshy model, made the same way a Meshy export arrives (one OBJ mesh plus one colour texture), so the
import, the in-game swap and the scale can all be tested before any money is spent on Meshy.

  Portraits/SM_RCTavern_Placeholder.obj  a timber-framed inn: plaster walls, a door, windows, a thatched gable roof
                                         and a stone chimney. 200 x 200 cm footprint centred on the origin, base at
                                         0, ridge at 200 cm, chimney to 235 cm. Written Z-up: the builder's OBJ
                                         import (Interchange, UE 5.8) does not turn a Y-up file upright, it only
                                         mirrors Y (the 17 Dec cook put the height along -Y). A Y-up Meshy
                                         export must be turned Z-up before it goes in Portraits/.
  Portraits/T_RCTavern_Placeholder.png   1024 x 1024 atlas: wall (top left), front wall with door (top right),
                                         thatch (bottom left), stone (bottom right).

Run from the repo root: python3 scripts/make_tavern_placeholder.py
"""

from __future__ import annotations

import math
import random
from pathlib import Path

from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent.parent / "Portraits"
SIZE = 1024
HALF = SIZE // 2

PLASTER = (231, 220, 192)
TIMBER = (74, 50, 33)
THATCH = (196, 156, 82)
THATCH_DARK = (150, 112, 52)
STONE = (128, 124, 118)
STONE_DARK = (92, 88, 84)
GLASS = (246, 206, 120)
DOOR = (102, 58, 30)
SIGN = (34, 92, 52)


def draw_texture() -> Image.Image:
    rnd = random.Random(17)
    img = Image.new("RGB", (SIZE, SIZE), PLASTER)
    d = ImageDraw.Draw(img)

    def timber_wall(x0: int, y0: int, door: bool) -> None:
        # Plaster panel framed by dark beams, Tudor style. y0 is the top of the region in image space.
        d.rectangle([x0, y0, x0 + HALF - 1, y0 + HALF - 1], fill=PLASTER)
        for _ in range(900):
            px, py = x0 + rnd.randrange(HALF), y0 + rnd.randrange(HALF)
            shade = rnd.randrange(-14, 8)
            d.point((px, py), fill=tuple(max(0, min(255, c + shade)) for c in PLASTER))
        beam = 22
        d.rectangle([x0, y0, x0 + HALF - 1, y0 + beam], fill=TIMBER)
        d.rectangle([x0, y0 + HALF - beam - 1, x0 + HALF - 1, y0 + HALF - 1], fill=TIMBER)
        d.rectangle([x0, y0 + HALF // 2 - beam // 2, x0 + HALF - 1, y0 + HALF // 2 + beam // 2], fill=TIMBER)
        for bx in (0, HALF // 3, 2 * HALF // 3, HALF - beam):
            d.rectangle([x0 + bx, y0, x0 + bx + beam, y0 + HALF - 1], fill=TIMBER)
        # Diagonal braces in the outer upper panels.
        for bx0, bx1 in ((beam, HALF // 3), (2 * HALF // 3 + beam, HALF - beam)):
            d.line([x0 + bx0, y0 + HALF // 2, x0 + bx1, y0 + beam], fill=TIMBER, width=16)
        if door:
            dx0, dx1 = x0 + HALF // 2 - 70, x0 + HALF // 2 + 70
            d.rectangle([dx0, y0 + HALF // 2 + 10, dx1, y0 + HALF - beam], fill=DOOR)
            d.ellipse([dx0, y0 + HALF // 2 - 60, dx1, y0 + HALF // 2 + 80], fill=DOOR)
            for k in range(1, 4):
                d.line([dx0 + k * 35, y0 + HALF // 2 - 40, dx0 + k * 35, y0 + HALF - beam], fill=TIMBER, width=4)
            d.ellipse([dx1 - 30, y0 + 3 * HALF // 4, dx1 - 16, y0 + 3 * HALF // 4 + 14], fill=(210, 180, 90))
            # A hanging green sign above the door.
            d.rectangle([x0 + HALF // 2 - 90, y0 + 40, x0 + HALF // 2 + 90, y0 + 120], fill=SIGN, outline=TIMBER, width=8)
        for wx in ((HALF // 6,) if door else (HALF // 6, HALF // 2)) + ((5 * HALF // 6,) if door else (5 * HALF // 6,)):
            cx, cy = x0 + wx, y0 + 3 * HALF // 4 - 10 if door else y0 + 3 * HALF // 4
            d.rectangle([cx - 46, cy - 50, cx + 46, cy + 50], fill=GLASS, outline=TIMBER, width=10)
            d.line([cx, cy - 50, cx, cy + 50], fill=TIMBER, width=6)
            d.line([cx - 46, cy, cx + 46, cy], fill=TIMBER, width=6)

    timber_wall(0, 0, door=False)
    timber_wall(HALF, 0, door=True)

    # Thatch: overlapping straw rows.
    d.rectangle([0, HALF, HALF - 1, SIZE - 1], fill=THATCH)
    for row in range(0, HALF, 18):
        y = HALF + row
        d.line([0, y, HALF - 1, y], fill=THATCH_DARK, width=3)
        for _ in range(70):
            sx = rnd.randrange(HALF)
            d.line([sx, y, sx + rnd.randrange(-3, 4), y + 16], fill=THATCH_DARK if rnd.random() < 0.5 else (214, 178, 102), width=2)

    # Stone: irregular courses.
    d.rectangle([HALF, HALF, SIZE - 1, SIZE - 1], fill=STONE_DARK)
    y = HALF
    while y < SIZE:
        h = rnd.randrange(34, 52)
        x = HALF
        while x < SIZE:
            w = rnd.randrange(50, 96)
            tone = rnd.randrange(-16, 16)
            d.rectangle([x + 3, y + 3, x + w - 3, y + h - 3], fill=tuple(max(0, min(255, c + tone)) for c in STONE))
            x += w
        y += h
    return img


# Atlas regions as (u0, v0, u1, v1), v up (OBJ convention): image top is v = 1.
WALL = (0.0, 0.5, 0.5, 1.0)
FRONT = (0.5, 0.5, 1.0, 1.0)
ROOF = (0.0, 0.0, 0.5, 0.5)
STONE_R = (0.5, 0.0, 1.0, 0.5)


class Obj:
    def __init__(self) -> None:
        self.v: list[tuple[float, float, float]] = []
        self.vt: list[tuple[float, float]] = []
        self.vn: list[tuple[float, float, float]] = []
        self.f: list[str] = []

    def poly(self, pts: list[tuple[float, float, float]], uvs: list[tuple[float, float]], outward: tuple[float, float, float]) -> None:
        """A flat polygon in design space (X east, Y north, Z up, cm), wound counter-clockwise seen from outward."""
        a, b, c = pts[0], pts[1], pts[2]
        n = cross(sub(b, a), sub(c, a))
        if dot(n, outward) < 0:
            pts, uvs = pts[::-1], uvs[::-1]
            n = (-n[0], -n[1], -n[2])
        ln = math.sqrt(dot(n, n))
        n = (n[0] / ln, n[1] / ln, n[2] / ln)
        # Written as designed (Z-up); the importer mirrors Y into Unreal's left-handed axes.
        self.vn.append(n)
        ni = len(self.vn)
        idx = []
        for p, uv in zip(pts, uvs):
            self.v.append((p[0], p[1], p[2]))
            self.vt.append(uv)
            idx.append(f"{len(self.v)}/{len(self.vt)}/{ni}")
        self.f.append("f " + " ".join(idx))

    def quad(self, p0, p1, p2, p3, region, outward) -> None:
        u0, v0, u1, v1 = region
        self.poly([p0, p1, p2, p3], [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], outward)

    def write(self, path: Path) -> None:
        lines = ["# Royal Claws placeholder tavern (scripts/make_tavern_placeholder.py)", "o RCTavernPlaceholder"]
        lines += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in self.v]
        lines += [f"vt {u:.4f} {v:.4f}" for u, v in self.vt]
        lines += [f"vn {x:.4f} {y:.4f} {z:.4f}" for x, y, z in self.vn]
        lines += self.f
        path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def inset(region, fu0, fv0, fu1, fv1):
    u0, v0, u1, v1 = region
    return (u0 + (u1 - u0) * fu0, v0 + (v1 - v0) * fv0, u0 + (u1 - u0) * fu1, v0 + (v1 - v0) * fv1)


def box(m: Obj, x0, y0, z0, x1, y1, z1, region, top=True) -> None:
    m.quad((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), region, (0, -1, 0))
    m.quad((x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1), region, (0, 1, 0))
    m.quad((x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), region, (-1, 0, 0))
    m.quad((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1), region, (1, 0, 0))
    if top:
        m.quad((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), region, (0, 0, 1))


def build_mesh() -> Obj:
    m = Obj()
    W, EAVE, RIDGE, OVER = 88.0, 108.0, 200.0, 100.0
    # Stone plinth, then the walls. The door wall faces -Y (south).
    box(m, -W - 2, -W - 2, 0, W + 2, W + 2, 12, inset(STONE_R, 0, 0, 1, 0.25), top=False)
    m.quad((-W, -W, 12), (W, -W, 12), (W, -W, EAVE), (-W, -W, EAVE), FRONT, (0, -1, 0))
    m.quad((W, W, 12), (-W, W, 12), (-W, W, EAVE), (W, W, EAVE), WALL, (0, 1, 0))
    m.quad((-W, W, 12), (-W, -W, 12), (-W, -W, EAVE), (-W, W, EAVE), WALL, (-1, 0, 0))
    m.quad((W, -W, 12), (W, W, 12), (W, W, EAVE), (W, -W, EAVE), WALL, (1, 0, 0))
    # Gable ends (plaster triangles under the roof, ridge along X).
    gu = inset(WALL, 0.05, 0.05, 0.3, 0.45)
    for sx in (-1, 1):
        m.poly([(sx * W, -W, EAVE), (sx * W, W, EAVE), (sx * W, 0, RIDGE - 6)],
               [(gu[0], gu[1]), (gu[2], gu[1]), ((gu[0] + gu[2]) / 2, gu[3])], (sx, 0, 0))
    # Thatched roof: two slopes from the eaves (overhanging to +-OVER) to the ridge, with a thick edge.
    eave_z = EAVE - (RIDGE - EAVE) * (OVER - W) / W
    for sy in (-1, 1):
        m.quad((-OVER - 4, sy * OVER, eave_z), (OVER + 4, sy * OVER, eave_z), (OVER + 4, 0, RIDGE), (-OVER - 4, 0, RIDGE), ROOF, (0, sy, 1))
        m.quad((-OVER - 4, sy * OVER, eave_z - 10), (OVER + 4, sy * OVER, eave_z - 10), (OVER + 4, sy * OVER, eave_z), (-OVER - 4, sy * OVER, eave_z),
               inset(ROOF, 0, 0, 1, 0.1), (0, sy, 0))
        # Underside, so the roof is solid from low angles.
        m.quad((-OVER - 4, sy * OVER, eave_z - 10), (OVER + 4, sy * OVER, eave_z - 10), (OVER + 4, 0, RIDGE - 10), (-OVER - 4, 0, RIDGE - 10),
               inset(ROOF, 0, 0.6, 1, 1), (0, -sy * 0.2, -1))
    for sx in (-1, 1):
        m.poly([(sx * (OVER + 4), -OVER, eave_z - 10), (sx * (OVER + 4), OVER, eave_z - 10), (sx * (OVER + 4), OVER, eave_z),
                (sx * (OVER + 4), 0, RIDGE), (sx * (OVER + 4), -OVER, eave_z)],
               [(0.0, 0.0), (0.5, 0.0), (0.5, 0.05), (0.25, 0.5), (0.0, 0.05)], (sx, 0, 0))
    # Stone chimney through the north slope.
    box(m, 42, 22, 100, 66, 46, 235, STONE_R)
    return m


def main() -> None:
    OUT.mkdir(exist_ok=True)
    draw_texture().save(OUT / "T_RCTavern_Placeholder.png")
    mesh = build_mesh()
    mesh.write(OUT / "SM_RCTavern_Placeholder.obj")
    print(f"wrote {len(mesh.v)} vertices, {len(mesh.f)} faces")


if __name__ == "__main__":
    main()
