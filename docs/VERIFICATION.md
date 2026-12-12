# Verification

Release: 0.4.2-alpha. Godot 4.7.2.stable.official.ed1daf0bf, Linux x86_64, X11, Vulkan 1.4.351 Forward+, NVIDIA GeForce RTX 2060. The actual exported binary reports `debug_build:false`, title `kriv`. Automated runs used a 45 FPS cap and Dummy audio.

The exported executable's normal main scene passed 118 assertions, including real viewport mouse press/motion/release and physics picking. The scenario covers room creation, sofa/table placement, snapping/rotation, physical and visually hidden wall collision, exact sizes and A/B, a 1 m ruler, 80 cm passage, support height, undo/redo and save/open.

The product scenario creates a six-vertex irregular room, adds/edits/deletes/undoes a window, rejects overlapping openings without altering the document, and casts native physics rays through the window void and into the sill/lintel. It saves and reopens the room, rejects a malformed GLB, imports a valid model afterwards, deletes the source model and reopens its embedded copy. A complete room/window GLB in centimetres restores a 1.4 m window width and .85m sill.

A 90 cm door has no obstacle at 0° or 90° but intersects a 10×10 cm object at 45° when its footprint is x=.50–.60,z=.50–.60m. Moving it to x=1.00–1.10 clears the complete sweep; save/open retains the clearance and 90° pose. The solver uses .5° samples plus a conservative 4.027 mm displacement bound.

Visual review captures actual native viewport pixels. The inspector lies outside the scene region; cold/selected viewport aspects and horizontal camera FOV are recorded. Import/Save, failed-import feedback and successful saving were checked. Images are original application captures, not generated artwork.

## Run the checks

```sh
godot --headless --path . --editor --import --quit
godot --headless --path . --script tests/model_test.gd
godot --headless --path . -- --smoke --evidence-dir=/tmp/kriv-evidence
```

On the packaged Linux executable, use `./run.sh -- --smoke --evidence-dir=/tmp/kriv-evidence` for the graphical scenario and `./run.sh -- --review --evidence-dir=/tmp/kriv-review` for UI captures. Headless checks never claim a GPU image.

CI runs the model and scenario on Ubuntu 24.04 with a checksum-pinned official Godot download. Subjective mouse feel/audio, arbitrary large GLBs, long sessions, gamepad, other GPUs, Windows and macOS are unverified. The lighting is Godot SSAO/SSIL and original materials, not another engine's renderer. Camera parameters are independent tuning, not measured parity with a proprietary game.

The original navigation gizmo is synchronised with the camera. Native input tests click all six signed axes, check X-right/Y-up in front view and X-right/minus-Z-up in Plan, drag from Plan into Room view, and leave Inside correctly. Gizmo input cannot pick or move furniture. Godot coordinates remain Y-up; the floor is X/Z. Behaviour was informed by the official Blender 4.5 navigation source; no GPL code or Blender asset was copied. The control styles use original SVG/Theme resources, with compact 24px commands, distinct numeric fields and 14px checkboxes.

The isometric preset uses an orthographic diagonal view (I in Controls). The six signed-axis tests and right/up projection checks are separate. Clicking an already aligned centre to flip to its opposite is not yet implemented; reverse endpoints can be selected from an oblique view.

## 0.4.1 changes

The synthetic demonstration room is 29.56 m². The sofa corner and desk share original rounded furniture, two differently proportioned window units with profiled casing, curtains, crown trim, parquet and woven material shaders. Temporal antialiasing reduces screen-space noise. This is a visual iteration, not a claim of matching another game's renderer or timing. The room retains its full physical shell.

The existing inspector now accepts a perpendicular clearance from a selected exterior wall. Native mouse and keyboard events verified a 23 cm gap on imported furniture, one logical undo, redo and save/reopen; invalid input preserves the document. A complete mouse drag is one undo action, Escape restores the unfinished drag, and its footprint/support point appear before release. These are scripted input events through the actual release viewport, not a hands-on usability study.

The original mascot was drawn as SVG and checked at 16/32/48/96 px on light and dark backgrounds. The actual X11 window's 256×256 ARGB icon was read back and checked against the packed asset (opaque RGB and alpha match; transparent edge RGB is normalized by texture import). WM_CLASS is kriv. The Linux launcher uses that icon and is validated with desktop-file-validate.

## 0.4.2 interaction and geometry

The exported Linux release passed 118 assertions. Dragging from the catalog crosses the native root GUI into the 3D view, creates one temporary visual preview and commits one object/undo action only on a valid drop. The preview uses the same grid/wall snapping, surface placement and collision setting as moving furniture. Escape, outside-viewport and invalid drops create no object or undo entry. The ordinary catalog click and keyboard activation remain available. Native tests use Godot's input API and move the pointer inside their own window; they are scripted tests, not a hands-on usability claim.

The L outline (0,0),(4,0),(4,2),(3,2),(3,3),(0,3) has 11.00 m². Keyboard input changes both endpoints of the notch edge to Z=1.80. Applying geometry gives 10.80 m² and the adjacent edge becomes 1.20 m. The displayed area and plan dimensions, undo/redo and save/open were verified. Area means the polygon inside wall centre lines, without wall-thickness or partition deductions. Furniture/openings are retained by Apply geometry; intersecting changes are rejected. Create empty room is a separate explicit command in the same existing Room window.

In that same L room the scenario drops a floor lamp from the library, moves it, switches it with the interaction key, records its local light/shadow and reopens it switched on. The recording consists of actual native viewport frames, with a short first/last-frame hold; Dummy audio was used.

The headless CI exercises placement callbacks and document/history behaviour for catalog operations. It explicitly does not claim a native pointer, graphics or sound check. Native GPU and headless paths both passed locally. The viewport input surface is in the root GUI, while native 3D rendering uses a SubViewport; camera switches update their projection immediately to keep picking consistent.
