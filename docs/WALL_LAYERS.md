# Wall layers

This Qt candidate adds physical, ordered layers to each side of a room wall or
partition. The wall core remains `room.thickness`; a layer starts at the current
core/layer face and adds its own measurable volume. A material change alone does
not create a layer. The material stores an author name, sRGB colour and PBR
roughness. No external material or private-scene files are required.

## Edit

Use Insert → Wall layers. Select a wall and side, add rows, enter thickness in mm,
name the layer/material, and Apply. Rows run from the core outward. Move up/down
changes that physical order. A focused cell selects its row for moving/removal.
Apply commits the whole side as one Undo action. Reapplying unchanged data adds
no action. Invalid input reports an inline error and preserves the model.

Room side is the inward side of a perimeter wall, independent of contour
winding. Outer side is the opposite side. Partition Left/Right are relative to
its stored start-to-end direction. The editor has a safe empty state for a model
without room walls.

## Finished dimensions and floor area

Every physical room-side layer counts in the finished dimensions. The finished
perimeter offsets each core axis by half the core thickness plus the complete
inward stack. Outer-side layers do not reduce the room floor. Both sides of a
partition deduct their actual occupied floor footprint, excluding its door
threshold. Exterior door thresholds beyond the finished perimeter remain
excluded, consistently with the existing area definition.

For the tested 4 × 3 m centre-line room with a 200 mm core, the core-only finished
floor is 3.8 × 2.8 = 10.64 m². Adding 45 + 12.5 + 3 mm to one room-side wall makes
its adjacent finished depth 2739.50 mm and the floor 10.4101 m². A 30 mm outer
layer leaves that floor area unchanged. Furniture that would be crossed by a new
finish prevents the edit rather than being moved or hidden.

The Plan displays a horizontal section at 1000 mm. Layer boundaries, door cuts
and the window opening at that height come from the same geometric sections as
the 3D mesh. Layered finished dimensions display two decimal places in mm.

## Geometry

All layers currently span the wall's full height, from the room floor at Y=0 to
`room.height`. Each slab between opening sill/head elevations has closed polygon
footprints, extruded with side, top and bottom faces. Door and window apertures
cut every side layer. Sill and header portions remain solid. The jamb cuts expose
the ends of the layer stack. Frames use the width and centre of the full wall
assembly rather than staying buried at the old core width.

Core corners use mitered joins. Adjacent layer bands get disjoint coverage in
wall-index then core-to-surface order, so their volumes do not overlap and a
shared corner has one material owner. Partition ends are flat. Draw cutaways
remain a viewport concern; the stored room and exported mesh keep all walls.
The export carries the actual meshes and their materials through the existing
GLB path. The implementation does not add shader effects or another paint mode.

## Format version 5

The first nonempty stack edit upgrades a document to version 5. Older builds
that only accept versions 1–4 cannot open it. Existing files without layers keep
their version and contents when opened and saved. Construction datums remain
unchanged when upgrading a version 4 document.

`room.wallLayers` is optional. JSON distances are in metres; editor thicknesses
are in millimetres. Wall indices have the same meaning as opening wall indices:
perimeter edges first, then partitions. `positive` means Room side or partition
Left; `negative` means Outer side or partition Right.

```json
"wallLayers": [
  {
    "wall": 0,
    "side": "positive",
    "layers": [
      {
        "id": "board",
        "name": "Cladding",
        "thickness": 0.0125,
        "material": {"name": "Gypsum board", "color": "#c7bdb0", "roughness": 0.95}
      },
      {
        "id": "finish",
        "name": "Finish",
        "thickness": 0.003,
        "material": {"name": "Lime plaster", "color": "#768e8e", "roughness": 0.65}
      }
    ]
  }
]
```

A side has at most eight layers, each 0.5–200 mm thick, with a maximum total of
300 mm. The room supports 128 layers and 64 openings when layers are present.
IDs are unique across stacks. Names are trimmed single-line text up to 64
characters. Materials require a valid `#RRGGBB` colour and finite roughness from
0 to 1. Unknown walls/sides, duplicates, nonfinite dimensions, collapsing or
self-intersecting finished contours and excessively long corner joins reject
atomically. Collinear wall segments currently need matching layer depths at the
join. The editor applies one side at a time; it does not batch-edit such joins.

## Verify

Use the existing isolated Qt/OCCT/Eigen/Boost build configuration, as described
in [construction datum build instructions](DATUMS.md). No new dependency is added.
With runtime libraries available:

```sh
cmake --build build/layers --parallel 2
QT_QPA_PLATFORM=offscreen build/layers/kriv-qt --test-wall-layers evidence/layers-core
build/layers/kriv-qt --verify-wall-layers evidence/layers-native
```

CTest includes `wall-layers` and the previous `construction-datums` test. Both
return nonzero on failure. If an isolated OCCT prefix requires it, set
`LD_LIBRARY_PATH="$OCCT_PREFIX/lib:$LD_LIBRARY_PATH"` for these commands. Run
`cmake --install build/layers --prefix build/layers/stage` to prepare the existing
local `run.sh` entry point and its example files.

Tests measure each layer's volume after subtracting a door and window, inspect
voids/sills/headers, check disjoint corners and L-shaped contours, reverse the
room winding, exercise asymmetric partition layers, Undo/Redo, invalid imports,
legacy versions and reopen. The native replay types into the real Qt editor,
reorders rows, checks Plan and 3D, exports and re-reads GLB triangle geometry,
measures the exported layer volumes, and captures its own synthetic scene.

## Current limits

This is a full-height planar wall assembly slice. It does not model studs,
cavities, partial-height layers, membrane thicknesses below 0.5 mm, per-face UV
textures, reveal-wrapping details, curved walls, roofs, structural loads or
construction compliance. Corners use the deterministic material ownership above,
not a configurable join order. The geometry is an extruded mesh, not a new OCCT
feature type, and these architectural layers are not part of the CAD STEP export.
They are included in scene GLB and project files. Windows/macOS and physical
compositor input require separate verification. No GitHub publication or Windows
installer is produced by this slice.

All new implementation and fixtures are original MIT code/data using the
project's existing attributed vector helpers and existing rendering/export APIs.
