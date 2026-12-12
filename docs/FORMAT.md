# Scene and import format

`.kriv` is UTF-8 JSON: `version:1`, `units:"m"`, `name`, `room`, `objects`, `assets` and optional `reference`.

`room.points` is a closed floor outline expressed as `[[x,z],...]`; repeat of the first point is unnecessary. Height and wall thickness are in metres. Doors specify wall index (zero-based), centre offset from that wall's starting vertex, width and height. Partitions have `a`/`b` endpoints and an optional door.

Optional `room.windows` entries contain `wall`, `offset`, `width`, `sill` and `height`. Bounds and overlap are validated. The geometry retains jambs, a sill wall and a lintel; editing the opening changes both the native shell and mathematical collision model.

Objects use independent IDs, names, kind, x/y/z, width/height/depth as w/h/d, yaw in degrees and a colour. Imported objects reference embedded base64 GLB data in `assets`. Source paths are not needed to reopen a project. User names are preserved.

## GLB 2.0

Self-contained GLB files up to 20 MB are supported. Root nodes become separate objects; external image/buffer URIs are rejected. Specify metres per unit: 1 for metres, .01 for centimetres, .001 for millimetres.

Full-scene import retains root placements and optionally reads `scenes[].extras.krivRoom` using the same room schema. All geometric room fields, including window offsets/sills/dimensions, are converted with the chosen scale. Roots marked `extras.krivRole="architecture"` are replaced by the measured shell. Without metadata, define the enclosing room yourself. A single merged mesh remains a single object.

Import stages changes before committing them. An invalid file leaves the current project intact. Projects are limited to 40 MB; save writes a temporary file and renames it into place. Autosave is local Godot `user://autosave.kriv`.

The outline vertices are wall centre lines. Plan derives finished lengths from the inside wall faces. Finished-floor area offsets the perimeter inwards by half the wall thickness, deducts the union of solid partition footprints and includes interior door thresholds. Furniture is excluded from the calculation.

Optional `room.lighting` selects afternoon (0), overcast (1) or after dark (2). Lamps accept optional `brightness` (0–2) and `on` (boolean). Earlier documents use afternoon and full lamp brightness by default.

Wall measurement import supports a plain number in millimetres, a string such as `4150 mm`, or JSON with a numeric `millimetres` field. The editor captures which wall and reference the value targets and validates that target when the reading is staged.
