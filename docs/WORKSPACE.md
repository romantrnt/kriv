# Native workspace candidate

This branch starts at `94db2e6`. It keeps the kriv document, CADCraft controller, renderer and file format. The original working build is untouched. The separate appearance/i18n slice is `4a3190f`, integrated here with conflicts resolved in favour of the newer catalog, datums, motion, paint and renderer functionality.

## Editor structure

The native workspace bar selects Planning, Modeling or Materials in the same document. The editor header owns view navigation, actual plan overlay actions, placement policy and shading modes. Its lighting popup uses the same document lighting controller as Properties. Grid is available in both Plan and 3D. Construction axes are shown on the plan. The header shows the active placement policy. Free is the initial choice. Switch to Planner to snap and check fit. Press T in either policy for exact transforms in the chosen unit.

Labelled tools have their own scroll region above a resizable furniture library. Scene search and branch filters operate on the existing tree without deleting objects. Properties use an editor-local context rail. Printable canvas shortcuts yield to native text, number and search fields. The wall-paint palette opens only during active wall painting, and its native controls change the actual colour, diameter and opacity.

## Pinned upstream references and code boundaries

Blender `v4.5.3`, files under `scripts/startup/bl_ui/`:

- `space_view3d.py`, SHA256 `591d3ff8a68d607ae7e3a6dd16fac742ca7f7dd1520770bfd8b3bb3007ad97b3`
- `space_outliner.py`, SHA256 `2dada8141216b8729176091c735b1bc0ff6213f919cc8c9d24040e7b056e6e1f`
- `space_properties.py`, SHA256 `a8e40303d14c0eda692e3ecbfe439ef0a09243d21dd93b35620b11766f2bc10f`

Source: https://github.com/blender/blender/tree/v4.5.3/scripts/startup/bl_ui

All three carry `GPL-2.0-or-later`. They are used as a layout and behaviour reference: editor-local header, grouped shading and popovers, searchable filtered Outliner and contextual Properties rail. Python source is not vendored or executed by kriv. A direct transplant requires Blender RNA/bpy, context and operator registration; importing those dependencies would not provide autonomous Qt widgets. The Qt shell is an independent implementation bound to existing kriv actions. No Blender runtime is required by the shell.

Krita commit `5bb9beeeebf9bda4abf61a1c982dd4bea9fc4128`:

- The existing `KoTriangleColorSelector` files explicitly carry `LGPL-2.1-or-later`; the current QColor/Qt6 version remains an **adaptation**, not an unchanged donor. Source and replaceable shared-library provisions are retained under `qt/third_party/krita_triangle/`.
- `libs/ui/kis_popup_palette.cpp` carries `LGPL-2.0-only`, but depends on Krita canvas/resource/HDR services. Its whole implementation is not imported. The surrounding radial brush popup is new Qt code.
- The GPL HUD experiment remains in the source history and research folder. The 0.7.0 application builds its own swatches and links only the separate LGPL triangle adapter from Krita.

## Placement and motion

Choose Planner explicitly in the editor header. Changing workspaces keeps that choice.
Drag a lamp onto a flat table. Check the support name and elevation before releasing.
A Planner click on a visible native door opens or closes it if the swept area is free.
The Motion menu lists doors even when a near wall is hidden. Free allows deliberate
overlaps. T edits exact coordinates in both policies. G starts a move, X/Y/Z constrain
it, Enter commits and Esc cancels. The grid and navigator are viewport overlays.

## Verification scope

`kriv-qt --verify-workspace <directory> assets/demo.kriv` uses the ordinary entry and actual Qt input events on the public synthetic room. It edits a room dimension, selects an object, changes workspace and material, checks native popups, saves a distinct copy and obtains one real CPU-rendered PNG inside kriv. At 200% the same path also checks the translated PNG dialog with a small CPU render. The 320×200, 8-sample image is a functional test only, not a public quality example. Screenshots are real widget captures, not mockups.

Linux uses an isolated authenticated Xwayland session. The ordinary build has a local cache wrapper only in its ignored build folder: the existing CADCraft static library is reused after all three manifest/lock/adapter hashes match. No core source or ordinary Cargo build path is changed by that optimization. Windows runtime is not claimed. Advanced dialogs remain partly English; see INTERFACE.md for translation boundaries.

## Release blocker follow-up

The vertical Properties rail uses explicit square icon cells rather than an expanding horizontal-text-tab size hint. Standard property forms wrap labels above fields when space is limited; access stays vertical rather than clipping fields behind horizontal scrolling. The tools/library splitter keeps both areas reachable. Built-in furniture previews expose width, depth and height before placement; external models retain measured dimensions. Preview selection does not edit the scene or Undo.

Default built-in object labels are translated for display, with raw document names retained. The legacy Table label is translated only for the matching shipped seed ID/kind/name. Scene search accepts both displayed and raw names. Area values use the same locale-aware two-decimal format in Properties and the status bar. The main PNG dialog, progress and user-facing failures use embedded Qt translations; renderer diagnostics remain technical output.

In 3D Planner, click to select a lamp or a linked switch and drag to place it. Neither action switches the light. Alt-click toggles power without changing selection or camera. If the desktop reserves Alt-click, use the selected lamp’s switch or its context menu. The Item panel also exposes Light on in either policy. Operating a catalogue lamp changes its existing on/off field in one undo step and creates no motion binding. The focused public lamp fixture verifies on/off and pixels from one camera. It does not establish the private hall switch/lamp mapping.

`qt/tools/qa-workspace.py` uses only public examples, a disposable profile and its own authenticated display. It also provides a separate 1280×800, 128-sample CPU frame of the same public geometry/materials, with document lighting configured from the existing light-graph example and no image postprocessing. The quality image must be visually reviewed separately from its completion result.

`qt/bundle-local-linux.py` creates a new local Linux kit from the CMake install and the validated public 94db2e6 dependency template. Qt/plugins/translations, OCCT and Cycles are local to the kit. The launcher and ELF search paths must not require another checkout or `/mnt`. The recorded glibc baseline still limits Linux compatibility; Windows runtime is not claimed. Private apartments, HOZY data, personal profiles and launchers are excluded. The user's working build and shortcut are untouched.
