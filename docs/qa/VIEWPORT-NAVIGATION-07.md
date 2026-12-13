# Viewport navigation and surface placement

Candidate based on application revision `31dc04e`. This does not replace the
published 0.7.0 packages, the Windows source line or the user's desktop launcher.
No private project or game asset is used.

## What was missing

- Native Grid (`5e10bcf`) only drove Plan. The 3D renderer never drew it.
- The original MIT Godot XYZ navigator (`src/navigation_gizmo.gd`) was not ported
  into the Qt viewport. This patch ports its projection and pointer behaviour
  independently into Qt; it contains no Blender code or artwork.
- The workspace shell (`8616543`) hid `viewport-toolbar` even while Toolbar was
  checked. The visible camera/move tools are restored.
- Native 3D furniture dragging preserved its old Y value and library placement
  always started on the floor. Automatic support placement is a missing feature,
  not a newly lost capability of 0.7.0.

## Ordinary route

Choose Planner in the editor header. In Planning, choose 3D from the existing view selector. Drag a lamp over the top
of a table. The footprint and wire volume show the destination before release;
the anchor and label identify the support and its height in millimetres. Release
once to commit. The full footprint must fit and ordinary collision validation
still runs. Esc cancels, and one Undo restores the complete drop.

Free is the initial policy. Dragging in Free moves in the camera plane without
floor/support snapping. G begins a move; X, Y or Z constrains it; Enter or click
commits, Esc cancels. T still opens exact Transform in either placement policy.
The header selector shows Free or Planner. Switching workspace preserves the chosen policy. Neither operation edits the document.

The existing Grid action now drives both Plan and the depth-tested 3D working
plane at the current construction elevation. It is also a visible header toggle.
XYZ is separate from shading: signed ends select orthographic views, another
aligned-axis click reverses the view, dragging orbits and Iso returns to
perspective. The left tools expose Move, Orbit, Pan and exact Transform; the
existing mouse/navigation preferences remain effective.

## Focused reproduction

Build the native target normally with Qt 6 and the documented OCCT/CADCraft
requirements, then run in an isolated profile:

```sh
./kriv-qt --verify-navigation /absolute/writable/evidence
```

This creates its own synthetic closed room and exercises the actual native
widgets with mouse/key events, records frames, checks preview/drop/Undo, Free
motion, signed views, grid framebuffer changes and save/reopen. It exports the
orthographic Cycles input but does not launch a costly CPU render. A display
server with OpenGL 3.3 is needed; `qt/tools/verify_headless.py` can provide Xvfb.

Support validation uses the same metre-based footprint and height bounds as
furniture collision checks. It is not mesh-level stable stacking or parenting:
move a supporting table separately and its lamp does not travel with it. Do not
claim arbitrary shelves, sloped surfaces or object physics. Free positioning and
exact Transform remain available for those cases. The navigator/working grid is
an editing overlay, not geometry added to GLB or the final render.

The existing renderer is `QOpenGLWidget`, not an OCCT AIS view. Replacing it with
AIS just to obtain a ViewCube would change the rendering pipeline; reusing the
project's existing MIT navigator avoids that unrelated migration. Native widgets
provide the camera tool states and pointer capture. Cycles' public camera socket
definitions were consulted for orthographic view-plane attributes; no Cycles
source was copied into this change.

## Local result for the standalone navigation patch before integration

The focused native scenario passed on Arch with Mesa llvmpipe LLVM 23.1.1 at
100% scaling in the English graphite theme. The actual feedback frame was
inspected: the lamp mesh, contact shadow, support anchor, outline and 750 mm label
are visible before release. The imported GLB path uses native Qt drag/drop
handlers; the test does not claim an additional physical-desktop XDND capture.
Saved data was reopened and compared exactly. The inside-camera navigator turns
without translating the eye or changing selection. No CPU rendering, Windows
build/runtime, RTX hardware or 200% DPI pass was performed for this patch.
