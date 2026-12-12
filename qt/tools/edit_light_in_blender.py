"""Edit a kriv key light in Blender's native Shader Editor."""
import argparse
import json
from pathlib import Path
import sys
import uuid

import bpy
from mathutils import Vector


KINDS = {
    "ShaderNodeValue": "source",
    "ShaderNodeMath": "gain",
    "ShaderNodeBlackbody": "temperature",
    "ShaderNodeEmission": "output",
}


def use_node_light(light, graph, legacy_nominal_lux=None):
    nominal_lux = light.get("krivNominalLux", legacy_nominal_lux)
    if nominal_lux is not None:
        # Blender's glTF SPEC importer converts lux to Sun energy with 683.
        # Cycles multiplies Light.energy by the emission node's strength.
        light.energy = nominal_lux / 683.0
    light.color = (1, 1, 1)
    light.use_nodes = True
    return create_tree(light.node_tree, graph)


def create_tree(tree, graph):
    tree.nodes.clear()
    nodes = {}
    types = {kind: identifier for identifier, kind in KINDS.items()}
    for wire in graph["nodes"]:
        kind = wire["kind"]
        node = tree.nodes.new(types[kind])
        node["krivID"] = wire["id"]
        node.location = (wire["x"], wire["y"])
        if kind == "source":
            node.label = "Light energy"
            node.outputs[0].default_value = wire["gain"]
        elif kind == "gain":
            node.operation = "MULTIPLY"
            node.use_clamp = wire.get("clamp", False)
            node.inputs[0].default_value = wire.get("input", 1)
            node.inputs[1].default_value = wire["gain"]
        elif kind == "temperature":
            node.inputs["Temperature"].default_value = wire["kelvin"]
        else:
            node.label = "Room key light"
            node.inputs["Strength"].default_value = wire["gain"]
            node.inputs["Color"].default_value = (*wire.get("color", (1, 1, 1)), 1)
        nodes[wire["id"]] = node
    out = nodes["output"]
    color = graph["links"].get("color")
    if color:
        tree.links.new(nodes[color].outputs[0], out.inputs["Color"])
    for target, source in graph["links"].items():
        if target != "color":
            socket = out.inputs["Strength"] if target == "output" else nodes[target].inputs[0]
            tree.links.new(nodes[source].outputs[0], socket)
    output = tree.nodes.new("ShaderNodeOutputLight")
    output.location = out.location + Vector((235, 0))
    tree.links.new(out.outputs[0], output.inputs["Surface"])
    tree.nodes.active = out
    return nodes


def read_tree(tree):
    outputs = [node for node in tree.nodes if node.bl_idname == "ShaderNodeOutputLight" and node.is_active_output]
    if len(outputs) != 1 or not outputs[0].inputs["Surface"].is_linked:
        raise ValueError("Connect one Emission node to the active Light Output.")
    if any(socket.is_linked for socket in outputs[0].inputs if socket.name != "Surface"):
        raise ValueError("Light Output volume or displacement links are unsupported.")
    if any(link.is_muted or not link.is_valid for link in tree.links):
        raise ValueError("The graph contains a muted or invalid socket link.")
    active = outputs[0].inputs["Surface"].links[0].from_node
    if active.bl_idname != "ShaderNodeEmission":
        raise ValueError("Connect Emission directly to Light Output.")
    nodes = []
    ids = {}
    for real in tree.nodes:
        if real.mute:
            raise ValueError(f"Muted node '{real.name}' is unsupported.")
        if real.bl_idname == "ShaderNodeOutputLight":
            if real != outputs[0] or real.target != "ALL":
                raise ValueError("Use one Light Output with Target set to All.")
            continue
        kind = KINDS.get(real.bl_idname)
        if not kind or (kind == "gain" and real.operation != "MULTIPLY") or (kind == "output" and real != active):
            raise ValueError(f"'{real.name}' is outside the kriv light vocabulary. Use Value, Multiply, Blackbody and one Emission.")
        key = "output" if real == active else real.get("krivID")
        if not key or (key in ids.values()) or (real != active and key in {"output", "color"}):
            key = uuid.uuid4().hex
        ids[real] = key
        row = dict(id=key, kind=kind, x=round(real.location.x), y=round(real.location.y),
                   gain=1, kelvin=4700)
        if kind == "gain":
            if real.inputs[1].is_linked:
                raise ValueError("Connect Multiply's first socket and enter a factor in the second.")
            row["gain"] = real.inputs[1].default_value
            row["input"] = real.inputs[0].default_value
            if real.use_clamp:
                row["clamp"] = True
        if kind == "source":
            row["gain"] = real.outputs[0].default_value
        if kind == "temperature":
            if real.inputs["Temperature"].is_linked:
                raise ValueError("Enter the Blackbody temperature in kelvin directly.")
            row["kelvin"] = real.inputs["Temperature"].default_value
        if kind == "output":
            row["gain"] = real.inputs["Strength"].default_value
            if not real.inputs["Color"].is_linked:
                row["color"] = list(real.inputs["Color"].default_value)[:3]
                if not all(0 <= channel <= 1 for channel in row["color"]):
                    raise ValueError("Emission color channels must be between 0 and 1.")
        if not (0 <= row["gain"] <= 8 and 0 <= row.get("input", 1) <= 8 and 1800 <= row["kelvin"] <= 10000):
            raise ValueError("kriv light energies use 0–8 and temperatures use 1800–10000 K.")
        nodes.append(row)
    if len(nodes) > 24:
        raise ValueError("kriv can apply up to 24 key-light nodes.")
    links = {}
    for real, ident in ids.items():
        pairs = []
        if real.bl_idname == "ShaderNodeMath":
            pairs = [(ident, real.inputs[0])]
        if real == active:
            pairs = [("output", real.inputs["Strength"]), ("color", real.inputs["Color"])]
        for key, socket in pairs:
            if not socket.is_linked:
                continue
            source = socket.links[0].from_node
            allowed = {"ShaderNodeBlackbody"} if key == "color" else {"ShaderNodeMath", "ShaderNodeValue"}
            if source.bl_idname not in allowed:
                raise ValueError(f"'{source.name}' cannot feed the {socket.name} socket in kriv.")
            links[key] = ids[source]
    rows = {row["id"]: row for row in nodes}

    def energy(ident, visiting):
        if ident in visiting:
            raise ValueError("The key-light graph contains a cycle.")
        row = rows[ident]
        source = links.get(ident)
        if row["kind"] == "output":
            return energy(source, {ident}) if source else row["gain"]
        if row["kind"] == "source":
            return row["gain"]
        value = (energy(source, visiting | {ident}) if source else row["input"]) * row["gain"]
        return min(value, 1) if row.get("clamp") else value

    if energy("output", set()) > 12:
        raise ValueError("The key-light graph output exceeds kriv's energy limit of 12.")
    for real, key in ids.items():
        real["krivID"] = key
    return {"nodes": nodes, "links": links}


def reply(tree, destination):
    graph = read_tree(tree)
    scratch = destination.with_suffix(".tmp")
    scratch.write_text(json.dumps({"graph": graph}, separators=(",", ":")), encoding="utf-8")
    scratch.replace(destination)


def prepare(options):
    # kriv starts a dedicated process with --factory-startup. Resetting the
    # window manager here would drop the startup context on GUI sessions.
    for name in ("Cube", "Camera", "Light"):
        default = bpy.data.objects.get(name)
        if default is not None:
            bpy.data.objects.remove(default, do_unlink=True)
    bpy.ops.import_scene.gltf(filepath=str(options.input))
    light = bpy.data.objects.get("Daylight")
    if light is None or light.type != "LIGHT":
        raise RuntimeError("The kriv scene needs its Daylight object")
    for object_ in bpy.context.view_layer.objects:
        object_.select_set(False)
    light.select_set(True)
    bpy.context.view_layer.objects.active = light
    nodes = use_node_light(light.data, json.loads(options.request.read_text(encoding="utf-8")))
    return light, light.data.node_tree, nodes


def editor_ui(options, key_light, tree):
    class NODE_OT_kriv_apply_light(bpy.types.Operator):
        bl_idname = "node.kriv_apply_light"
        bl_label = "Apply to kriv"
        bl_description = "Apply this native Blender key-light graph to the room in kriv"

        def execute(self, _context):
            try:
                reply(tree, options.response)
            except (ValueError, OSError) as error:
                self.report({"ERROR"}, str(error))
                return {"CANCELLED"}
            self.report({"INFO"}, "Sent the key light to kriv")
            return {"FINISHED"}

    def apply_menu(menu, _context):
        menu.layout.separator()
        menu.layout.operator("node.kriv_apply_light")

    bpy.utils.register_class(NODE_OT_kriv_apply_light)
    bpy.types.NODE_MT_node.append(apply_menu)
    keys = bpy.context.window_manager.keyconfigs.addon.keymaps.new(name="Node Editor", space_type="NODE_EDITOR")
    keys.keymap_items.new("node.kriv_apply_light", "RET", "PRESS", ctrl=True, shift=True)
    window = bpy.context.window or bpy.context.window_manager.windows[0]
    area = max(window.screen.areas, key=lambda item: item.width * item.height)
    area.type = "NODE_EDITOR"
    area.ui_type = "ShaderNodeTree"
    area.spaces.active.shader_type = "OBJECT"

    def fit_nodes():
        bpy.context.view_layer.objects.active = key_light
        region = next((region for region in area.regions if region.type == "WINDOW"), None)
        if region is not None:
            with bpy.context.temp_override(window=window, area=area, region=region):
                bpy.ops.node.view_all()
        return None

    bpy.app.timers.register(fit_nodes, first_interval=0.35)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--request", type=Path, required=True)
    parser.add_argument("--response", type=Path, required=True)
    parser.add_argument("--fixture-gain", type=float)
    options = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    light, tree, nodes = prepare(options)
    if options.fixture_gain is None:
        editor_ui(options, light, tree)
    else:
        nodes["gain"].inputs[1].default_value = options.fixture_gain
        nodes["temperature"].inputs["Temperature"].default_value = 3150
        nodes["gain"].location.x += 56
        reply(tree, options.response)
        print("Applied native Blender Value, Multiply and Blackbody nodes in the integration fixture.", flush=True)


if __name__ == "__main__":
    main()
