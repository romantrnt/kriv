# Sketch constraints and feature history

The comparison starts at `0.6-cad-candidate.2` (`bdf0cab`). The room and body already share one document, selection and undo stack.

| Workflow | Working at the baseline | Gap addressed here or left for a later package |
| --- | --- | --- |
| Sketch and dimensions | CADCraft-derived endpoint, midpoint, intersection and nearest-point snaps, orthogonal grid and dimension ticks. Room dimensions and polygon width and depth accept typed values. | Editable geometric and driving constraints on a closed line profile. Independent construction geometry, arcs and splines remain outside this slice. |
| Solid modeling | Open CASCADE profile extrusion, editable through holes and exact B-rep geometry. | Retain and rebuild downstream features against a changed sketch. Expose an editable feature stack. Multiple profiles per body, references across bodies and edge features remain open. |
| Scene assembly | Move and rotate furniture and CAD bodies in one scene. Keep placement, collision checks, view and selection. | Assembly mates, reusable subassemblies and joint motion remain open. |
| Drawings and sections | Plan, 3D views and interactive sections share the same model. Imported STEP projects its actual silhouette into Plan. | Drawing sheets, section annotations and drawing export remain open. |
| Exchange | Parametric `.kriv`, single-solid STEP, GLB and Blender scene exchange. | STEP preserves the solid. Constraints and feature history travel in `.kriv`. |
| Materials, light and render | Native viewport and real Blender Shader Editor and Cycles through a separate process. The editable subset covers the existing key light graph. | General material graph authoring and arbitrary Blender graph roundtrip remain open. |

See [third-party notices](../THIRD_PARTY_NOTICES.md) for the actual code and assets reused.

## Try the mounting bracket

1. From the extracted Linux ZIP, run `./run.sh cad-constrained.kriv`. Click the bracket in Plan, or select it in Outliner. Press **.** with the CAD body selected to frame it. Press **K** or open **Sketch** under **Item → Features**. The supplied profile has 11 constraints and zero remaining degrees of freedom.
2. On the Plan drawing or in the constraint editor, edit **E1 Length** from 120 to 140 mm. In the editor, select the row, type the value, click **Update row**, then **Apply**. An individual edit on the Plan commits with **Enter**. The return stays 55 mm and the bore stays at X=22, Y=54 mm from the original sketch datum. The solid changes from **98,428.540** to **108,928.540 mm³** with an unchanged 80 mm height in Plan and 15 mm extrusion.
3. Undo and Redo once. Try reducing the 55 mm return on **E5** to 25 mm. The sketch has a solution, but the through hole intersects the new edge; the last valid solid stays in the document. Close the dialog, open **Through hole 1** in **Features**, then choose **Suppress hole**. The solid volume rises to **110,625 mm³**. Save as a copy, reopen and open **Through hole 1** again to resume it.
4. **File → Export selected solid as STEP** exports the active result. Open the STEP separately to inspect its geometry. **File → Save As** writes the editable parameters and operation state into a `.kriv` copy.

For a new sketch, choose **File → New empty model**, then **G**, draw a closed polygon and press **Enter**. Open **Sketch constraints** with **K**. Click an edge in the diagram to target it. For a two-edge relationship, Shift-click its second edge. **Fix vertex** addresses a numbered vertex. The solver offers horizontal, vertical, length, parallel, perpendicular, equal length and fixed-coordinate constraints on straight edges with shared endpoints. Underconstrained sketches report their remaining degrees of freedom and can be used. Redundant and inconsistent rows must be removed or corrected before applying. **E** opens extrusion and **H** adds a through hole after extrusion. Feature history supports editing the sketch and extrusion and editing, suppressing or resuming individual through holes. Operations replay in stored order.

Run `./run.sh mixed-constrained.kriv` to open the same bracket alongside a measured studio and sofa. The quick room route starts with **D**, continues with **O** for a door and **L** to drag furniture from the library. **Shift+D** checks the door sweep and **Shift+P** checks passage.

This package supports one closed 3–32 vertex line profile per authored body and one straight extrusion with up to 12 normal circular cuts. Arcs, free construction elements, topology-changing sketch edits, formulas, feature reorder, multi-body Booleans and assembly mates are beyond this slice. STEP carries exact geometry. Keep the `.kriv` companion to edit the dimensions and operation sequence. Files that use constraints or suppression upgrade to version 3. The same editor opens version 1 room documents and version 2 scenes and bodies.
