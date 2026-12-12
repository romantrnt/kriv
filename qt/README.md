# kriv · Qt desktop slice

This build opens the synthetic living room from kriv. Its menus, tools, view selector, inspectors and file dialogs use Qt Widgets. The Plan canvas stays full-width until the library or properties are opened. The view selector stays in the toolbar while dock widths change.

## Run on Linux x86-64

```sh
./run.sh
./run.sh measured-room.kriv
QT_FORCE_STDERR_LOGGING=1 ./run.sh --verify ./evidence
```

The archive uses the system Qt 6 runtime (Widgets, OpenGL Widgets, SVG, Test and the XCB or Wayland platform plugin). This binary was built on Arch Linux with Qt 6.11.2 and checked on that machine. Solid and Rendered need an OpenGL 3.3 core context. Plan works without it. The archive contains the application and synthetic sample. Build-time dependencies for other Linux distributions are CMake 3.21+, Ninja, a C++20 compiler, Qt 6.5+ development packages for the same components and OpenGL headers.

```sh
cmake -S qt -B /tmp/kriv-qt-build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/kriv-qt-build --parallel 4
/tmp/kriv-qt-build/kriv-qt
```

- **Plan** — `D` to sketch a room, Enter or the first point to close it, `P` for a partition. Click a finished dimension and press Enter to apply the typed millimetres. Escape cancels the editor. Drag with the right or middle button to pan, scroll to zoom.
- **Views** — `1` Plan, `2` Solid, `3` Rendered. Right-drag to orbit in 3D, middle-drag to pan. The two 3D views share a camera and all views share the selection. `F` fits the room.
- **Furnish** — `L` opens the searchable inventory, `I` opens the context for the room and current selection. Drag an item onto either canvas. An item preview snaps to 100 mm and signals when the placement crosses a wall or collides with furniture. A partition across an existing piece is rejected before adding an undo entry.
- **Save** — the version 1 `.kriv` document is written atomically. Save, Discard, and Cancel guard replacement of a modified room. Workbench can open the Qt example. Open the shipped file or use File → Open example to return to the original synthetic room.

## Reused source and assets

The live Plan calls three ports in `src/drafting.hpp`. The ports use the MIT option of CADCraft at `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0`. The [upstream NOTICE](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/NOTICE) covers the code. The MIT permission and copyright appear in `licenses/CADCraft-MIT.txt` in the archive. Source references:

- Orthogonal grid snap and geometric candidate ranking for endpoints, intersections, midpoints and projection. [engine/src/snap.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/engine/src/snap.rs)
- Projecting finished wall lengths onto dimension lines, fitting/detaching captions and breaking the line beneath the text. [render/src/dim/linear.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/render/src/dim/linear.rs)
- The fivefold grid spacing as the canvas zooms. [ui-egui/src/canvas/grid.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/ui-egui/src/canvas/grid.rs)

kriv uses its own version 1 room model and Qt's painter and OpenGL APIs. CADCraft's curves, blocks, DWG import, general constraints and egui/wgpu integration stay in CADCraft. The 3D scenes use 15 original kriv catalog meshes from the Workbench synthetic GLB. `tools/bake_catalog.py` converts their positions, normals and material tints from the `Furniture_` groups into a resource. A bed has a local procedural mesh. No external scene content is needed.

Qt provides the actual desktop controls and event loop. The Plan painter, OpenGL renderer and model adapter are kriv implementations. The renderer replaces the Godot viewport for this trial. Embedding a foreign native window would tie the UI to platform-specific surface and input handling on Wayland. Rendering a second application's viewport offscreen would introduce a frame and event transport path on each edit. The original Godot release and separate Blender GLB render remain available in the Workbench review package. Qt does not ship Blender or GPL application source. Metuxa's GTK control code informed the use of system controls with explicit state and was not incorporated into Qt.

## Scope of the migration

The section tested covers opening the furnished example, drawing from points, 200 and 300 mm wall thickness, finished dimensions, placement, collision rejection, the three views, light presets and reopening. Existing doors, windows and partition openings are retained in the document and drawn on plan. Adding/editing openings, the passage and door sweep tools, recovery autosave, embedded GLB geometry rendering, Blender export and the measurement inbox still need migration before Qt can replace Workbench. An embedded asset is preserved in the file. The current Qt viewport uses a proxy for unknown object types. The independent Workbench observations from Astra still apply to that separate build.

`--verify` captures the live widgets and viewport using the supplied directory. It uses QtTest keyboard/pointer input to activate widgets and the native canvas handlers. Catalog drag-enter, move and drop use the actual MIME type and are injected into the canvas through Qt. This checks placement without automating a compositor-seat drag. The command returns nonzero on a failed check.
