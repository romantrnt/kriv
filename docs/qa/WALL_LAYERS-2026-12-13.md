# Physical wall-layer verification — 2026-12-13

Local branch `candidate/wall-layers`, based on accepted datum commit
`c388608f11bb389b4b68569c1a67f296336630d4`, in its own worktree.
No publication, Windows installer, private-scene data or changes to other worktrees.

## Verified results

All listed processes returned exit 0 on Linux x86_64:

| Entry point | Result |
| --- | --- |
| CTest `wall-layers` | 57 passed, 0 failed |
| CTest `construction-datums` | 49 passed, 0 failed |
| Installed `run.sh --verify-wall-layers` | 23 passed, 0 failed |
| Installed `run.sh --verify` | 111 passed, 0 failed |
| Installed `run.sh --verify-cad` | 67 passed, 0 failed |
| Installed `run.sh --verify-sketch` | 47 passed, 0 failed |

The layer core suite covers physical thickness/order, correct sides for both
contour windings, inward and outward stacks, mitered core corners, disjoint layer
coverage, concave L-shaped contours, actual finished perimeter/partition area,
furniture rejection, an edited window, Undo/Redo, atomic bad-file rejection and
versions 1–4 without inserted layer fields. Actual construction datums survive
the version 5 upgrade unchanged.

The native replay enters thickness/material values into Qt controls, moves rows
up and down, applies once, rejects a malformed material inline, exercises the
existing Fit room command, checks real GPU mesh creation, saves, undoes/redoes
and reopens. It also verifies the no-room empty state. The first replay exposed
an actual row-reorder error from retaining a QJsonValueRef during removal;
copying QJsonValue before modifying the array fixed it. The retained replay
checks both directions and stable, unique layer identities.

## Geometry example

The synthetic room is 4 × 3 m on core axes, 2.7 m high with a 200 mm core. Wall 1
has a 900 × 2100 mm door and a 1200 × 1100 mm window with 900 mm sill. Three room
side layers are 45 mm cladding, 12.5 mm plasterboard and 3 mm lime plaster.

- Core-only finished floor: 10.64 m².
- Layered finished depth: 2739.50 mm; finished floor: 10.4101 m².
- Net layer face after both apertures: 7.05 m².
- Physical layer volumes: 0.31725, 0.088125 and 0.02115 m³.

Those three volumes are independently integrated from the **exported GLB
triangles**, re-read through the existing importer. They match the section-model
volumes within 0.00001 m³, with triangle winding agreeing with outward normals.
The exported finish material retains its author name and roughness 0.65. This
checks actual mesh geometry rather than only a colour or pixel change.

## Native evidence

Ignored local paths under `evidence/wall-layers-native`:

- `01-layer-editor.png`: actual mm and material controls with the ordered stack.
- `02-plan-layers.png`: real section at 1000 mm, including layer cuts and 2739.50 mm dimensions.
- `03-room-layers.png`: native material preview after the existing Fit room command.
- `04-reopened-layers.png`: reopened whole room, door/window and physical wall stack.
- `05-layer-top-detail.png`: a pixel crop from the reopened native window showing the exposed stack.
- `native-layered-room.kriv`: self-contained authored project.
- `wall-layers.glb`: the actual exported geometry used by the volume checks.

Frames were opened and inspected. The first room created in an empty CAD model
retains that model's existing camera pitch; reopening uses the existing room
pitch. These are not a matched-camera before/after comparison. Camera behaviour
and shading algorithms were not changed for this feature.

GPU reported by this process: **NVIDIA GeForce RTX 2060/PCIe/SSE2**. The program
uses the existing OpenGL 3.3 native viewport. Toolchain: Qt 6.11.2, GCC 16.2.1,
OCCT 7.9.3, Eigen 3.4.0, existing Boost headers. Dependencies reused read-only;
build/install/evidence stay inside the separate worktree. No compiler warnings
in the final incremental build. `git diff --check` passed.

The replay uses Qt keyboard/button events in its own native window. It does not
establish physical compositor input or a human usability review. Windows/macOS,
full-height variations, wrapped reveals, membrane films below 0.5 mm, textures,
framing, configurable corner ownership, compliance and CAD STEP wall-layer
features are outside this slice. See [wall-layer semantics](../WALL_LAYERS.md).

## Reproduce locally

Configure with the existing isolated dependency prefixes described in
[build instructions](../DATUMS.md), then:

```sh
cmake --build build/layers --parallel 2
QT_QPA_PLATFORM=offscreen ctest --test-dir build/layers --output-on-failure
cmake --install build/layers --prefix build/layers/stage
KRIV_OCCT_LIBRARY_DIR="$OCCT_PREFIX/lib" build/layers/stage/run.sh \
  --verify-wall-layers evidence/recheck-layers
```

If needed, set `LD_LIBRARY_PATH="$OCCT_PREFIX/lib:$LD_LIBRARY_PATH"` for CTest.
Use the same installed `run.sh` with `--verify`, `--verify-cad` and
`--verify-sketch` to reproduce the existing regressions with supplied examples.
