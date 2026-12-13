# Explicit area zones

The finished-floor total remains geometric. A single room outline does not say
which part is interior, balcony or unclassified. Names of furniture, expected
apartment sizes and external area estimates are not used to infer that split.

Optional `room.areaZones` provides explicit, nonoverlapping polygons in metres:

```json
"areaZones": [
  {"id":"inside", "name":"Living space", "kind":"interior",
   "points":[[0,0],[6.2,0],[6.2,5.1],[0,5.1]]},
  {"id":"balcony", "name":"Balcony", "kind":"balcony",
   "points":[[0,5.1],[6.2,5.1],[6.2,5.825],[0,5.825]]}
]
```

The example is intentionally synthetic: its 6.2 × 5.825 m core-axis rectangle
with 200 mm walls has 6 × 5.625 = 33.75 m² of finished floor. Intersecting the
explicit polygons with that floor gives 30.00 m² interior and 3.75 m² balcony.
No geometry or total is changed to fit an expected number. This does not diagnose
or modify any private apartment.

The report clips zones to the same finished-floor footprint as wall dimensions:
physical inward layers reduce the applicable area, and solid partition footprints
exclude their door thresholds. A 10 mm finish on the balcony's outer perimeter
in the example reduces the total to 33.69 m² and balcony to 3.69 m²; the interior
remains 30.00 m² because that finish does not occupy its zone.

The Room inspector reports total, interior, balcony and any unclassified remainder.
The status bar retains the total, with a breakdown tooltip. Missing classification
is not automatically labelled interior. Areas are geometric and unweighted;
no cadastral, legal or balcony reduction coefficients are applied.

The optional data is a version 5 extension. The programmatic importer/API can
set it through `Document::setAreaZones` as one Undo action. This slice has no
zone-drawing editor. Old version 1–4 projects without zones open/save unchanged.
An unknown kind, duplicate identity, invalid/self-intersecting polygon or overlap
within the finished floor rejects atomically. Up to 64 zones, each 3–64 finite
corners within ±30 m, are supported. The names are user data and are preserved.
There is no supported automatic mapping from arbitrary unrecognised metadata.

Run `kriv-qt --test-area-zones EVIDENCE` or CTest `area-zones` for the exact
synthetic split, partial classification, layers, Undo/Redo, save/open, invalid
import and legacy checks. `--verify-layer-integration` captures the breakdown in
the native inspector alongside its layer/render acceptance scenario.
