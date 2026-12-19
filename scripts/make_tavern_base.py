"""The stone base every tavern stands on (tavern18).

Aden (19 Dec): the taverns need a base filling the whole 5 x 3 plot, as the game's own buildings have. This writes a
low cut-stone plinth the size of the plot with a lower step in front of the door, and its texture:

  Portraits/SM_RCTavernBase.obj     250 x 150 cm, 10 cm high (X -125..125, Y -25..125 here, which is Y -125..25 in the
                                    game, since Unreal's OBJ import negates Y). The step is X -30..30 by the front 15 cm,
                                    5 cm high: the door's cell (X -25..25) is the plot's entrance. Each tavern model is
                                    converted onto the 10 cm top behind it (convert_meshy_model.py --fit 240,135
                                    --lift 10 --centre 0,57.5). Z-up, one material, counter-clockwise faces with normals.
  Portraits/T_RCTavernBase_D.png    the stone, tiled once per metre (the texture repeats; the commandlet's shader samples
                                    it with wrapping, the default): pale warm-grey cut stone from Gemini
                                    (scratch_probe/out/tavern_concepts/themed/base/stone_top.jpg, made seamless by the
                                    prompt and checked by tiling 2 x 2), scaled to 1024 px.

Run from the repo root: python3 scripts/make_tavern_base.py <stone_top.jpg>
"""

from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image

OUT = Path(__file__).resolve().parent.parent / "Portraits"
TILE = 100.0  # cm per texture repeat
HEIGHT, STEP_HEIGHT = 10.0, 5.0
X0, X1, Y0, Y1 = -125.0, 125.0, -25.0, 125.0
STEP_X, STEP_DEPTH = 30.0, 15.0


def main() -> None:
    v: list[tuple[float, float, float]] = []
    vt: list[tuple[float, float]] = []
    vn: list[tuple[float, float, float]] = []
    faces: list[str] = []

    def quad(pts: list[tuple[float, float, float]], normal: tuple[float, float, float]) -> None:
        """pts counter-clockwise seen from the outside; UVs from the two axes the face spans."""
        vn.append(normal)
        ni = len(vn)
        ax = [i for i in range(3) if abs(normal[i]) < 0.5]
        idx = []
        for p in pts:
            v.append(p)
            vt.append((p[ax[0]] / TILE, p[ax[1]] / TILE))
            idx.append(len(v))
        faces.append("f " + " ".join(f"{i}/{i}/{ni}" for i in idx))

    def box(x0: float, x1: float, y0: float, y1: float, z1: float, open_sides: set[str] = set()) -> None:
        quad([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1))
        if "-y" not in open_sides:
            quad([(x0, y0, 0), (x1, y0, 0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0))
        if "+y" not in open_sides:
            quad([(x1, y1, 0), (x0, y1, 0), (x0, y1, z1), (x1, y1, z1)], (0, 1, 0))
        if "-x" not in open_sides:
            quad([(x0, y1, 0), (x0, y0, 0), (x0, y0, z1), (x0, y1, z1)], (-1, 0, 0))
        if "+x" not in open_sides:
            quad([(x1, y0, 0), (x1, y1, 0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0))

    front = Y0 + STEP_DEPTH
    box(X0, X1, front, Y1, HEIGHT, {"-y"})
    # The front wall of the main block above the step, and either side of it.
    quad([(-STEP_X, front, STEP_HEIGHT), (STEP_X, front, STEP_HEIGHT), (STEP_X, front, HEIGHT), (-STEP_X, front, HEIGHT)], (0, -1, 0))
    box(X0, -STEP_X, Y0, front, HEIGHT, {"+y", "+x"})
    box(STEP_X, X1, Y0, front, HEIGHT, {"+y", "-x"})
    quad([(-STEP_X, Y0, STEP_HEIGHT), (-STEP_X, front, STEP_HEIGHT), (-STEP_X, front, HEIGHT), (-STEP_X, Y0, HEIGHT)], (1, 0, 0))
    quad([(STEP_X, front, STEP_HEIGHT), (STEP_X, Y0, STEP_HEIGHT), (STEP_X, Y0, HEIGHT), (STEP_X, front, HEIGHT)], (-1, 0, 0))
    box(-STEP_X, STEP_X, Y0, front, STEP_HEIGHT, {"+y", "-x", "+x"})

    lines = ["# Royal Claws tavern base (scripts/make_tavern_base.py)", "o RCTavernBase"]
    lines += [f"v {x:.2f} {y:.2f} {z:.2f}" for x, y, z in v]
    lines += [f"vt {u:.5f} {w:.5f}" for u, w in vt]
    lines += [f"vn {x:.0f} {y:.0f} {z:.0f}" for x, y, z in vn]
    lines += faces
    (OUT / "SM_RCTavernBase.obj").write_text("\n".join(lines) + "\n", encoding="utf-8")
    Image.open(sys.argv[1]).convert("RGB").resize((1024, 1024), Image.Resampling.LANCZOS).save(OUT / "T_RCTavernBase_D.png")
    print(f"SM_RCTavernBase.obj: {len(v)} vertices, {len(faces)} quads; T_RCTavernBase_D.png 1024 px")


if __name__ == "__main__":
    main()
