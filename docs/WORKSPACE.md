# Native workspace candidate

This branch starts at `94db2e6`. It keeps the kriv document, CADCraft controller, renderer and file format. The original working build is untouched. The separate appearance/i18n slice is `4a3190f`, integrated here with conflicts resolved in favour of the newer catalog, datums, motion, paint and renderer functionality.

## Editor structure

The native workspace bar selects Planning, Modeling or Materials in the same document. The editor header owns view navigation, actual plan overlay actions, placement policy and shading modes. Its lighting popup uses the same document lighting controller as Properties. Grid and construction-axis controls are enabled for Plan only. Planner snapping/fit checks and free placement remain distinct existing modes.

Labelled tools stay open above the furniture library. Scene search and branch filters operate on the existing tree without deleting objects. Properties use an editor-local context rail. Printable canvas shortcuts yield to native text, number and search fields. The wall-paint palette opens only during active wall painting, and its native controls change the actual colour, diameter and opacity.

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
- `libs/ui/widgets/kis_round_hud_button.h` and `.cpp` explicitly carry `GPL-2.0-or-later`. These two files are reused **unchanged** in `qt/third_party/krita_hud/`, with hashes, copyright, GPL text and one separate distance helper documented there. Their actual circular hit testing, hover and painting are used for the radial swatches.

The GPL HUD component makes a distributed combined candidate subject to GPL-3.0-or-later obligations (a permitted later version), not just the MIT notice of the original kriv files. This is an isolated local integration candidate. No public binary, project relicensing or publication is performed here. A release must explicitly resolve corresponding-source delivery and all notices.

## Verification scope

`kriv-qt --verify-workspace <directory> assets/demo.kriv` uses the ordinary entry and actual Qt input events on the public synthetic room. It edits a room dimension, selects an object, changes workspace and material, checks native popups, saves a distinct copy and obtains one real CPU-rendered PNG inside kriv. At 200% the same path is checked without duplicating the CPU render. Screenshots are real widget captures, not mockups.

Linux uses an isolated authenticated Xwayland session. The ordinary build has a local cache wrapper only in its ignored build folder: the existing CADCraft static library is reused after all three manifest/lock/adapter hashes match. No core source or ordinary Cargo build path is changed by that optimization. Windows runtime is not claimed. Advanced dialogs remain partly English; see INTERFACE.md for translation boundaries.
