# Native CADCraft drafting slice

This local candidate links the real Rust CADCraft engine into the existing Qt Plan. It does not launch the upstream egui application. CADCraft is pinned to `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0` and used under its MIT option; see [notices](../THIRD_PARTY_NOTICES.md).

## Use it

Open `cadcraft-curves.kriv` from the packaged examples for a synthetic study, or start kriv normally. Choose **File → New empty model**, or keep the current room. In **Insert → Exact drafting** choose:

- **Circle**: click its centre, then a point on its circumference.
- **Arc**: click its centre, start point and end direction. The start point sets the radius. Increasing plan angles sweep clockwise on the screen, because Plan uses a downward Y axis.
- **Cubic spline**: click four control points. The curve stores the control points and degree, not a traced polyline.
- **Aligned reference dimension**: click the two measured points, then the dimension-line position.

The status bar describes the next click. **Esc** cancels an unfinished tool without an Undo entry. **Alt** temporarily disables object/grid snaps; otherwise the tool uses CADCraft endpoint, midpoint, centre, quadrant and nearest snaps, then a 1 mm grid. The snap marker names the actual upstream snap. Existing room/profile tools can also snap to the new entities.

Click a curve, dimension line, arrow or dimension text to select its entity. Clicking unused space inside the dimension's bounding rectangle does not select it. **Insert → Exact drafting → Edit exact parameters…** accepts millimetres and arc angles in degrees. The Outliner lists these entities separately; double-click its row to edit the parameters. **Delete**, ordinary Undo and Redo operate on the same document history as room and CAD edits. **F** includes drafting geometry in the Plan's bounds.

Save the usual `.kriv` file. Adding drafting upgrades it to version 4. Old versions 1–3 continue to load; older readers intentionally reject version 4. The exact definitions, selection edits and recovery snapshots use the existing document transaction path. An invalid scene is rejected before replacing the active document.

## What comes from upstream

The dependency is a pinned Cargo Git dependency, not a similarly named local implementation. `qt/cadcraft/src/lib.rs` validates the small scene interchange and calls:

- `cadcraft-doc`: `Drawing::new_metric`, `Drawing::add`, real `EntityKind::Circle`, `Arc`, `Spline`, `Dimension`.
- `cadcraft-geom`: analytic circle/arc models and `Spline::from_control` (the real B-spline implementation).
- `cadcraft-render`: `build`, including upstream dimension layout, arrows and text geometry.
- `cadcraft-engine`: `select::pick` and `snap::osnap` over the same Drawing. No bbox selection substitute or handwritten curve snap is used.

The Qt adapter translates the upstream display-list polylines/triangles and stable entity handles to QPainter primitives. Drawing definitions stay in metres. Dimension labels use the upstream formatting scale to show millimetres. Display tessellation uses a fixed 0.00005 m tolerance; it is not the exact curve storage. At the Plan's maximum zoom this permits roughly 0.9 px display error.

Circle and arc nearest-point snaps are analytic upstream calculations. **Spline nearest snaps and spline picking are approximate upstream tessellations.** This slice does not claim exact spline projection. The reference dimensions are independent annotations, not associative/driving constraints. Curves do not yet become OCCT extrusion profiles or PlaneGCS constraint entities; existing polygonal profiles and solids keep their existing path. Ellipse authoring, rational weights, imported knots, DXF/DWG and the upstream command console are outside this slice.

The interchange allows at most 512 entities and 256 spline controls per entity, subject to a shared one-million-display-vertex admission limit and a 4 MiB bridge request limit. The parameter dialog edits up to 16 spline controls. Rendering and queries currently rebuild a bounded upstream Drawing synchronously; large drafting workloads have not been performance-qualified.

## Build and check

The existing Qt/OCCT/PlaneGCS dependencies are still required. Add Rust/Cargo: the upstream workspace declares Rust 1.95; this candidate is tested with Rust/Cargo 1.99.0. The first build downloads pinned public Git sources and registry crates. `qt/cadcraft/Cargo.lock` fixes the resolved dependency graph; subsequent cached builds can use Cargo offline. No external fonts are needed. Do not set `CRAFT_FONTS_DIR` to private font material when building a distributable archive.

```sh
cmake -S qt -B build/qt -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/qt --parallel 2
ctest --test-dir build/qt --output-on-failure
# Or exercise the normal native executable directly:
./build/qt/kriv-qt --verify-cadcraft build/qt/evidence/cadcraft
```

Use a graphical session/X11 display or `xvfb-run` for the native check. With non-system OCCT, supply its prefix to CMake and its library directory to the launcher, as in the existing packaging guide. CMake puts Cargo output under the build directory. The packaged binary needs no Rust compiler at runtime. The archive includes the adapter sources, pinned Cargo manifest/lock and license notices.

`cadcraft-upstream` covers real circle/arc snaps, dimensions (line versus empty bounding area), spline geometry, bad inputs, buffer ownership, stale-scene isolation and render-budget admission. `cadcraft-native` runs the actual Qt actions, clicks and parameter dialog, checks Undo/Redo, cancellation, selection, live snaps, Outliner and save/reopen, and captures the visible native window. These tests do not establish Windows/macOS packaging or production-scale drawing performance. Hosted CI is updated but is not run by creating this local candidate.
