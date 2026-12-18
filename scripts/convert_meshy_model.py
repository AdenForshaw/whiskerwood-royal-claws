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

  Portraits/SM_RCTavern_<Name>.obj    the mesh, one material, Z-up, centimetres
  Portraits/T_RCTavern_<Name>_D.png   base colour (sRGB)
  Portraits/T_RCTavern_<Name>_N.png   normal map with the green channel flipped: Meshy's maps are glTF (OpenGL, +Y),
                                      Unreal's are DirectX (-Y)
  Portraits/T_RCTavern_<Name>_MS.png  M_BaseShader's MetallicSmoothness: metallic in RGB, smoothness (1 - roughness)
                                      in alpha, as T_Mural_MatteMS (0, 0, 0, 51) is

Ambient occlusion: Meshy gives none, so the commandlet uses the murals' flat white T_Mural_WhiteAO.

Run from the repo root:
  python3 scripts/convert_meshy_model.py --name Maine --obj <meshy>/model.obj --base-color <meshy>/base_color.png \
      --normal <meshy>/normal.png --metallic <meshy>/metallic.png --roughness <meshy>/roughness.png
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path

from PIL import Image, ImageChops

OUT = Path(__file__).resolve().parent.parent / "Portraits"

Vec3 = tuple[float, float, float]


def to_z_up(x: float, y: float, z: float) -> Vec3:
    # A quarter turn about X: up (+Y) becomes +Z and the front (+Z) becomes -Y. A rotation, so the winding is kept.
    return (x, -z, y)


def turn(v: Vec3, yaw_deg: float) -> Vec3:
    c, s = math.cos(math.radians(yaw_deg)), math.sin(math.radians(yaw_deg))
    return (v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2])


def convert_mesh(
    src: Path, dst: Path, name: str, width_cm: float, yaw_deg: float = 0.0, centre: tuple[float, float] = (0.0, 0.0)
) -> tuple[int, int, Vec3]:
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
    scale = width_cm / max(hi[0] - lo[0], hi[1] - lo[1])
    cx, cy = (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2
    placed = [turn(((x - cx) * scale, (y - cy) * scale, (z - lo[2]) * scale), yaw_deg) for x, y, z in verts]
    placed = [(x + centre[0], y + centre[1], z) for x, y, z in placed]
    normals = [turn(n, yaw_deg) for n in normals]

    lines = [f"# Royal Claws tavern {name} (scripts/convert_meshy_model.py from {src.name})", f"o RCTavern{name}"]
    lines += [f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in placed]
    lines += uvs
    lines += [f"vn {x:.4f} {y:.4f} {z:.4f}" for x, y, z in normals]
    lines += faces
    dst.write_text("\n".join(lines) + "\n", encoding="utf-8")

    tris = sum(len(f.split()) - 3 for f in faces)
    size = ((hi[0] - lo[0]) * scale, (hi[1] - lo[1]) * scale, (hi[2] - lo[2]) * scale)
    return len(placed), tris, size


def write_maps(args: argparse.Namespace, prefix: str) -> None:
    Image.open(args.base_color).convert("RGB").save(OUT / f"{prefix}_D.png")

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
    p.add_argument("--ms-size", type=int, default=1024, help="MetallicSmoothness map size (default 1024)")
    args = p.parse_args()

    OUT.mkdir(exist_ok=True)
    cx, cy = (float(v) for v in args.centre.split(","))
    n_verts, n_tris, size = convert_mesh(
        args.obj, OUT / f"SM_RCTavern_{args.name}.obj", args.name, args.width, args.yaw, (cx, cy)
    )
    write_maps(args, f"T_RCTavern_{args.name}")
    print(f"SM_RCTavern_{args.name}.obj: {n_verts} vertices, {n_tris} triangles, "
          f"{size[0]:.1f} x {size[1]:.1f} cm footprint, {size[2]:.1f} cm tall (Z-up, front facing -Y before --yaw)")


if __name__ == "__main__":
    main()
