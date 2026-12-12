# kriv · Qt desktop preview 2

This build opens the synthetic living room from kriv. Its menus, tools, view selector, inspectors and file dialogs use Qt Widgets. The Plan canvas stays full-width until the library or properties are opened. The view selector stays in the toolbar while dock widths change.

## Run on Linux x86-64

```sh
./run.sh
./run.sh measured-room.kriv
QT_FORCE_STDERR_LOGGING=1 ./run.sh --verify ./evidence
```

The archive uses the system Qt 6 runtime (Widgets, OpenGL Widgets, SVG, Test and the XCB or Wayland platform plugin). This binary was built on Arch Linux with Qt 6.11.2 and checked on that machine. Solid and Rendered need an OpenGL 3.3 core context. Plan works without it. The archive contains the application and synthetic sample. Build-time dependencies for other Linux distributions are CMake 3.21+, Ninja, a C++20 compiler, Qt 6.4+ development packages for the same components and OpenGL headers.

```sh
cmake -S qt -B /tmp/kriv-qt-build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/kriv-qt-build --parallel 4
/tmp/kriv-qt-build/kriv-qt
```

- **Plan** — `D` sketches a room and `P` sketches a partition. Enter or the first point closes a room. Click a finished dimension and press Enter to commit typed millimetres. A wall resize carries adjoining partition endpoints with it in the same Undo step and checks affected furniture before applying.
- **Openings and checks** — `O` places a door and `Shift+O` places a window. Click a wall to position the opening. Double-click an existing opening to edit or remove it. The Check menu shows the first door-sweep obstruction and floor cells reachable from a door at a chosen clear width. Passage uses a 150 mm grid, an axis-aligned clearance footprint and a nominal 1.8 m head height.
- **Assign a measurement** — select an exterior wall in Plan and press `M`. Enter or paste a reading in millimetres, preview the revised walls and apply. Editing the reading clears the preview. The dialog keeps the initial wall target.
- **Views and furniture** — `1` Plan, `2` Solid, `3` Rendered. Click visible furniture geometry to select it, left-drag to move it, right-drag to orbit and middle-drag to pan in 3D. `L` opens the searchable library and `I` opens the properties dock. Drag new furniture into either canvas. Placement snaps to 100 mm and checks the finished floor, partitions and other furniture. `F` fits the room.
- **Files** — Save, Discard and Cancel guard replacing an edited room. The application writes recovery snapshots separately from the original. After an interrupted session, launch without a file and choose Restore as unsaved copy. Save chooses where to write the restored room.

## Reused source and assets

The live Plan calls ports in `src/drafting.hpp`. The ports use the MIT option of CADCraft at `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0`. The [upstream NOTICE](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/NOTICE) covers the code. The MIT permission and copyright appear in `licenses/CADCraft-MIT.txt` in the archive. Source references:

- Orthogonal grid snap and geometric candidate ranking for endpoints, intersections, midpoints and projection. [engine/src/snap.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/engine/src/snap.rs)
- Projecting finished wall lengths onto dimension lines, fitting/detaching captions and breaking the line beneath the text. [render/src/dim/linear.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/render/src/dim/linear.rs)
- The architectural tick marks at dimension ends. [render/src/dim/arrowheads.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/render/src/dim/arrowheads.rs)
- The fivefold grid spacing as the canvas zooms. [ui-egui/src/canvas/grid.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/ui-egui/src/canvas/grid.rs)

kriv uses its own version 1 room model and Qt's painter and OpenGL APIs. CADCraft's curves, blocks, DWG import, general constraints and egui/wgpu integration stay in CADCraft. The 3D scenes use 15 original kriv catalog meshes from the Workbench synthetic GLB. `tools/bake_catalog.py` converts their positions, normals and material tints from the `Furniture_` groups into a resource. A bed has a local procedural mesh. No external scene content is needed.

Qt provides the actual desktop controls and event loop. The Plan painter, OpenGL renderer and model adapter are kriv implementations. The renderer replaces the Godot viewport for this trial. Embedding a foreign native window would tie the UI to platform-specific surface and input handling on Wayland. Rendering a second application's viewport offscreen would introduce a frame and event transport path on each edit. The original Godot release and separate Blender GLB render remain available in the Workbench review package. Qt does not ship Blender or GPL application source. Metuxa's GTK control code informed the use of system controls with explicit state and was not incorporated into Qt.

## Format and Blender

The Qt application opens and atomically saves version 1 `.kriv` documents. It retains untouched JSON fields and the original bytes of embedded assets. File → Import furniture GLB embeds one chosen static mesh root. Enter `0.010` for a source authored in centimetres. The renderer supports embedded triangle meshes with node transforms, normal and vertex color attributes and base material colors. UV texture sampling, skinning, animation, mesh compression and importing a whole GLB as an editable architectural room remain outside this preview.

File → Export Blender scene writes a standard GLB with separate architecture and furniture nodes, material colors, the current camera and punctual lights. Blender can import the file directly. The repository's `tools/render_in_blender.py` also renders it in a separate Blender process. No Blender source ships in the Qt package.

This preview accepts manual measurements in millimetres. Physical Bluetooth and larger GLB variants need hardware and compatibility testing. The earlier Workbench and its archived QA remain independent.

## Verify

`--verify` captures the live Qt widgets and renders, writes a synthetic measurement example and exports a furnished example to Blender GLB. It exercises Qt controls with keyboard and pointer events. It passes catalog MIME data through the real native canvas handlers and returns nonzero if an assertion fails. In addition, a separate normal-launch replay uses the compositor's input path to check the measured-room regression and furniture interaction. The Shader Editor itself is exercised separately with an installed Blender.
