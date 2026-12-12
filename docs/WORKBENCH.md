# Workbench candidate

The original Studio package is pinned at `8a3a3084378950a977f7db955e197984eb239170`. Its plan, snaps, dimensions, viewport, gizmo and sidebar were kriv implementations. It contained zero code from CADCraft or Blender. This workbench branch starts at that commit.

## CADCraft code used by the plan

The GDScript port in `src/cadcraft_drafting.gd` uses straight room geometry and screen-space drawing primitives. CADCraft commit `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0` reports `MIT OR Apache-2.0` in its workspace manifest. The three source files have no extra copyright or license header, and the upstream NOTICE covers the application code while singling out its branding and DWG dependency. The port uses the MIT option and retains the upstream copyright and full MIT terms in `licenses/CADCraft-MIT.txt`. [Workspace manifest](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/Cargo.toml), [upstream NOTICE](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/NOTICE).

| Upstream file and functions | Where they run in kriv |
| --- | --- |
| [engine/src/snap.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/engine/src/snap.rs), `finish`, `snap_score`, `grid_snap` | The running magnet ranks endpoint, midpoint and intersection hits, falls back to perpendicular on the segment under the cursor, then nearest where applicable. Typed dimensions and the measurement adapter still use kriv's metric model. |
| [render/src/dim/linear.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/render/src/dim/linear.rs), `prepare_linear`, `position_linear_text`, `draw_linear_lines` | The displayed dimensions project extension feet onto the dimension line, split the line around the measured text, and move a label outside a short segment. |
| [ui-egui/src/canvas/grid.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/ui-egui/src/canvas/grid.rs), `adaptive`, `grid_index_ranges`, Cartesian portion of `draw_grid` | The visible drafting grid coarsens with zoom and has bounded line counts, with major lines every five minor lines and heavier axes. Snap precision stays unchanged. |

The port omits spline and arc snapping, tangents, block transforms, general dimension styles, UCS rotation in the drawing UI, DWG input/output and the egui/wgpu renderer. Those require CADCraft's document, geometry or renderer types. The transferred code runs on the same 2D document and CanvasItem as kriv's wall outlines. No additional runtime is needed for the plan.

## Blender and application structure

The inspected Blender commit was `19b49268ac05cb5f3acdecb16927c0342a6836f8`. The source paths inspected were the Workbench engine and viewport shading panels, the navigation gizmo, and the SDNA/WM area layout implementation. They are GPL-2.0-or-later. The layout and navigation are embedded in Blender's area, region, gizmo and scene registry. kriv uses Godot-native MenuBar, Tree, TabBar, dock controls, and system file dialogs where supported. The viewport uses a neutral mode on the same 3D camera and geometry as its material mode. [Workbench engine](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/source/blender/draw/engines/workbench/workbench_engine.cc), [viewport shading panels](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/scripts/startup/bl_ui/space_view3d.py), [navigation gizmo](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/source/blender/editors/space_view3d/view3d_gizmo_navigate.cc), [area layout](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/source/blender/editors/screen/area.cc).

**File → Export Blender scene…** exports a standard GLB with separate objects, architectural meshes, camera and punctual lights. Blender can open it normally. Geometry marked with the `Cutaway_` prefix remains available in the file. The optional script hides those parts for the camera render. Procedural Godot materials export their base tint, roughness and emissive value. The parquet shader and other procedural patterns are rendered in kriv.

```sh
blender -b -t 6 --python-exit-code 1 --python render_in_blender.py -- --input room.glb --output room.png
```

Add `--engine materials` for a Cycles preview. This script runs inside the user's separately installed Blender through its Python API. Testing used Blender 4.5.15 LTS, build `5afeabba6097`. The archive contains kriv's export bridge and render script. No Blender source or executable ships inside it.

## Verify

```sh
./run.sh
./run.sh -- --workbench-qa --evidence-dir=/absolute/review/path
./run.sh -- --studio-qa --evidence-dir=/absolute/studio/path
./run.sh -- --smoke --evidence-dir=/absolute/legacy/path
```

Use Plan, Solid or Rendered on the viewport bar. The camera, selection and document survive the switch. The sidebar contains placed objects. Properties can be toggled, and the furniture drawer supports search and drag. Keys 1–3 switch the viewport; F3 opens walking view.

The targeted scenario delivers pointer and keyboard events to the application controls for Save/Discard/Cancel, numeric preview and invalidation, collision highlighting, wall-aware door sweep, and switching views. It also exports the furnished example to GLB. The old Studio workflow still verifies 10.64 m² at 200 mm and 9.99 m² at 300 mm. The DPI scenario runs on a separate Wayland compositor at 200%, with 1010 × 620 logical and 2020 × 1240 buffer pixels. Manual Bluetooth pairing is outside this candidate's tests.
