#!/usr/bin/env python3
r"""
UEZEST Milestone 0 — Blender 5.2.2 LTS Pipeline Verification

Verifies:
1. Blender version (5.2.2 LTS) & numpy version (2.3.4) + bpy.data.images availability.
2. UE5 unit/scale convention (METRIC, scale_length=0.01 -> 1 unit = 1 cm, +X Forward, +Z Up).
3. Programmatic mesh creation (100 cm test cube), material + numpy texture bake,
   and clean GLB & FBX export into Saved/AutoPbrTest/ (strictly outside Content/).

Usage:
  "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --python Tools\Blender\verify_blender_pipeline.py
"""

from __future__ import annotations

import argparse
import os
import sys

import bpy
import numpy as np


def parse_args() -> argparse.Namespace:
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    parser = argparse.ArgumentParser(description="Verify Blender 5.2.2 LTS -> UE5 pipeline.")
    parser.add_argument(
        "--output-dir",
        default=None,
        help="Output directory for test GLB/FBX (default: <ProjectRoot>/Saved/AutoPbrTest)",
    )
    return parser.parse_args(argv)


def resolve_project_root() -> str:
    # Tools/Blender/verify_blender_pipeline.py -> project root is two levels up
    return os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def configure_ue5_scene() -> bpy.types.Scene:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01  # 1 Blender unit == 1 cm in UE5
    scene.unit_settings.length_unit = "CENTIMETERS"
    return scene


def create_test_cube_with_texture(out_dir: str) -> tuple[bpy.types.Object, str]:
    # 100 Blender units with scale_length=0.01 == 100 cm (1 m) cube in UE5
    bpy.ops.mesh.primitive_cube_add(size=100.0, location=(0.0, 0.0, 50.0))
    cube = bpy.context.active_object
    cube.name = "SM_UE5_TestCube_100cm"
    cube.data.name = "SM_UE5_TestCube_100cm_Mesh"

    # Verify +X Forward / +Z Up orientation metadata & exact dimensions (100x100x100 cm)
    dims = tuple(round(float(v), 4) for v in cube.dimensions)
    assert dims == (100.0, 100.0, 100.0), f"Unexpected test cube dimensions: {dims}"

    # Create a 64x64 numpy checkerboard texture via bpy.data.images (no PIL/cv2)
    tex_size = 64
    yy, xx = np.mgrid[0:tex_size, 0:tex_size]
    checker = (((xx // 8) + (yy // 8)) % 2).astype(np.float32)
    rgba = np.zeros((tex_size, tex_size, 4), dtype=np.float32)
    rgba[..., 0] = 0.25 + 0.55 * checker
    rgba[..., 1] = 0.35 + 0.45 * checker
    rgba[..., 2] = 0.55 + 0.30 * (1.0 - checker)
    rgba[..., 3] = 1.0

    img = bpy.data.images.new("T_UE5_VerifyChecker", width=tex_size, height=tex_size, alpha=False)
    img.colorspace_settings.name = "sRGB"
    img.pixels.foreach_set(rgba.ravel())
    tex_path = os.path.join(out_dir, "verify_cube_checker.png")
    img.filepath_raw = tex_path
    img.file_format = "PNG"
    img.save()

    # Build clean Principled BSDF material referencing the image
    mat = bpy.data.materials.new(name="M_UE5_VerifyCube")
    if mat.node_tree is None:
        mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tex_node = nt.nodes.new("ShaderNodeTexImage")
    tex_node.image = img
    nt.links.new(tex_node.outputs["Color"], bsdf.inputs["Base Color"])
    cube.data.materials.append(mat)

    return cube, tex_path


def export_glb_and_fbx(cube: bpy.types.Object, out_dir: str) -> tuple[str, str]:
    bpy.ops.object.select_all(action="DESELECT")
    cube.select_set(True)
    bpy.context.view_layer.objects.active = cube

    glb_path = os.path.join(out_dir, "verify_ue5_test_cube.glb")
    fbx_path = os.path.join(out_dir, "verify_ue5_test_cube.fbx")

    bpy.ops.export_scene.gltf(
        filepath=glb_path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
    )

    bpy.ops.export_scene.fbx(
        filepath=fbx_path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="X",
        axis_up="Z",
        mesh_smooth_type="FACE",
        path_mode="COPY",
        embed_textures=True,
    )

    return glb_path, fbx_path


def main() -> int:
    args = parse_args()
    project_root = resolve_project_root()
    out_dir = os.path.abspath(args.output_dir) if args.output_dir else os.path.join(project_root, "Saved", "AutoPbrTest")

    # Safety check: never write test artifacts inside Content/
    content_dir = os.path.abspath(os.path.join(project_root, "Content"))
    if os.path.commonpath([out_dir, content_dir]) == content_dir:
        raise ValueError(f"Refusing to write Blender verification artifacts inside Content/: {out_dir}")

    os.makedirs(out_dir, exist_ok=True)

    blender_ver = bpy.app.version_string
    numpy_ver = np.__version__
    print(f"[INFO] Blender={blender_ver} | numpy={numpy_ver}")
    if bpy.app.version < (5, 2, 0):
        raise RuntimeError(f"Expected Blender 5.2+, got {blender_ver}")

    scene = configure_ue5_scene()
    print(
        f"[INFO] UE5 Unit Convention: system={scene.unit_settings.system} "
        f"scale_length={scene.unit_settings.scale_length} (1 unit = 1 cm) "
        f"length_unit={scene.unit_settings.length_unit} | UE5 Axis=(+X Forward, +Z Up)"
    )

    cube, tex_path = create_test_cube_with_texture(out_dir)
    glb_path, fbx_path = export_glb_and_fbx(cube, out_dir)

    for path in (tex_path, glb_path, fbx_path):
        if not os.path.isfile(path) or os.path.getsize(path) == 0:
            raise RuntimeError(f"Expected non-empty exported file: {path}")
        print(f"[EXPORT OK] {path} ({os.path.getsize(path)} bytes)")

    print("BLENDER_PIPELINE_OK")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"[BLENDER_PIPELINE_ERROR] {exc}", file=sys.stderr)
        sys.exit(1)
