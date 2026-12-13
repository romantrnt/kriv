# Wall layers in architect-workbench

Local integration candidate based on `94db2e6dd98c931f846dfdbe0bdc8f028c90bfd3`,
incorporating `cd69795adaf7ec339861d9bc0a01256bdc2de604` on
`candidate/wall-layers-workbench`. No publication or desktop session was used.

## Verified behavior

- Core tests: wall layers 57/57, construction datums 49/49, explicit area zones
  20/20, parent-motion regression passed.
- Native layer acceptance 23/23 and integrated wall/area/render acceptance 20/20.
  This opens the layer editor, edits millimetres, saves/reopens v5, picks and
  paints the exposed finish, exports GLB/Cycles, runs the real final render dialog,
  and restores data with Undo. Existing native wall-paint and final-render tests
  also pass, including cancellation, overwrite/retry and missing runtime.
- Upstream CADCraft: 9 Rust tests; existing native drafting acceptance: 33/33.
- Cycles display transfer: 7/7, including a CPU-rendered constant radiance fixture.
- Eleven JSON roundtrips preserve data exactly: eight shipped synthetic v1–4
  documents and three authored v5 examples. Older files acquire no migration fields.

The layer fixture has a 4 × 3 m core-axis contour, 200 mm wall core, 2.7 m height,
900 × 2100 mm door and 1200 × 1100 mm window with 900 mm sill. The physical
45 + 12.5 + 3 mm stack leaves 7.05 m² net wall face. Triangle integration of both
GLB and Cycles meshes gives respective volumes 0.31725, 0.088125 and 0.02115 m³
within 0.00001 m³ of the model. Door/window voids, retained sill/header, changed
window cuts, corner joins and Undo are tested. Plan reads 2739.50 mm at the
adjacent finished face, not the core axis. Export retains camera-hidden walls.
The native and final-render paths share the prepared physical mesh; raster and
path-traced lighting are not asserted photometrically identical.

## Area semantics

No zone field existed in the base format. The optional explicit `room.areaZones`
extension and `Document::setAreaZones` now support named interior/balcony polygons.
They intersect the actual finished-floor footprint, including physical layers
and solid partitions excluding door thresholds. Overlaps and invalid imports
reject atomically. Room properties report total, classified areas and any remainder.

The synthetic 6.2 × 5.825 m core-axis rectangle with 200 mm walls reports
33.75 m² finished floor. Explicit polygons classify 30.00 m² interior and 3.75 m²
balcony. A 10 mm balcony-side finish reduces total/balcony to 33.69/3.69 m² and
leaves interior at 30.00 m². These are geometric, unweighted areas. The total
is never fitted to an estimate. This test neither diagnoses nor edits a private
apartment. No arbitrary imported metadata or room name is used to guess zones.
There is no zone drawing UI in this slice; import/API data must supply boundaries.

## Final-render transfer correction

The verified pinned Cycles runtime outputs linear values in PNG bytes tagged sRGB:
a linear 0.18 emitter produced RGB 46 instead of display RGB 118. The application
now converts once at its image-reader boundary; preview and atomic destination
use the same corrected PNG. Scene lights, material values and exposure are not
changed to conceal the mismatch. `KRIV_CYCLES_PNG_ENCODING=srgb` supports a runtime
that already performs the transfer. The intermediate remains 8-bit PNG; HDR/EXR
and a matched tone-mapping pipeline are not implemented here.

## Evidence and reproduction

Evidence is local under `evidence/integration/`:

- `01-layer-editor.png`, `02-plan-layers.png`, `03-room-layers.png`,
  `04-reopened-layers.png`, `05-layer-top-detail.png`.
- `10-layered-render-preview.png`, `08-layered-final-dialog.png`,
  `layered-final-frame.png`: the same saved source `layered-render-scene.kriv` and
  `layered-render-scene.glb` with one ordinary enabled catalog lamp.
- `09-explicit-area-zones.png` and `explicit-area-zones.kriv`: native inspector
  after reopen, retaining the 33.75 m² total and explicit classification.
- `evidence/legacy-roundtrip/report.json`: eleven unchanged documents.

Logs are `build/integration/core-tests.log`, `regression-tests.log`,
`verify-layer-integration.log`, `verify-wall-paint.log`, `verify-render.log`.

Configure/build using the Qt README and installed dependencies, then run CTest:

```sh
ctest --test-dir build/integration \
  -R '^(area-zones|wall-layers|construction-datums|parent-motion)$' --verbose
python3 qt/tools/verify_headless.py --xvfb /absolute/path/to/Xvfb \
  --state "$PWD/evidence/private-display" -- \
  "$PWD/build/integration/kriv-qt" --verify-layer-integration \
  "$PWD/evidence/integration"
```

Set `KRIV_CYCLES_RUNTIME` to an absolute verified standalone Cycles binary for
render acceptance; its matching runtime libraries must be available. CTest
`cycles-display-transfer`, `cadcraft-native` and `cadcraft-upstream` cover the
other regressions. `KRIV_PARENT_MOTION_TEST=ON` enables that optional target.
The helper uses a private Xvfb display and isolated XDG directories. It never
connects to the physical desktop. This run used Mesa llvmpipe (LLVM 23.1.1,
256 bits) for native OpenGL and CPU Cycles for the final PNG, not RTX 2060.
Xvfb came from the signed official Arch package, extracted locally; no global
packages, renderer source, user applications or other worktrees were changed.

## Remaining boundaries

Physical layers are full-height planar stacks with bounded counts/thicknesses,
not studs, cavities, variable-height assemblies or wrapped reveals. STEP export
of layers is outside this slice. The local staged executable uses existing local
OCCT/Cycles dependencies and is a review build, not a new portable public release.
No Windows, physical desktop/GPU or private-apartment verification is claimed.
