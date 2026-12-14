# kriv 0.8.0 desktop

For the portable Arch x86-64 archive, extract the whole folder and start `./run.sh`. This edition includes Qt, CAD, Cycles and OpenImageIO, needs no FUSE and still requires a compatible host and graphics driver. [Package choices and checksums](../README.md#packages-and-platform-status)

The smaller Arch x86-64 review tarball and pacman package built by `qt/arch/package.sh` include the standalone CPU renderer. They use Arch system libraries. Install the following on a current, fully updated Arch installation with a working OpenGL driver.

```sh
sudo pacman -S --needed qt6-base qt6-svg opencascade openimageio opencolorio pugixml onetbb
```

Extract the tarball and run `./run.sh` in the extracted directory or install the matching package with `sudo pacman -U ./kriv-0.8.0-1-x86_64.pkg.tar.zst`. The menu entry is kriv. Check `ARCH-RUNTIME.txt` for build versions. The earlier local bundle made with `bundle-local-linux.py` also supplies private copies of runtime libraries and has a different dependency set. Ubuntu 24.04 is outside the binary target. Windows x64 is experimental.

**Ctrl+N** opens room presets and a blank model. Width and depth are inside measurements. Change the wall thickness without changing the requested finished area. **D** still draws a custom outline directly. **G** draws a CAD profile in Plan and moves the selection in 3D. Choose the header's Planner option to see proposed support height as you drag. A saved camera is optional and travels in the project file.

### Quick switches

**Alt+1** swaps Plan and the last 3D view. **Alt+2** switches Free and Planner. **Alt+3** compares the current view with Rendered. **Alt+4** hides or restores the handles of an active section. Toggle material, geometry and light nodes with **Shift+M**, **Shift+G** and **Shift+L**. Open **Help → Controls** to find a command by name or key, change either binding or filter for unassigned and modified actions. Check **Fixed gestures** for mouse and system actions that cannot be rebound. The existing single-key view selectors are still available.

### Placement and exact coordinates

**Arrange furniture** on the start screen opens Planner in the Rendered view. Press **Esc** or click outside the card to dismiss it instead. Opening a project directly skips the card. The default policy for new projects is **Free**. To start new projects in Planner, set **Preferences → Viewport → Initial furniture placement**. Use the header selector to switch between Free and Planner in the same view. Free allows overlapping objects and positions outside the room. Planner applies snapping and checks room boundaries and collisions. Hold **Ctrl** during a drag to move between grid lines. The floor or tabletop still supports the item and collisions still block the drop. Release **Ctrl** to snap again. Switching leaves geometry and undo history intact. Select an object and hold **T** for the action wheel. Point and release to choose, or release in the centre to cancel. Use **Ctrl+T** to set position, elevation and rotation in either mode. Lengths use the display units from Preferences. The input retains at least 0.1 mm of precision even when labels show fewer digits.

To space chairs along a counter, place two matching chairs in Planner and right-click the last one in the 3D view. **Continue row** uses the spacing you drew. Hover a count or use the arrow keys to preview up to 12 more chairs. Click or press Enter to place the row, Esc to leave it unchanged. A single Undo removes the run. The preview stops at a wall, door swing or obstruction. Try the same gesture with matching picture frames on one wall.

In Planner, try placing books on a tablecloth and a vase on the books. Move or turn the table and the stack follows. One Undo restores every level. A low ceiling or a blocked path at the destination can prevent the whole drop. Save and reopen the room to keep the links. In Free, moving a piece separates it from its support and leaves its own contents in place.

The wall palette uses two replaceable shared libraries. The Krita colour triangle uses LGPL-2.1-or-later. The single-row preset layout, image clipping and hit testing from [KisPopupPalette](third_party/krita_popup/NOTICE.md) use LGPL-2.0-only. The five CC0 thumbnails select kriv diameter and opacity settings. The host handles wall strokes, fill and window placement. Krita's paint engine and GPL HUD are excluded. The packaged Arch and Windows kits include the source for these components and a source archive for relinking. Other components keep
their individual notices under `licenses/` and corresponding source information
under `sources/`. Private projects and game catalogues are never included.



## Run on Linux x86-64

Extract the ZIP, then start kriv from that directory.

```sh
./run.sh
./run.sh measured-room.kriv
./run.sh light-graph-room.kriv
./run.sh cad-plate.kriv
./run.sh cad-angle.kriv
./run.sh cad-constrained.kriv
./run.sh mixed-constrained.kriv
./run.sh --version
./run.sh --revision
```

The development ZIP made by `qt/package-linux.sh` uses system Qt, OpenColorIO, OpenImageIO and OCCT, unless an OCCT bundle is supplied. It does not include standalone Cycles. Solid and Rendered require OpenGL 3.3 core. Check `BUILD.txt` before moving a development ZIP between systems.

A source build additionally needs Rust/Cargo (tested with 1.99.0; upstream CADCraft declares 1.95). The first build fetches pinned public CADCraft crates; Cargo.lock fixes their versions. A source build uses CMake 3.21+, Ninja, a C++20 compiler, OpenGL headers, Boost development headers, Qt 6.4+ development packages for Widgets, OpenGL Widgets, SVG and Test, OpenColorIO 2.4+ and OpenImageIO development packages, and Open CASCADE development libraries for modeling and STEP. From the source checkout, use the same packaging command as the CI workflow. It downloads a checksum-pinned Eigen 3.4.0 source archive. Set `KRIV_EIGEN_SOURCE` to its local path for an offline build.

```sh
./qt/package-linux.sh build/qt dist
```

The staged archive is `dist/kriv-qt-linux-x86_64.zip`.

## Desktop menu entry

`kriv.desktop` is an installation template. Running from the archive uses `./run.sh`. Keep the extracted binary and its library together. Install the icon and desktop file from the extracted directory.

```sh
data_dir="${XDG_DATA_HOME:-$HOME/.local/share}"
install -Dm644 kriv-mark.svg "$data_dir/icons/hicolor/scalable/apps/kriv-mark.svg"
install -Dm644 kriv.desktop "$data_dir/applications/kriv.desktop"
```

Set `Exec=` in the installed desktop file to the absolute path of this archive's `run.sh`, followed by `%f`. The desktop entry resolves `kriv-mark` through the icon theme.

## Room views and decor

Double-click the XYZ navigator or choose **View → Reset perspective** (Alt+0) to return from an axis view without reframing the room.

**Edit → Preferences → Controls.** Click either shortcut cell and press the combination directly. Esc cancels recording. Conflicts show in that row; click Apply to save both shortcuts. The system modifier is shown as Super on Linux and Windows on Windows, and stored as Meta in both profiles.

The editor header stays on one line. When a split is narrow, some selectors show just their current icon. Hover for the full name, or open the selector to see every choice. The wall selector beside Free and Planner applies only to the 3D editor. **By angle** keeps the customary camera cutaway. When the plan has named area zones or multiple enclosed regions, pick a target under **View → Focus on room** or double-click its entry under **Scene → Views**. Interior doors count as closed boundaries for finding rooms. Sight lines sample the selected floor. Very narrow, irregular areas can require manual adjustment. The editor does not infer walls from arbitrary GLB meshes. Expand **Room shell → Walls** or **Partitions** for individual visibility buttons. **All walls** temporarily ignores these hides.

In 3D, right-click a hidden piece in **Scene** and choose **Cut to selection**. The cut opens just in front of the object. Orbit, deselect or move the furniture: the plane stays fixed in the room. Choose **Edit cut** to adjust it, or **Shift+C** to go back to the previous wall view.

To start a section manually, press **Shift+C**. Drag the centre or arrow to translate along the normal. Drag the upper arc horizontally to turn and the side arc vertically to tilt. Hold Shift for 15° steps. Choose X, Z or Y for a perpendicular cut. **Exact** accepts angles in degrees and a signed offset in your current display units. **Flip** reverses the visible side. Turn off **Handles** to hide the guide and its grab points while keeping the cut. In Planner you can then drag a lamp onto a visible tabletop. **Alt+4** brings the handles back without moving the plane. **Reset** centres the section on the selected axis. Switching to All walls removes the clip. These actions stay outside document Undo, Plan and the exported scene. The ordinary exterior camera cutaway still applies to Cycles.

**Add a model pack.** Keep the JSON file together with its models and previews. Drop one local `kriv.asset-library` v1 JSON onto the Library panel or model browser, or choose **File → Open furniture library…**. Kriv remembers the location; it does not copy the folder or edit the room. If you move the pack to another computer, take the whole folder and open its JSON there. **File → Remove a furniture library…** unregisters the pack without deleting its files or placed furniture.

**Browse and edit models.** Open **File → Browse models…** (Ctrl+Shift+L) or the expand control next to the shelf categories. The browser has independent search, library and category filters. Search words match across names, tags and categories. Use the thumbnail slider or switch to a list. The preview uses the actual mesh; drag to orbit, Shift-drag to pan and scroll to zoom. Enter places the model using the scene's placement policy. For a wall-only item in Planner, drag from the quick shelf onto a wall.

Double-click a model or press **Ctrl+E**. The isolated editor starts with **Whole model** selected. Click a component in 3D or choose it in **Parts**. The editor groups connected triangles by material; it cannot infer a separate cushion on a welded single-material mesh. Fields use local X, Y (up), Z, millimetres and degrees. Drag an axis handle to translate, or drag the X/Y/Z label next to a field (Shift for fine adjustments, Ctrl for coarse, Esc to cancel). **Link** keeps size proportions. Add a box or cylinder, duplicate a part with Ctrl+D, hide it or remove it. **Original material** clears a colour override. Ctrl+Z and Redo affect the model, not the room. F in the viewport frames the model. Rebind library commands in **Preferences → Controls**. Common commands such as Duplicate and Undo follow your scene bindings, but operate on the model while the editor is open.

**Fit width.** On a multi-part model choose **Whole model → Size → Fit width**, then type a new X or drag the X label. A chair can grow from 832 to 952 mm: the seat and back widen by 120 mm while the legs and arms move 60 mm to each side. Each dashed guide shares the change equally. Use two for a two-seat sofa or three for a three-door sideboard. For a loose pillow crossing a guide, select it and check **Keep width** first. Undo restores the whole fit in one step. **Save copy** keeps the guides and fixed parts editable; neither appears as geometry in a placed model.

Guides act on part bounds, not joints. Hidden parts follow the fit too. Check the preview: welded parts, oblique pieces or unsuitable guides may require regular resizing. If a guide hits a part edge, misses every resizable part or the new size would reverse the part order at a guide, the editor keeps the previous size. Lights and catalogue textiles use regular resizing.

**Save copy** (Ctrl+S) creates a new identity in **My models**. **Save & place** (Ctrl+Enter) then inserts it. The local `models/` folder under Qt's application data directory contains `library.json`, thumbnails, independent editable `.krmodel` files and evaluated object-only GLBs. Each editable file contains its source mesh and a component recipe. Back up the entire folder to keep editing; a placed instance travels with its scene but does not require or include the recipe. Saving another copy never overwrites earlier models. The ordinary 20 MB GLB, 30 m object and 40 MB scene limits still apply.

**Quick shelf.** Use the grid button beside Search to switch between thumbnails and a compact list. Free, Planner, Plan and 3D keep your choice. Preferences → Libraries can set a fixed starting layout for new projects. The list shows width × depth × height beside each name when space permits. Visible imports are measured locally as you browse; unverified dimensions stay blank. Select an item for a larger preview and full measurements. If the manifest omits `preview`, the cube gives way to a cached 3D thumbnail after selection. Use **3D preview** to switch between the supplied picture and the live model. Drag an item into Plan or 3D. Under **Properties → Item** the available actions depend on the selection.

- A rug normally slides along the floor. In 3D Planner, hold **Alt** while dragging it onto a clear wall face, or choose a wall and **Hang on wall** for a rug or picture. A partition has two sides. A wall-mounted rug turns in the plane of its supporting face. **Lay on floor** returns the same rug to its previous position.
- **Mount on furniture.** In Planner, drag a wall fixture or a model with a flat mounting foot onto a solid vertical face. The ring marks the contact and normal. A red cross means the mount is blocked. For an ordinary imported model, try **Item → Move to surface…**. With wheel control enabled, roll while holding to adjust the gap by 1 mm, or hold Shift for 0.1 mm. Ctrl suspends in-plane grid snapping. **Item** lets you enter the exact position along the face, pin height and gap (0–25 mm). Move the support and the attachment follows. An empty shelf opening, a thin unsupported edge or an obstructed contact is not a valid mount.
- **Add tablecloth** fits a separate textile to the tabletop. It follows its support in Planner. The overhang is static, not a cloth simulation.
- **Add mattress** fits a pad to a bed or a sufficiently large horizontal face on an imported mesh.
- Right-click a wall face for **Paint this side…**. For wall decor, select a compatible item first and choose **Hang selected here** on the face.
- To swap furniture, select the old piece, right-click the new model in the quick shelf and choose **Replace selected item**. In 3D you can instead hold **Alt** while dragging the replacement from the shelf onto the old piece.
- For a Picture, choose a local JPEG or PNG of up to 8 MB and 24 megapixels. The long side is reduced to at most 1536 pixels. Fit adds a mat. Crop fills the opening from the centre. Save the project to embed the pixels. The 40 MB document limit still applies.

To line up an interior shot, focus the 3D view and press **Shift+F** or choose **View → Fly camera**. Look around with the mouse or arrow keys. **WASD** moves, **Q/E** lowers or raises the eye. The wheel adjusts speed and holding **Shift** speeds up movement. **Esc** restores the starting view. **Enter**, a left click or the same shortcut keeps the current view without editing the room. Press **F12** to photograph it. To keep the camera in the project, use **Save camera** and save the project.

**File → Render image… (F12)** opens Photo in the editor. The first image comes directly from the active camera, without the grid, selection outline or toolbars. Drag the frame to look around, scroll to change the lens, or use Reset camera. Daylight, Overcast, Evening and exposure trim are per-shot controls. **Save preview…** writes the current viewport-resolution PNG without a CPU job. **Render** runs Cycles on the same page with live progress, cancellation and a separate PNG destination. Advanced includes size, samples, threads, depth of field, ceiling and noise reduction. The quick preview does not simulate those ray-tracing effects. **Save camera** (or **Update camera**) records the framing and lens in the project as a single undoable edit. Save the project to keep it. **Use saved** recalls it for the shot; **Reset camera** returns to the entry view. Back to editor restores the working camera and selection even after recording a shot.

**Temporary render files.** If your system drive or temporary storage has a low quota, choose **Advanced → Temporary folder** and select an existing local directory on a drive with enough space. Each job uses a new private subfolder and removes it on completion, cancellation or failure. This setting lasts only until you leave Photo. Clear the field to use system storage. It does not change the PNG destination and is not written to your project or presets.

**Compare two lighting setups.** In Quick, choose Daylight and press **Pin A** to split the view. Change to Evening. **Compare A / B** hides or restores the split. The left half preserves the first image. The right half shows the current view. **Save preview…** saves the full current image, not the split. Comparison needs the same lens, camera and image size. **Replace A** starts a new comparison. The pin lasts for this Photo session, not the saved project.

**Render presets…** saves a named profile. Importing a matching name creates a numbered copy. Remove deletes only that local profile, not its JSON or project. Import a JSON preset using the chooser or drop it on the presets list, then explicitly Apply. Applying scene lighting is a single undoable edit. Presets do not contain the document, output path or camera position. Drop a furniture-library JSON into the quick shelf or the expanded browser instead. After Cycles finishes, **Save copy…** writes the displayed result at full resolution without running the renderer a second time.

**Lighting → Window light** combines light from plan windows with the existing lighting graph. The viewport approximates window fill and soft shadows. It shows up to eight direct lamp sources at a time, favouring visible light and the fixture in hand. The CPU render keeps all enabled lamps. Cycles uses rectangular light sources facing inward at up to eight windows and indirect light. Adjust exposure and the window and lamp multipliers. **Save copy** stores one set of these three numbers in this project. **Reset look** restores defaults. **Use copy** restores the saved numbers. Materials, nodes and per-lamp switches remain editable. Select Neutral or Window light on the F12 page for a single render without changing the scene.

## Controls

The left toolbar groups related tools. A small corner mark means more choices. Click the centre for the normal action. Press the corner, right-click or hold to see related tools. With a button focused, use **Alt+Down** or **Right** and the arrow keys, then **Enter**. **Esc** dismisses the menu.

- **Plan** — `D` sketches a room and `P` sketches a partition. Enter or the first point closes a room. Click a finished dimension and press Enter to commit typed millimetres. A wall resize carries adjoining partition endpoints with it in the same Undo step and checks affected furniture before applying.
- **Openings and checks** — `O` places a door and `Shift+O` places a window. Click a wall to position the opening. Double-click an existing opening to edit or remove it. The Check menu shows the first door-sweep obstruction and floor cells reachable from a door at a chosen clear width. Passage uses a 150 mm grid, an axis-aligned clearance footprint and a nominal 1.8 m head height.
- **Assign a measurement** — select an exterior wall in Plan and press `M`. Enter or paste a reading in millimetres, preview the revised walls and apply. Editing the reading clears the preview. The dialog keeps the initial wall target.
- **Views and furniture** — `1` opens the Plan. The editor selector or `Ctrl+1` returns to the last 3D view. The round buttons at the top right of the viewport choose Wireframe, Solid, Material Preview or Rendered. Material Preview adds local lamps to the studio light in Planner and keeps a fixed rig in Free. Rendered uses the room's lighting. Click a lamp to select it, or Alt-click it in Planner to toggle its light. Click visible furniture to select it, left-drag to move it, middle-drag to orbit and Shift+middle-drag to pan. Right-click for actions or to cancel an active move. `L` opens the library and `F` fits the room. Drag from the library into Plan or 3D. Planner applies snapping and checks fit against the room and furniture. Free allows overlaps.
- **Panels** — The three switches beside Render reopen Library, Scene and Properties independently. The tool strip follows the current editor. `Shift+T` toggles the left viewport tools, `N` (also `I`) toggles the right Properties panel, and `Alt+O` opens the Outliner. Selection is shared between Plan, 3D and the tree. Room, Item and Lighting tabs contain collapsible sections. Item transforms commit through the room's Undo history.
- **Files** — Save, Discard and Cancel guard replacing an edited room. The application writes recovery snapshots separately from the original. After an interrupted session, launch kriv normally or open the same saved file to see its recovery choices. Restore opens an unsaved copy. Later keeps the recovery copy and opens the requested file. Discard recovery removes the snapshot. Launch without a file to find an older snapshot or recover edits when the saved file has since changed.

## GLB furniture materials

Use **File → Import furniture GLB** to import `woven-chair.glb` into the current room. Material Preview and Rendered show its embedded weave. Select the item and use **Properties → Item → Material** to adjust Colour multiplier and Roughness or restore the source finish. Save as `.kriv` to keep the source asset with the room. **File → Export Blender scene** carries the material, mapped image and current placement, along with the room's parquet texture. [Supported material subset](../docs/MATERIALS.md)

## Exact drafting with CADCraft

**Insert → Exact drafting** creates analytic circles/arcs, cubic splines and reference dimensions in the normal Plan. Use the same menu or double-click an Outliner row to edit exact parameters; click lines to select and use ordinary Delete/Undo/Save. [Controls, real upstream calls and limits](../docs/CADCRAFT.md). The new definitions require .kriv version 4.

## CAD

Start with [the CAD workflow](../docs/CAD.md). **Place in room…** moves a selected solid onto the room floor while preserving its CAD features. In the extracted ZIP the guide is also available as `docs/CAD.md`. The Plan, scene, selection and history are shared with room objects. `cad-plate.kriv` opens on a 100 × 40 × 8 mm solid with a centred Ø10 mm bore. `cad-angle.kriv` opens on a finished concave bracket. For the complete 80-to-100 mm construction exercise, start with an empty model. Open `cad-constrained.kriv` for a six-edge profile with independently editable driving dimensions and a suppressible bore. `mixed-constrained.kriv` opens the bracket and a measured studio in one document. See [the sketch verification route](../docs/SKETCH.md).

## Reused source and assets

The new exact-drafting tools call the unmodified upstream Rust engine through `cadcraft/`; see [the integration](../docs/CADCRAFT.md). Existing room dimensions/grid still call the attributed ports in `src/drafting.hpp`. The ports use the MIT option of CADCraft at `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0`. The [upstream NOTICE](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/NOTICE) covers the code. The MIT permission and copyright appear in `licenses/CADCraft-MIT.txt` in the archive. Source references:

- Orthogonal grid snap and geometric candidate ranking for endpoints, intersections, midpoints and projection. [engine/src/snap.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/engine/src/snap.rs)
- Projecting finished wall lengths onto dimension lines, fitting/detaching captions and breaking the line beneath the text. [render/src/dim/linear.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/render/src/dim/linear.rs)
- The architectural tick marks at dimension ends. [render/src/dim/arrowheads.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/render/src/dim/arrowheads.rs)
- The fivefold grid spacing as the canvas zooms. [ui-egui/src/canvas/grid.rs](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/crates/ui-egui/src/canvas/grid.rs)

kriv uses its own versioned document model and Qt's painter and OpenGL APIs. CADCraft's curves, blocks, DWG import, general constraints and egui/wgpu integration stay in CADCraft. The 3D scenes use 15 original kriv catalog meshes from the Workbench synthetic GLB. `tools/bake_catalog.py` converts their positions, normals and material tints from the `Furniture_` groups into a resource. A bed has a local procedural mesh. No external scene content is needed.

Qt provides the actual desktop controls and event loop. The Plan painter, OpenGL renderer and model adapter are kriv implementations. The renderer replaces the Godot viewport for this trial. Embedding a foreign native window would tie the UI to platform-specific surface and input handling on Wayland. Rendering a second application's viewport offscreen would introduce a frame and event transport path on each edit. The original Godot release and separate Blender GLB render remain available in the Workbench review package. Qt does not ship Blender or GPL application source. Metuxa's GTK control code informed the use of system controls with explicit state and was not incorporated into Qt.

## Format and Blender

The Qt application opens and atomically saves version 1–5 `.kriv` documents. It retains untouched JSON fields and the original bytes of embedded assets. **File → Import furniture GLB** embeds one chosen static mesh root. Enter `0.010` for a source authored in centimetres. The renderer supports UV0 and embedded PNG or JPEG for base colour. See [material compatibility](../docs/MATERIALS.md) for fallback behaviour and limits.

### Edit lighting nodes

Open **Shading settings → Lighting nodes** in the 3D header (**Shift+L**) or **Properties → Lighting → Edit lighting nodes**. The dock stays beside the 3D view and switches it to Scene light. Drag node titles to move them. Edit Intensity, Temperature or Clamp directly inside the nodes; the toolbar also opens an optional inspector. Drag matching sockets to connect; drag an input cable away to disconnect. Colour sockets accept temperature nodes. Intensity sockets accept sources and gains. Cycles and incompatible types are rejected. Add source, gain or temperature nodes with the toolbar Add menu; the output node is retained.

Each mouse gesture or committed parameter edit is a document Undo step. The toolbar and **Ctrl+Z** use the same history as the room. Save the room normally; positions, links, values and Clamp reopen from the existing `lightGraph` JSON. Other room and graph fields are preserved. This editor is native Qt/C++ using the BSD-licensed QtNodes component; it does not start Blender or Python. The dock also has object material and geometry tabs. See [object nodes](../docs/OBJECT_NODES.md) for supported semantics and limits.

**File → Render image** uses the same evaluated LightGraph in standalone Cycles CPU. Supply the existing standalone runtime via `KRIV_CYCLES_RUNTIME` when running a development build. The viewport is interactive OpenGL; final lighting and tone mapping differ.

### Export a Cycles image

Use **File → Export Blender scene** and save as `room.glb` in the extracted directory. The GLB carries geometry, supported UV materials and textures, the camera, punctual lights and the room graph. This candidate exports calibrated light units and correctly oriented faces.

```sh
blender -b -t 4 --factory-startup --python-exit-code 1 \
  --python tools/render_in_blender.py -- \
  --input room.glb --output room-cycles.png --engine materials --light-nodes
```

Omit `--light-nodes` to render the evaluated glTF light. The helper defaults to Cycles materials. Choose `--engine workbench` for an untextured geometry check. Cycles and the Qt viewport use the same exported base-colour textures for the chair and parquet, with different lighting and tone mapping.

This preview accepts manual measurements in millimetres. Physical Bluetooth and larger GLB variants need hardware and compatibility testing. The earlier Workbench and its archived QA remain independent.

## Verify

`--verify` captures the live Qt widgets and renders, writes a synthetic measurement example and exports a furnished example to Blender GLB. It exercises Qt controls with keyboard and pointer events. It passes catalog MIME data through the real native canvas handlers and returns nonzero if an assertion fails. In addition, a separate normal-launch replay uses the compositor's input path to check the measured-room regression and furniture interaction. `--verify-light-nodes` tests the native dock, its document history, persistence and standalone CPU rendering on a public synthetic scene. Run `./run.sh --verify-cad ./cad-evidence` for the parametric Solid, STEP, section, reopen and mixed-scene checks.


### Construction axes and elevation levels (local candidate)

Insert → Construction axes and levels edits persistent named axes and levels in
millimetres. Visible axes snap the Plan drafting tools to their infinite lines
and crossings. A working level places new CAD profiles at its elevation; it does
not change the camera or move existing geometry. See [datum behaviour and tests](../docs/DATUMS.md).


### Physical wall layers (local candidate)

Insert → Wall layers edits ordered, named stacks by wall side. Thickness is in mm;
room-side layers affect finished dimensions and floor area. Door/window cuts,
Plan sections and 3D meshes share the same geometry. See [wall layers](../docs/WALL_LAYERS.md)
for the version 5 format, tests and limits.

When explicit `room.areaZones` are provided, the existing Room inspector separates
interior and balcony area from the unchanged finished-floor total. See
[explicit area data](../docs/AREA_ZONES.md); no classification is guessed from a
room's name or an expected apartment size.

The native final-render path applies the verified standalone PNG display transfer
once to both preview and saved output. See [runtime encoding](../docs/CYCLES_TRANSFER.md)
for calibration and custom runtimes that already emit sRGB.

## Appearance and editing

System follows desktop light and dark preferences. On Linux kriv checks the XDG Settings portal, then the Qt colour scheme where available, then the original palette. Choose Light or Graphite explicitly to pin a theme. The grid button in each node editor only changes its background. Overlays in the 3D header controls the modelling grid separately. Select a graph-driven item and use the Material nodes button in Properties to edit the source of its surface.
