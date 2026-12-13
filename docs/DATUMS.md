# Construction axes and elevation levels

This Qt candidate adds saved construction references to the existing scene and
Undo stack. It does not add a second workspace or change the furniture catalog.

## Use

Open **Insert → Construction axes and levels**. The modeless editor has two tabs.

- **Axes:** enter a unique name, origin X/Z in mm, angle in degrees and visibility.
  New axis prepares an entry; Apply axis commits one Undo step. Editing an
  existing entry preserves its identity. Delete axis is undoable.
- **Levels:** enter a unique name and elevation in mm, then Apply level. Select a
  level and choose Use selected working level to set the elevation for new CAD
  profiles. Use world plane at 0 mm clears that reference. Removing the active
  level also returns the working plane to world zero; Undo restores it.

The working level is a saved modelling reference, independent of Plan, Solid or
other camera views. Existing geometry retains its numeric Y coordinate when a
level is renamed, moved or deleted. There is no live geometry-to-level binding,
storey containment, plan filtering by level, wall-top constraint or level-based
furniture placement in this slice. The room floor remains at world zero.

## Plan references and snaps

Axes are infinite undirected lines in X/Z (Y is height), with angle measured from
+X toward +Z. A 90° axis is parallel to Z. Angles entered in the editor are
normalized to `[0,180)`. Axis lines use a dash-dot stroke and end labels at the
viewport boundary; those drawing endpoints have no geometric meaning.

Visible axes participate in the existing Plan room, profile and partition
**drafting** tools. The snap aperture is 11 logical pixels, converted to metres at
the current zoom. A nearby crossing has a small priority over line projection;
ordinary object snaps still compete by distance. A circle and names identify a
live datum snap. Shift preserves the existing orthogonal drafting constraint;
Alt bypasses snapping. **View → Construction axes** disables both the drawing
and these snaps. The per-axis Visible checkbox is persisted in the document.
The global visibility action is a view preference for the current window.
Furniture dragging and CAD floor placement retain their existing snap behaviour.

## Data and validation

The first datum edit upgrades a document to version 4. Older builds accepting
only versions 1–3 cannot open it. Files without datums retain their existing
version when simply opened and saved. All datum coordinates are stored in
**metres**, like the enclosing `.kriv` document; only the editor/API input is mm.

```json
"datums": {
  "axes": [
    {"id":"axis-a", "name":"A", "origin":[1.2345,0], "angle":90, "visible":true},
    {"id":"axis-b", "name":"B", "origin":[0,-0.76525], "angle":0, "visible":true}
  ],
  "levels": [{"id":"level-1", "name":"First floor", "elevation":3.2005}],
  "activeLevel":"level-1"
}
```

The field is optional. When present, axes and levels must be arrays of at most
128 entries each. IDs are unique across both collections. Names are trimmed,
single-line, 1–32 characters and case-insensitively unique within a collection.
Origins/elevations must be finite and within ±1000 m. Angles are finite and
canonical; visibility has a strict Boolean type. An active level must exist or
be empty. A failed edit or invalid load leaves scene, path and Undo state intact.
The document owns the data: no external file paths, registry settings or platform
APIs are needed. Saved files and recovery snapshots contain the complete state.

## Build and reproduce

Use the existing Qt toolchain and isolated OCCT, Eigen and Boost dependencies.
No system installation is required by this slice. Example from the project root:

```sh
cmake -S qt -B build/datums -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$OCCT_PREFIX" \
  -DKRIV_EIGEN_SOURCE_DIR="$EIGEN_SOURCE" \
  -DPLANGCS_BOOST_INCLUDE="$BOOST_INCLUDE"
cmake --build build/datums --parallel 2
QT_QPA_PLATFORM=offscreen ctest --test-dir build/datums --output-on-failure
```

If the local OCCT distribution needs a runtime library path, set
`LD_LIBRARY_PATH="$OCCT_PREFIX/lib:$LD_LIBRARY_PATH"` for the test/run commands.
The CTest target `construction-datums` writes synthetic fixtures under
`build/datums/test-evidence/datums` and returns nonzero on failure. Direct runs:

```sh
QT_QPA_PLATFORM=offscreen build/datums/kriv-qt --test-datums evidence/datums-core
build/datums/kriv-qt --verify-datums evidence/datums-native
build/datums/kriv-qt
```

The native scenario creates a synthetic room, types mm values into Qt controls,
creates crossing axes and a working level, exercises actual Plan mouse events,
creates a profile, checks Undo/Redo and save/reopen, and captures native widgets.
It operates on its own process and synthetic documents, without recovery access.
It does not establish a human usability review or compositor-level input test.

## Reuse and licenses

The datum schema, editor and infinite-line intersection/projection code are
original MIT implementation. The vector helpers used by the snap calculation
are in the existing MIT C++ adaptation of CADCraft
`8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0` (`qt/src/drafting.hpp`), credited in
`THIRD_PARTY_NOTICES.md` and `licenses/CADCraft-MIT.txt`. This reuses compatible
math already in the product instead of adding a new engine dependency.

The existing FreeCAD PlaneGCS dependency remains a replaceable LGPL shared
library used by sketch constraints. No new FreeCAD modules, GPL application code
or assets were copied for axes/levels. The feature does not need them.
