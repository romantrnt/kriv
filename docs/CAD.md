# Profiles, solids and STEP

Plan, the 3D viewport, Outliner and Properties share one scene. A room, its furnishings and exact bodies can coexist in a single .kriv document. Start in **File → New empty model** for work without a room. The regular room drawing, doorway, catalog and passage commands remain available on that document.

## Model a plate

The examples open on finished parts. `cad-plate.kriv` contains a 100 × 40 × 8 mm plate with a centred Ø10 mm through hole. `cad-angle.kriv` contains a 120 × 80 × 15 mm concave bracket with an off-centre Ø12 mm through hole. Start the exercise below from a blank model to see the width change from 80 to 100 mm.

1. Choose **Insert → Draw profile** or press **G**. Click a closed outline in Plan and press Enter. Hold Shift for orthogonal edges. Use the millimetre grid, geometric snaps and editable dimensions for the exact size. Draw the exercise outline at 80 × 40 mm.
2. Select the profile and press **E**. Extrude it by **8 mm**. The same object enters the 3D view and its feature list shows Sketch and Extrude.
3. Press **H**, set **10 mm**, and keep **Follow profile centre** checked. The hole follows the driving dimensions. Double-click the hole in Item → Features to change its diameter or placement, or to remove it. Turning off Follow profile centre fixes the hole at its current X and Y. Future changes to the profile leave the fixed coordinates in place.
4. Set Width to **100 mm** in Properties, or click its dimension in Plan. The sketch origin stays fixed and the hole centre moves from **40 to 50 mm**. The expected solid volumes are **24,971.681469** and **31,371.681469 mm³**. A width of **8 mm** makes the hole break through the side and leaves the 100 mm body intact. Undo and Redo change one committed feature at a time.
5. Use **Alt+O** for Model and Views. Double-click Plan, Perspective or Section in Views. Set the X section to **50 mm** to see the bore in the 100 mm plate. Select the body to see its visible outline and live Item properties. Press **.** to frame that object in Plan or 3D, including a small detail inside a room. Use the exact transform fields or drag to place it in the scene.
6. Save the .kriv and reopen it. Use **Ctrl+Shift+E** to export the selected solid as STEP. **Ctrl+Shift+I** imports one solid from STEP. A second example, `cad-angle.kriv`, uses a six-corner concave outline and an off-centre hole made with the same operations.

The viewport displays the evaluated B-rep as a mesh. STEP exports the analytical geometry. After importing, Plan shows the orthographic coverage of the tessellated B-rep. Selection uses the same covered area, including visible holes and concavities. Use GLB to render in Blender. The scene's lighting and the selected body's colour flow into this export. The native Blender light editor remains available with Shift+L.

## Modeling scope

The candidate supports one simple closed polygon per parametric body, two driving extents, an editable extrusion, and up to twelve circular through cuts. The polygon follows its stored proportions when its extents change. Profiles and operations are retained in the file. The current Undo stack is session-local. Imported STEP stores one embedded valid solid up to 4 MB and retains its placement and colour. STEP is a geometry exchange and carries no kriv feature list.

The general sketch constraint solver, arcs and splines, arbitrary feature graphs, fillets and multi-solid STEP assemblies are outside this slice. The section command clips the viewport. Export uses the complete solid.

Room-only .kriv version 1 documents retain their format. Adding CAD features creates a version 2 document. See [the format guide](FORMAT.md) for the schema.
