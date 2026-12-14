# Try the studio interaction branch

This is a candidate built on the released 0.7.0 document and editor. Use a copy of a public sample for testing. Old projects open without adding new fields. For new catalogue lights and textile behaviour use the candidate reader. Older builds may show just the mesh.

## Arrange a room

1. Open the furnished example. Go to 3D. Leave Free selected for unconstrained transforms, or pick Planner and By angle to work in a tight room.
2. Drag an armchair. Look at the floor outline and live angle. Roll the wheel while holding it, or hold Shift for one-degree steps. Release to commit or press Esc to cancel. Undo reverts the whole placement. A rug stays on the floor when dragged to a wall. Hold Alt and release the mouse on a clear face to hang the rug. Release Alt first to keep it on the floor.
3. Choose All walls to see the shell again. Shift+C toggles Section. Its handles can be put away without releasing the cut. Navigation preferences let you disable automatic reveal, change the wheel step or keep wheel zoom.
4. Click a light to select it. In 3D Planner, Alt-click toggles it, as does the selected lamp’s switch. An ordinary imported mesh only lights up after an explicit Attach light or a [validated library binding](behavior.md). A valid preview alone never changes behaviour.
5. Use Ctrl+D to move a copy of unlinked furniture. Esc discards the copy. Pick finish and Apply finish copy the colour multiplier and roughness without replacing geometry or importing images.

## Edit without leaving the document

- T opens tools for the current context. On a selected object use the rotation ring, X/Y/Z, Move or Exact. R toggles the rotation tool. Shift on the ring snaps to 15°. Ctrl+T opens exact transform.
- G moves a selected item in the 3D viewport. In Plan the default G draws a profile. Help → Controls edits command bindings. Axis locks, mouse gestures and Esc are contextual.
- Open a node editor again with its checked command to close it, or use the close button on its header. Ctrl+Shift+F temporarily hides surrounding panels.
- Paint → Paint wall side, click a face, then Paint → Wall canvas. Double-click at the pointer to choose a brush or colour. Wheel zooms the face, middle drag pans, Esc returns. The strokes belong to the same wall in 3D.

## Inspect light and render

Choose View → Window light to adjust the sun bearing, height, diameter and strength, sky fill, lamps, light from openings and exposure. Save copy retains a project look. Reset look returns to current defaults. The Solid workspace does not apply that lighting. F12 has an independent lighting selector.

Use a full package with the bundled CPU Cycles runtime. In this branch the runtime can send in-progress Combined pixels from the same render session. The preview uses a private temporary directory, with at most one waiting frame. The final PNG is committed separately. A full-buffer image above 16,777,216 pixels or split into tiles can show numeric progress only. The lightweight Qt check archive is not a full renderer distribution.

## Source boundaries

The flat wall editor, selection wheel, rotation dial and gesture handling are kriv code. It uses the existing [Krita popup extraction](../../qt/third_party/krita_popup/NOTICE.md), [colour selector](../../qt/third_party/krita_triangle/NOTICE.md) and [artwork](../../licenses/krita-icons/NOTICE.md). The brush engine belongs to kriv. The [renderer change](../../qt/render/progressive.patch) applies to the pinned standalone Blender Cycles source. No Blender window or executable plugin is required. The test room and woven chair are public project fixtures.
