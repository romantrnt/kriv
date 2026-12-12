#!/usr/bin/env python3
"""Bake kriv's generated catalog meshes from the Workbench synthetic example GLB."""
import argparse
import json
import math
from pathlib import Path
import struct


def accessor(model, data, index):
    access = model["accessors"][index]
    view = model["bufferViews"][access["bufferView"]]
    width = {"SCALAR": 1, "VEC3": 3}[access["type"]]
    code = {5121: "B", 5123: "H", 5125: "I", 5126: "f"}[access["componentType"]]
    layout = struct.Struct("<" + width * code)
    offset = view.get("byteOffset", 0) + access.get("byteOffset", 0)
    stride = view.get("byteStride", layout.size)
    return [layout.unpack_from(data, offset + i * stride) for i in range(access["count"])]


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def rotate(vector, q):
    axis, w = q[:3], q[3]
    first = cross(axis, vector)
    second = cross(axis, first)
    return tuple(x + 2.0 * (w * a + b) for x, a, b in zip(vector, first, second))


def instance_matrix(node, position, normal):
    if "matrix" in node:
        matrix = node["matrix"]
        columns = [matrix[i:i+3] for i in (0, 4, 8)]
        cofactors = [cross(columns[i-2], columns[i-1]) for i in range(3)]
        determinant = sum(a*b for a,b in zip(columns[0], cofactors[0]))
        placed = [matrix[12+i] + sum(column[i]*value for column,value in zip(columns,position))
                  for i in range(3)]
        inverse_normal = [sum(column[i]*value for column,value in zip(cofactors,normal))/determinant
                          for i in range(3)]
        return placed, inverse_normal
    translation = node.get("translation", [0, 0, 0])
    scale = node.get("scale", [1, 1, 1])
    rotation = node.get("rotation", [0, 0, 0, 1])
    placed = rotate([x * s for x, s in zip(position, scale)], rotation)
    inverse_normal = rotate([x / s for x, s in zip(normal, scale)], rotation)
    return [x + y for x, y in zip(placed, translation)], inverse_normal


def catalog_buffers(glb, sample):
    size, kind = struct.unpack_from("<I4s", glb, 12)
    if glb[:4] != b"glTF" or kind != b"JSON":
        raise ValueError("Expected a kriv GLB")
    model = json.loads(glb[20:20+size])
    binary = glb[size+28:]
    nodes = {node.get("name"): node for node in model["nodes"]}
    assets = {}
    for item in sample["objects"]:
        kind = item["kind"]
        if kind in assets:
            continue
        source = nodes.get("Furniture_" + item["id"])
        if source is None:
            continue
        data = bytearray()
        angle = math.radians(item["angle"])
        c, s = math.cos(angle), math.sin(angle)
        center = (item["x"], item["y"], item["z"])
        dimensions = (item["w"], item["h"], item["d"])
        for child in source.get("children", []):
            node = model["nodes"][child]
            if "mesh" not in node:
                continue
            for mesh in model["meshes"][node["mesh"]]["primitives"]:
                attributes = mesh["attributes"]
                positions = accessor(model, binary, attributes["POSITION"])
                normals = accessor(model, binary, attributes["NORMAL"])
                pairs = [instance_matrix(node, p, n) for p, n in zip(positions, normals)]
                material = model["materials"][mesh["material"]]
                rgb = material.get("pbrMetallicRoughness", {}).get("baseColorFactor", [1,1,1,1])[:3]
                emissive = max(material.get("emissiveFactor", [0,0,0]))
                for (index,) in accessor(model, binary, mesh["indices"]):
                    position, normal = pairs[index]
                    x, y, z = [v - origin for v, origin in zip(position, center)]
                    nx, ny, nz = normal
                    local = (c*x-s*z, y, s*x+c*z)
                    local_normal = (c*nx-s*nz,ny,s*nx+c*nz)
                    unit_coordinates = [a / b for a,b in zip(local,dimensions)]
                    baked_normal = [a * b for a,b in zip(local_normal,dimensions)]
                    magnitude = math.sqrt(sum(v*v for v in baked_normal)) or 1
                    data.extend(struct.pack("<10f", *unit_coordinates,
                                            *(v/magnitude for v in baked_normal),
                                            *rgb, 2.0 if emissive > .01 else 0.0))
        if data:
            assets[kind] = data
    return assets


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("glb", type=Path)
    parser.add_argument("sample", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    meshes = catalog_buffers(args.glb.read_bytes(), json.loads(args.sample.read_text()))
    if len(meshes) < 12:
        raise ValueError("Furnished kriv example was incomplete")
    with args.output.open("wb") as output:
        output.write(struct.pack("<4sI", b"KRV1", len(meshes)))
        for label, buffer in sorted(meshes.items()):
            ascii_label = label.encode("ascii")
            output.write(struct.pack("<BI", len(ascii_label), len(buffer)//40))
            output.write(ascii_label)
            output.write(buffer)
    print(f"{len(meshes)} original catalog meshes, {args.output.stat().st_size} bytes")


if __name__ == "__main__":
    main()
