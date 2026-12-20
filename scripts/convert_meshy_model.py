"""Turn a Meshy OBJ export into the tavern model files the commandlet imports (tavern12).

Meshy writes a Y-up OBJ with its front facing +Z, sized about 2 units across, plus PBR maps as PNGs. The builder's OBJ
import (Interchange, UE 5.8) does not turn a Y-up file upright (see scripts/make_tavern_placeholder.py), so this writes
the model Z-up the way the placeholder is written: the front (the door) faces -Y, the base sits at z = 0 and the
footprint is centred on the origin, scaled so the longer side of the footprint is --width cm. UVs and normals are kept.

tavern13: --yaw turns the placed model about Z (degrees, counter-clockwise seen from above) and --centre moves its
footprint centre, so the mesh sits in the building's own space and needs no fitting at runtime. For Maine's Alehouse on
its 3 x 2 plot (X -1..1, Y -1..0 in 50 cm cells, entrance on +Y): --width 150 --yaw 0 --centre 0,25. The numbers are
in this file's right-handed axes: Unreal's OBJ import negates Y, so the front (-Y here) faces +Y in the game and the
centre lands on Y -25 (tavern13 used --yaw 180 --centre 0,-25 and came out with its door and its overhang at the front).
tavern15 adds --roof-tint 52,35,25 (warm umber, shade A on maine_roof/roof_shades.jpg).
tavern16: the Admiral's Gin House (--name Birman) and Persiana's Wine Salon (--name Persiana) are converted the same way
(--width 150 --yaw 0 --centre 0,25); the Gin House's shingles get shade A too, and Persiana's thatch --roof-kind thatch
--roof-tint 94,62,38 (the average of the game's own thatch, SM_ThatchedRoof's base colour).
tavern17: the taverns' plot grows to 5 x 3 (X -2..2, Y -2..0, door on the middle cell of the +Y front), so each model is
fitted to the 150 cm depth with one scale (--centre 0,50; --width 201.8 Maine, 221.2 Persiana, 219.5 Birman). The base
colour maps are the ones tinted at --width 150: ROOF_MIN_Z is in cm, so tinting at the bigger size would take in more of
the walls; convert the tint at --width 150 and keep its _D.png.

tavern18: every tavern stands on a 250 x 150 x 10 cm stone base (scripts/make_tavern_base.py) with a step at the door,
so each model is fitted inside 240 x 135 cm and lifted onto it: --fit 240,135 --lift 10 --centre 0,57.5 (its front at
Y -10 here, +10 cm in the game, behind the step). --shade multiplies the base colour by baked ambient occlusion and adds
a little contrast (Aden: Persiana looked flat), and --lights writes the lamp spots the commandlet puts the eatery's
point lights on (the glowing windows, the door). Both are in scripts/tavern_bake.py and need trimesh and embreex:
  uv run --python 3.12 --with pillow --with numpy --with trimesh --with embreex python3 scripts/convert_meshy_model.py ...
The themed variants (tavern18, Aden 19 Dec) use --prefix RCTavernV2: SM_RCTavernV2_Maine and so on.

frameflag1 adds --prefix (other props: SM_RCMuralFrame_Maine, SM_RCFlag_Maine), --height (scale to a total height in cm
instead of --width) and --mirror-y (write the mirror image in Y, with the winding reversed, so the game's mirroring
import shows the model the right way round instead of mirrored). Maine's mural frame and flag pole:
  --prefix RCMuralFrame --name Maine --height 100 --mirror-y
  --prefix RCFlag --name Maine --height 12400 --yaw 180 --mirror-y   (the OBJ with the cloth stripped; rings on +X)
frameflag2: Persiana's and Birman's frames and poles use the same flags with --name Persiana / --name Birman.

  Portraits/SM_RCTavern_<Name>.obj    the mesh, one material, Z-up, centimetres
  Portraits/T_RCTavern_<Name>_D.png   base colour (sRGB); with --roof-tint the roof is recoloured (see tint_roof)
  Portraits/T_RCTavern_<Name>_N.png   normal map with the green channel flipped: Meshy's maps are glTF (OpenGL, +Y),
                                      Unreal's are DirectX (-Y)
  Portraits/T_RCTavern_<Name>_MS.png  M_BaseShader's MetallicSmoothness: metallic in RGB, smoothness (1 - roughness)
                                      in alpha, as T_Mural_MatteMS (0, 0, 0, 51) is

Ambient occlusion: Meshy gives none, so the commandlet uses the murals' flat white T_Mural_WhiteAO.

tavern15: --roof-tint R,G,B recolours the roof in the base colour map so its average is that sRGB colour, keeping the
texture's light and shade (see tint_roof). Needs numpy as well as Pillow.

Run from the repo root:
  uv run --with pillow --with numpy python3 scripts/convert_meshy_model.py --name Maine --obj <meshy>/model.obj --base-color <meshy>/base_color.png \
      --normal <meshy>/normal.png --metallic <meshy>/metallic.png --roughness <meshy>/roughness.png
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parent.parent / "Portraits"

Vec3 = tuple[float, float, float]


def to_z_up(x: float, y: float, z: float) -> Vec3:
    # A quarter turn about X: up (+Y) becomes +Z and the front (+Z) becomes -Y. A rotation, so the winding is kept.
    return (x, -z, y)


def turn(v: Vec3, yaw_deg: float) -> Vec3:
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return (v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2])


def convert_mesh(
    src: Path, dst: Path, name: str, width_cm: float, yaw_deg: float = 0.0, centre: tuple[float, float] = (0.0, 0.0),
    height_cm: float = 0.0, mirror_y: bool = False, label: str = "RCTavern", fit: tuple[float, float] | None = None,
    lift_cm: float = 0.0, stretch_max: float = 1.0, walls: bool = False,
) -> tuple[int, int, Vec3]:
    global ROOF_MIN_Z
    verts: list[Vec3] = []
    normals: list[Vec3] = []
    uvs: list[str] = []
    faces: list[str] = []
    for line in src.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "v":
            verts.append(to_z_up(float(parts[1]), float(parts[2]), float(parts[3])))
        elif parts[0] == "vn":
            normals.append(to_z_up(float(parts[1]), float(parts[2]), float(parts[3])))
        elif parts[0] == "vt":
            uvs.append(f"vt {float(parts[1]):.6f} {float(parts[2]):.6f}")
        elif parts[0] == "f":
            faces.append("f " + " ".join(parts[1:]))
    if not verts or not faces:
        raise SystemExit(f"{src}: no vertices or faces")

    lo = [min(v[i] for v in verts) for i in range(3)]
    hi = [max(v[i] for v in verts) for i in range(3)]
    scale = height_cm / (hi[2] - lo[2]) if height_cm > 0 else width_cm / max(hi[0] - lo[0], hi[1] - lo[1])
    if fit:
        # tavern18: one scale that fits the footprint inside fit[0] x fit[1] cm (X by Y, after --yaw 0).
        scale = min(fit[0] / (hi[0] - lo[0]), fit[1] / (hi[1] - lo[1]))
    # tavern19: after the one-scale fit, stretch the short side (X or Y) by up to stretch_max so the walls reach the edge
    # of the fit box on both sides; doors and windows stay readable up to about 1.15.
    sx = sy = 1.0
    if fit and walls:
        # tavern22 (Aden 19 Dec): fit the WALLS, not the whole model, to the plot, as the game's own buildings do: their
        # steps, awnings, benches and signs stick out past the floorplan, mostly at the front. The walls are the vertices
        # 10-40% of the way up (below the eaves, above most barrels); their width fills fit[0] and their back sits on the
        # back edge, and their depth is stretched by up to stretch_max towards fit[1]. Anything in front of the front wall
        # hangs over the front edge.
        H = hi[2] - lo[2]
        band = [v for v in verts if lo[2] + 0.10 * H <= v[2] <= lo[2] + 0.40 * H]
        xs = sorted(v[0] for v in band)
        ys = sorted(v[1] for v in band)
        wx0, wx1 = xs[int(0.005 * len(xs))], xs[int(0.995 * len(xs)) - 1]
        wy0, wy1 = ys[int(0.02 * len(ys))], ys[-1]
        # one scale so the walls fit inside the plot both ways, then stretch the short way by up to stretch_max
        scale = min(fit[0] / (wx1 - wx0), fit[1] / (wy1 - wy0))
        sx = min(max(stretch_max, 1.0), max(1.0, fit[0] / ((wx1 - wx0) * scale)))
        sy = min(max(stretch_max, 1.0), max(1.0, fit[1] / ((wy1 - wy0) * scale)))
        cx = (wx0 + wx1) / 2
        ROOF_MIN_Z = ROOF_MIN_FRAC * H * scale + lift_cm
        # back wall (+Y here) on the back edge of the fit box, which is centred on `centre`
        back = centre[1] + fit[1] / 2
        placed = [turn(((x - cx) * scale * sx, back + (y - wy1) * scale * sy, (z - lo[2]) * scale + lift_cm), yaw_deg)
                  for x, y, z in verts]
        placed = [(x + centre[0], y, z) for x, y, z in placed]
        print(f"walls: {(wx1 - wx0) * scale * sx:.1f} x {(wy1 - wy0) * scale * sy:.1f} cm (stretch {sx:.2f} x {sy:.2f}); "
              f"whole model {(hi[0] - lo[0]) * scale * sx:.1f} x {(hi[1] - lo[1]) * scale * sy:.1f} cm, "
              f"front reaches y={min(p[1] for p in placed):.1f} (plot front edge {centre[1] - fit[1] / 2:.1f})")
    elif fit and stretch_max > 1.0:
        sx = min(stretch_max, fit[0] / ((hi[0] - lo[0]) * scale))
        sy = min(stretch_max, fit[1] / ((hi[1] - lo[1]) * scale))
    if not (fit and walls):
        cx, cy = (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2
        ROOF_MIN_Z = ROOF_MIN_FRAC * (hi[2] - lo[2]) * scale + lift_cm
        placed = [turn(((x - cx) * scale * sx, (y - cy) * scale * sy, (z - lo[2]) * scale + lift_cm), yaw_deg) for x, y, z in verts]
        if fit:
            # Front (-Y here) flush with the front of the fit box, so the door stays just behind the base's step.
            centre = (centre[0], centre[1] - (fit[1] - (hi[1] - lo[1]) * scale * sy) / 2)
        placed = [(x + centre[0], y + centre[1], z) for x, y, z in placed]
    if sx != 1.0 or sy != 1.0:
        normals = [(x / sx, y / sy, z) for x, y, z in normals]
        normals = [(x / l, y / l, z / l) for x, y, z in normals for l in [max((x * x + y * y + z * z) ** 0.5, 1e-9)]]
    normals = [turn(n, yaw_deg) for n in normals]
    if mirror_y:
        # frameflag1: Unreal's OBJ import negates Y (a mirror), so write the mirror image and the game shows the model
        # as Meshy made it, not flipped. The face winding is reversed with it so the faces still point outwards.
        placed = [(x, -y, z) for x, y, z in placed]
        normals = [(x, -y, z) for x, y, z in normals]
        faces = ["f " + " ".join(reversed(f.split()[1:])) for f in faces]

    lines = [f"# Royal Claws {label} {name} (scripts/convert_meshy_model.py from {src.name})", f"o {label}{name}"]
    lines += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in placed]
    lines += uvs
    lines += [f"vn {x:.4f} {y:.4f} {z:.4f}" for x, y, z in normals]
    lines += faces
    dst.write_text("\n".join(lines) + "\n", encoding="utf-8")

    global PLACED_UV_TRIS
    PLACED_UV_TRIS = roof_uv_tris(placed, uvs, faces)

    tris = sum(len(f.split()) - 3 for f in faces)
    size = ((hi[0] - lo[0]) * scale * sx, (hi[1] - lo[1]) * scale * sy, (hi[2] - lo[2]) * scale)
    return len(placed), tris, size


# UV triangles (0..1, V up) of the faces whose centre is above ROOF_MIN_Z cm, from the last convert_mesh call.
PLACED_UV_TRIS: list[list[tuple[float, float]]] = []
ROOF_MIN_Z = 45.0
# tavern18: the roof starts at this share of the model's height (45 cm on the 116 to 122 cm tall tavern16 models), so
# --roof-tint finds the same texels at any size.
ROOF_MIN_FRAC = 0.38


def roof_uv_tris(placed: list[Vec3], uvs: list[str], faces: list[str]) -> list[list[tuple[float, float]]]:
    uv = [(float(u.split()[1]), float(u.split()[2])) for u in uvs]
    out: list[list[tuple[float, float]]] = []
    for f in faces:
        corners = [c.split("/") for c in f.split()[1:]]
        if any(len(c) < 2 or not c[1] for c in corners):
            continue
        z = sum(placed[int(c[0]) - 1][2] for c in corners) / len(corners)
        if z > ROOF_MIN_Z:
            out.append([uv[int(c[1]) - 1] for c in corners])
    return out


def tint_roof(
    img: Image.Image, target: tuple[int, int, int], kind: str = "shingle"
) -> tuple[Image.Image, int, tuple[float, float, float]]:
    """Recolour Maine's roof shingles so their average is target (sRGB 0..255), keeping the texture's light and shade.

    The roof is the texels that are both drawn on faces above ROOF_MIN_Z (so no ground-floor wood) and shingle-coloured:
    dark (value 0.08..0.36), not greenish (red >= green, blue >= green - 0.01, so the moss and leaves stay) and not
    strongly saturated (so the orange-brown timbers and the brick stay).

    tavern16, kind "thatch" (Persiana's Wine Salon): the straw is light and orange, so the roof is the upper texels that
    are warm (red >= green >= blue), fairly saturated (0.33..0.75, so the cream plaster stays), not brick-red (green at
    least 0.52 of red) and not dark (value 0.35..0.95). Some timber under the eaves is in that range too and darkens
    with the straw, which suits it. Each such texel is scaled channel by channel by
    target / (the roof's current average), and the mask is softened by a 1.5 px blur so the edges do not show.
    """
    import numpy as np

    size = img.size
    up = Image.new("L", size, 0)
    draw = ImageDraw.Draw(up)
    for tri in PLACED_UV_TRIS:
        draw.polygon([(u * size[0], (1.0 - v) * size[1]) for u, v in tri], fill=255)
    a = np.asarray(img.convert("RGB"), dtype=np.float32) / 255.0
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    hi, lo = a.max(-1), a.min(-1)
    sat = (hi - lo) / (hi + 1e-6)
    if kind == "thatch":
        gr = g / np.maximum(r, 1e-6)
        shingle = (r >= g) & (g >= b) & (sat > 0.33) & (sat < 0.75) & (gr > 0.52) & (hi > 0.35) & (hi < 0.95) & (np.asarray(up) > 0)
    else:
        shingle = (hi > 0.08) & (hi < 0.36) & (b >= g - 0.01) & (r >= g) & (sat < 0.45) & (np.asarray(up) > 0)
    if not shingle.any():
        return img, 0, (0.0, 0.0, 0.0)
    mean = a[shingle].mean(0)
    gain = (np.array(target, dtype=np.float32) / 255.0) / np.maximum(mean, 1e-3)
    tinted = np.clip(a * gain, 0.0, 1.0)
    w = Image.fromarray((shingle * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5))
    w = np.asarray(w, dtype=np.float32)[..., None] / 255.0
    out = a * (1.0 - w) + tinted * w
    was = (float(mean[0] * 255), float(mean[1] * 255), float(mean[2] * 255))
    return Image.fromarray((out * 255.0 + 0.5).astype(np.uint8)), int(shingle.sum()), was


def write_maps(args: argparse.Namespace, prefix: str) -> None:
    base = Image.open(args.base_color).convert("RGB")
    if args.roof_tint:
        target = tuple(int(v) for v in args.roof_tint.split(","))
        base, n, was = tint_roof(base, target, args.roof_kind)  # type: ignore[arg-type]
        print(f"roof: {n} texels, average {was[0]:.0f},{was[1]:.0f},{was[2]:.0f} -> {args.roof_tint}")
    if getattr(args, "shade", False) or getattr(args, "lights", False):
        import tavern_bake  # tavern18: needs trimesh and embreex (Python 3.12), see that file

        base = tavern_bake.bake(args, OUT / f"SM_{args.prefix}_{args.name}.obj", base,
                                OUT / f"SM_{args.prefix}_{args.name}_lights.txt" if args.lights else None, args.shade)
    base.save(OUT / f"{prefix}_D.png")

    r, g, b = Image.open(args.normal).convert("RGB").split()
    Image.merge("RGB", (r, ImageChops.invert(g), b)).save(OUT / f"{prefix}_N.png")

    size = (args.ms_size, args.ms_size)
    metal = Image.open(args.metallic).convert("L").resize(size, Image.Resampling.LANCZOS)
    smooth = ImageChops.invert(Image.open(args.roughness).convert("L").resize(size, Image.Resampling.LANCZOS))
    Image.merge("RGBA", (metal, metal, metal, smooth)).save(OUT / f"{prefix}_MS.png")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--name", required=True, help="model name, e.g. Maine (files are SM_RCTavern_<name>, T_RCTavern_<name>_*)")
    p.add_argument("--obj", type=Path, required=True)
    p.add_argument("--base-color", type=Path, required=True)
    p.add_argument("--normal", type=Path, required=True)
    p.add_argument("--metallic", type=Path, required=True)
    p.add_argument("--roughness", type=Path, required=True)
    p.add_argument("--width", type=float, default=260.0, help="longer footprint side in cm (default 260)")
    p.add_argument("--yaw", type=float, default=0.0, help="turn about Z in degrees after scaling (default 0)")
    p.add_argument("--centre", default="0,0", help="footprint centre X,Y in cm after turning (default 0,0)")
    p.add_argument("--roof-tint", default="", help="recolour the roof to this average sRGB colour, e.g. 60,36,22")
    p.add_argument("--roof-kind", choices=("shingle", "thatch"), default="shingle", help="which roof --roof-tint finds (default shingle)")
    p.add_argument("--prefix", default="RCTavern", help="asset prefix: SM_<prefix>_<name>, T_<prefix>_<name>_* (default RCTavern)")
    p.add_argument("--height", type=float, default=0.0, help="scale to this total height in cm instead of --width")
    p.add_argument("--mirror-y", action="store_true",
                   help="pre-mirror Y so Unreal's mirroring OBJ import shows the model unflipped (frameflag1)")
    p.add_argument("--fit", default="", help="tavern18: fit the footprint inside W,D cm with one scale (instead of --width)")
    p.add_argument("--stretch-max", type=float, default=1.0,
                   help="tavern19: with --fit, stretch the short side up to this factor so the walls reach the plot edge")
    p.add_argument("--fit-walls", action="store_true",
                   help="tavern22: with --fit, fit the walls to the plot and let front extras hang over the front edge")
    p.add_argument("--lift", type=float, default=0.0, help="tavern18: raise the model this many cm (onto the tavern base)")
    p.add_argument("--shade", action="store_true", help="tavern18: bake ambient occlusion and a little contrast into _D")
    p.add_argument("--lights", action="store_true", help="tavern18: write SM_<prefix>_<name>_lights.txt (lamp spots, game space)")
    p.add_argument("--ms-size", type=int, default=1024, help="MetallicSmoothness map size (default 1024)")
    args = p.parse_args()

    OUT.mkdir(exist_ok=True)
    cx, cy = (float(v) for v in args.centre.split(","))
    n_verts, n_tris, size = convert_mesh(
        args.obj, OUT / f"SM_{args.prefix}_{args.name}.obj", args.name, args.width, args.yaw, (cx, cy),
        args.height, args.mirror_y, args.prefix,
        tuple(float(v) for v in args.fit.split(",")) if args.fit else None, args.lift, args.stretch_max, args.fit_walls,  # type: ignore[arg-type]
    )
    write_maps(args, f"T_{args.prefix}_{args.name}")
    print(f"SM_{args.prefix}_{args.name}.obj: {n_verts} vertices, {n_tris} triangles, "
          f"{size[0]:.1f} x {size[1]:.1f} cm footprint, {size[2]:.1f} cm tall (Z-up, front facing -Y before --yaw)")


if __name__ == "__main__":
    main()
