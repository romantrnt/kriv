"""Generate the synthetic kriv material exchange fixture with Blender 4.5.

blender -b --python-exit-code 1 --python tools/qa/make_material_chair.py -- qt/examples/woven-chair.glb
"""
from math import sin, pi
from pathlib import Path
import sys

import bpy


def cloth_image(folder):
    size = 256
    image = bpy.data.images.new("Woven cotton · indigo and ochre", size, size)
    pixels = []
    for y in range(size):
        for x in range(size):
            u, v = x / size, y / size
            fibre = .78 + .13 * sin(x * pi / 3) * sin(y * pi / 4) + .08 * sin((x + 2 * y) * .071)
            if .18 < u < .32 and .08 < v < .87:
                color = (.82, .45, .16)
            elif .14 < u < .16 and .12 < v < .91:
                color = (.88, .77, .53)
            else:
                color = (.13, .43, .51)
            pixels.extend((*[min(1, fibre * c) for c in color], 1.0))
    image.pixels.foreach_set(pixels)
    image.filepath_raw = str(folder / "woven-chair-colour.png")
    image.file_format = "PNG"
    image.save()
    image.pack()
    return image


def material(name, color, roughness, image=None):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = (*color, 1)
    nodes = mat.node_tree.nodes
    shader = nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Roughness"].default_value = roughness
    if image:
        texture = nodes.new("ShaderNodeTexImage")
        texture.image = image
        mat.node_tree.links.new(texture.outputs["Color"], shader.inputs["Base Color"])
    return mat


def part(name, center, dimensions, radius, mat, tilt=0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=center)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = dimensions
    obj.data.materials.append(mat)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bevel = obj.modifiers.new("Soft corners", "BEVEL")
    bevel.width, bevel.segments = radius, 4
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    uv = obj.data.uv_layers.active
    for poly in obj.data.polygons:
        poly.use_smooth = True
        horizontal = abs(poly.normal.z) > .7
        for i in poly.loop_indices:
            p = obj.data.vertices[obj.data.loops[i].vertex_index].co
            uv.data[i].uv = (p.x / dimensions[0] + .5,
                             (p.y / dimensions[1] if horizontal else p.z / dimensions[2]) + .5)
    normals = obj.modifiers.new("Weighted normals", "WEIGHTED_NORMAL")
    bpy.ops.object.modifier_apply(modifier=normals.name)
    obj.rotation_euler.x = tilt
    return obj


def main():
    target = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
    target.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    cloth = material("Indigo weave", (.12, .40, .48), .9, cloth_image(target.parent))
    timber = material("Dark ash", (.23, .098, .041), .36)
    feet = material("Graphite feet", (.045, .053, .058), .55)
    items = [
        part("Seat pad", (0, -.01, .46), (.70, .64, .17), .075, cloth),
        part("Back pad", (0, .26, .78), (.69, .16, .52), .072, cloth, -.17),
        part("Seat frame", (0, .01, .34), (.73, .63, .095), .031, timber),
    ]
    for x in (-.37, .37):
        items.append(part("Arm", (x, .02, .64), (.092, .63, .093), .032, timber))
        for y in (-.252, .285):
            items.append(part("Post", (x, y, .33), (.048, .048, .64), .014, timber, .07 if y>0 else -.07))
            items.append(part("Glide", (x, y, .022), (.061, .060, .04), .012, feet))
    bpy.ops.object.select_all(action="DESELECT")
    for obj in items:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = items[0]
    bpy.ops.object.join()
    bpy.context.object.name = "Woven lounge chair"
    bpy.ops.export_scene.gltf(filepath=str(target), export_format="GLB", export_texcoords=True,
                              export_normals=True, export_materials="EXPORT")


if __name__ == "__main__":
    main()
