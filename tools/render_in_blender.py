"""Render a standard kriv GLB with an independently installed Blender.

blender -b -t 6 --python-exit-code 1 --python tools/render_in_blender.py -- --input room.glb --output room.png
"""
import argparse
import importlib.util
import json
import struct
from pathlib import Path
import sys

import bpy


def room_metadata(path):
    """Read kriv room metadata from a GLB header."""
    with path.open("rb") as source:
        header = source.read(20)
        if len(header) != 20:
            return {}
        magic, version, _, length, chunk = struct.unpack("<4sIII4s", header)
        if magic != b"glTF" or version != 2 or chunk != b"JSON" or length > 4_000_000:
            return {}
        data = json.loads(source.read(length))
    scenes = data.get("scenes", [])
    index = data.get("scene", 0)
    if not 0 <= index < len(scenes):
        return {}
    return scenes[index].get("extras", {}).get("krivRoom", {})


def attach_light_nodes(scene, room):
    graph = room.get("lightGraph")
    key = scene.objects.get("Daylight")
    if not graph or key is None or key.type != "LIGHT":
        return
    beside_renderer = Path(__file__).with_name("edit_light_in_blender.py")
    source_tree = Path(__file__).parent.parent / "qt" / "tools" / beside_renderer.name
    bridge = beside_renderer if beside_renderer.is_file() else source_tree
    spec = importlib.util.spec_from_file_location("kriv_blender_editor", bridge)
    editor = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(editor)
    editor.use_node_light(key.data, graph, legacy_nominal_lux=.08 if room.get("lighting") == 2 else 3)
    print(f"Built {len(key.data.node_tree.nodes)} native Blender light nodes from kriv", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--light-nodes", action="store_true", help="Rebuild the key light as a Blender node tree")
    parser.add_argument("--engine", choices=("workbench", "materials"), default="workbench")
    options = parser.parse_args(sys.argv[sys.argv.index("--") + 1 :])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(options.input.resolve()))
    scene = bpy.context.scene
    room = room_metadata(options.input)
    if options.light_nodes:
        attach_light_nodes(scene, room)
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
        background = scene.world.node_tree.nodes["Background"]
        if room:
            background.inputs["Color"].default_value = (.58, .65, .76, 1)
            background.inputs["Strength"].default_value = {1: .68, 2: .12}.get(room.get("lighting"), .55)
        else:
            background.inputs["Strength"].default_value = .36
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
