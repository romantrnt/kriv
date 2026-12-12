"""Render a standard kriv GLB with an independently installed Blender.

blender -b -t 6 --python-exit-code 1 --python tools/render_in_blender.py -- --input room.glb --output room.png
"""
import argparse
from pathlib import Path
import sys

import bpy


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--engine", choices=("workbench", "materials"), default="workbench")
    options = parser.parse_args(sys.argv[sys.argv.index("--") + 1 :])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(options.input.resolve()))
    scene = bpy.context.scene
    cameras = [obj for obj in scene.objects if obj.type == "CAMERA"]
    if not cameras:
        raise RuntimeError("The GLB needs a camera exported by kriv")
    scene.camera = next((obj for obj in cameras if obj.name.startswith("kriv_View")), cameras[0])
    for obj in scene.objects:
        if obj.name.startswith("Cutaway_"):
            obj.hide_render = True
    if options.engine == "workbench":
        scene.render.engine = "BLENDER_WORKBENCH"
        shading = scene.display.shading
        shading.light = "STUDIO"
        shading.color_type = "SINGLE"
        shading.single_color = (0.68, 0.70, 0.74)
        shading.show_cavity = True
        shading.cavity_type = "BOTH"
        shading.show_shadows = True
        shading.background_type = "WORLD"
        if scene.world is None:
            scene.world = bpy.data.worlds.new("Backdrop")
        scene.world.color = (0.10, 0.105, 0.11)
    else:
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        scene.cycles.samples = 12
        scene.cycles.use_denoising = True
        if scene.world is None:
            scene.world = bpy.data.worlds.new("Room ambient")
        scene.world.use_nodes = True
        scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.36
    scene.render.resolution_x = 1200
    scene.render.resolution_y = 900
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = str(options.output.resolve())
    bpy.ops.render.render(write_still=True)
    if not options.output.is_file():
        raise RuntimeError("Blender did not produce the requested PNG")


if __name__ == "__main__":
    main()
