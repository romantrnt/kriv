# Scene and import format

## Version 1 documents

`.kriv` is UTF-8 JSON: `version:1`, `units:"m"`, `name`, `room`, `objects`, `assets` and optional `reference`.

`room.points` is a closed floor outline expressed as `[[x,z],...]`; repeat of the first point is unnecessary. Height and wall thickness are in metres. Doors specify wall index (zero-based), centre offset from that wall's starting vertex, width and height. Partitions have `a`/`b` endpoints and an optional door.

Optional `room.windows` entries contain `wall`, `offset`, `width`, `sill` and `height`. Bounds and overlap are validated. The geometry retains jambs, a sill wall and a lintel; editing the opening changes both the native shell and mathematical collision model.

Objects use independent IDs, names, kind, x/y/z, width/height/depth as w/h/d, yaw in degrees and a colour. Imported objects reference embedded base64 GLB data in `assets`. Source paths are not needed to reopen a project. User names are preserved.

## Godot GLB 2.0 workflow

Self-contained GLB files up to 20 MB are supported. Root nodes become separate objects; external image/buffer URIs are rejected. Specify metres per unit: 1 for metres, .01 for centimetres, .001 for millimetres.

Full-scene import retains root placements and optionally reads `scenes[].extras.krivRoom` using the same room schema. All geometric room fields, including window offsets/sills/dimensions, are converted with the chosen scale. Roots marked `extras.krivRole="architecture"` are replaced by the measured shell. Without metadata, define the enclosing room yourself. A single merged mesh remains a single object.

Import stages changes before committing them. An invalid file leaves the current project intact. Projects are limited to 40 MB; save writes a temporary file and renames it into place. Autosave is local Godot `user://autosave.kriv`.

The outline vertices are wall centre lines. Plan derives finished lengths from the inside wall faces. Finished-floor area offsets the perimeter inwards by half the wall thickness, deducts the union of solid partition footprints inside that finished outline and includes interior door thresholds. The clear width of an interior door is kept in the floor area. Exterior thresholds beyond the inside perimeter faces are outside the measured area. Recesses in the perimeter follow the same inside offset as the rest of the room. Furniture is excluded from the calculation.

Optional `room.lighting` selects afternoon (0), overcast (1) or after dark (2). Lamps accept optional `brightness` (0–2) and `on` (boolean). Earlier documents use afternoon and full lamp brightness by default.

Wall measurement import supports a plain number in millimetres, a string such as `4150 mm`, or JSON with a numeric `millimetres` field. The editor captures which wall and reference the value targets and validates that target when the reading is staged.


## Qt preview extensions

The Qt preview reads version 1 documents and preserves fields it does not edit. Existing embedded `assets` map string IDs to the complete base64 GLB. An imported object uses `asset` and zero-based scene-root `node` to locate its mesh. The renderer applies the node hierarchy and fits the mesh to the object's stored dimensions. The preview imports one furniture root at a time. The original embedded GLB stays in the document. The editor previews UV0 with supported embedded base-colour images and includes them in Blender exchange. See [material compatibility](MATERIALS.md).

Optional `room.lightGraph` stores `nodes` and `links`. Every node has a unique `id`, a `kind` of `source`, `gain`, `temperature` or `output`, editor coordinates `x` and `y`, a `gain` and a `kelvin` value. `links` maps each downstream node ID to its upstream ID. The reserved `links.color` entry links the output colour to a temperature node. A Multiply node may store a Boolean `clamp`, defaulting to false. Its result is clamped to [0, 1] before passing to the next node. The optional unlinked Emission `color` stores three linear RGB channels. The graph has a single `output` and rejects loops. Missing graph data uses the standard key light.

Optional `room.section` stores `enabled`, `axis` (0 for X, 1 for Z) and an `offset` in metres. The legacy value initializes the editor on load. New section angles, wall visibility and room focus are transient. The standard GLB export contains the full room. Recovery snapshots are separate, atomic copies in the application's local-data directory.


## Version 2 CAD documents

A CAD solid can carry the optional Boolean `roomPlaced` in documents with a room.
When true, its existing transform and CAD features describe one placed object.
This flag applies room placement checks and groups the object under Furniture.
Existing objects with no flag continue to use free CAD placement.

Version 2 keeps the room, scene, lighting, objects and assets in the same document. A roomless scene has an empty `room.points` array. A room can be added later. Room-only version 1 sources still open and save as version 1. Creating a CAD body upgrades the working document to version 2. Open version 2 files with this candidate or a compatible later build.

A CAD object has `kind:"cad"`, the usual world placement and colour fields, and an embedded `cad` specification:

- `profile` stores the normalized corners of one simple closed polygon. The driving `width` and `depth` scale the polygon along its two local axes. The sketch origin stays anchored in world space when either dimension changes.
- `height` stores extrusion depth in millimetres. Zero represents a planar sketch. `holes` stores the ordered through-hole features after Extrude. An absolute hole has local `x` and `z` from the sketch origin and a `diameter`, all in millimetres. A hole with `centered:true` follows the profile's bounding centre.
- A STEP reference instead stores the original base64 file in `cad.step`. The document keeps its editable placement and colour and reconstructs its exact boundary representation from those bytes.

Open CASCADE rebuilds the profile, prism and cylindrical cuts and verifies the B-rep before the document commits. The 3D viewport and GLB use tessellation. Plan derives imported STEP coverage from the same mesh, with microscopic vertex welding to close numerical seams. STEP carries the B-rep. Feature specifications survive save/reopen, and the current editing session shares one Undo stack with other scene objects.

## Version 3 sketch constraints

Version 3 extends the existing scene document. It is required when an authored body uses `cad.sketch` or a hole has a Boolean `suppressed` field. Version 1 and 2 documents retain their version until an operation needs the new fields.

- `cad.sketch.points` is the last solved profile in millimetres in a stable local sketch frame. `constraints` is an ordered array of at most 96 rows. Edge `i` joins vertex `i` to vertex `(i+1) modulo n`. Indices are zero-based.
- A row has `type` and `a`. `horizontal` and `vertical` address the edge. `length` adds its positive driving value `x`. `parallel`, `perpendicular` and `equal` specify a second edge `b`. `fix` addresses a vertex and stores its sketch-frame coordinates as `x` and `y`.
- `width`, `depth` and `profile` retain their version 2 shapes as the derived geometry cache. The reader checks that this cache and the solved points match the driving constraints. The stable sketch frame preserves world placement through changes to the bounding box. Fixed holes keep their position in that frame. Centred holes follow the current bounding box.
- A suppressed hole retains its parameters and position in the feature list. Solids and Plan exclude that cut until it is resumed. The prospective sketch and active feature chain must evaluate and pass collision checks before a single Undo entry is committed.


## Furniture material overrides

An imported or catalog object may contain `furnitureFinish` in .kriv versions 1–3. The optional `tint` is an sRGB `#rrggbb` multiplier, with white used when absent. Optional `roughness` is a number between 0 and 1. Absent roughness keeps the values from the source material slots. The overlay belongs to one scene instance. It leaves the object transform, geometry and original asset unchanged. Reset removes the overlay.


## Version 4 construction datums (Qt candidate)

An optional top-level `datums` object stores named construction axes and elevation
levels. The first datum edit upgrades the document to version 4. Version 1–3
files without this field still open and save without an implicit upgrade.
See [construction datums](DATUMS.md) for the schema, units, working-plane behaviour
and compatibility tests. Earlier builds that only accept versions 1–3 cannot
open version 4 files.

## Version 4 exact drafting

Version 4 adds optional `drafting`, an array of independent Plan entities with stable string `id` and `type`. Coordinates and radii are metres; angles are radians. Supported definitions are:

- `circle`: `center:[x,y]`, positive `radius`.
- `arc`: `center`, `radius`, `start`, `end`, with a nonzero sweep shorter than a turn.
- `spline`: `control:[[x,y],...]` and `degree`; the adapter constructs the upstream clamped B-spline with unit weights.
- `dimension`: two measured points `a`, `b` and dimension-line position `at`. It is an aligned reference annotation with labels in millimetres.

These definitions remain analytic/control geometry; no display tessellation is saved as a substitute. Identities are unique across drafting and scene objects. The same validated document, Undo and recovery paths apply. See [CADCraft integration](CADCRAFT.md) for input/display budgets and unsupported geometry. Version 1–3 files keep their version until drafting is added.


## Version 5 physical wall layers (Qt candidate)

Optional `room.wallLayers` stores ordered material/thickness stacks on each wall
side. A first authored stack upgrades the working document to version 5; earlier
files without stacks are not implicitly upgraded. All physical inward layers
count in the finished room dimensions. See [wall-layer geometry and schema](WALL_LAYERS.md)
for sides, opening cuts, joined corners, units and current limits.

## Version 5 explicit area zones

Optional `room.areaZones` classifies existing floor polygons as `interior` or
`balcony`. Reports clip to the physical finished floor, retain the unchanged total
and expose any unclassified remainder. No estimate is a geometry input and no
legal coefficient is assumed. See [explicit zone data](AREA_ZONES.md).
## Version 5 object graphs

Node-object geometry and whole-object material graphs require document version 5.
See [Object nodes](OBJECT_NODES.md). The graph is the editable source; GLB contains evaluated output.

## Version 5 interior display profile

Optional `room.renderStyle` is `standard` or `interior`. Absence means standard.
Enabling the interior profile is one Undo action and upgrades to version 5; merely
opening an older file does not add this field or migrate it. It selects an
original lighting/material presentation, not another geometry representation.
Layers, lighting graphs and object graphs coexist in the same version 5 document.

A picture may have an optional `artwork` object. The `png` string holds base64 PNG pixels and `crop` is a boolean. A hanging rug keeps its original `x`, `z` and `angle` in `floorPose`. The flag `hung` indicates a vertical textile. The measured height and depth describe its current orientation. A tablecloth is a nonsolid rug with `textile` set to `tablecloth`.

Optional `room.windowLook` and `room.windowLookCopy` hold `exposure` (−4 to +4 EV), `windows` and `lamps` (0 to 4). Only the first applies when the room uses interior lighting. Render dialog overrides are transient.

## Version 5 camera bookmark

The optional top-level `photoView` stores a single explicitly saved camera. The
`eye` and `target` triples are in metres (Y up). An inside view uses those
points directly. An orbit view uses `target`, `yaw` and `pitch` in radians,
the saved framing `span` in metres and dimensionless `zoom`. The flags are
`inside`, `eyeLevel` and `orthographic`. Lens settings are `fov` in degrees,
`focus` in metres and `fStop` (zero disables depth of field). Recalling a view
never writes to the document. Older projects have no bookmark until the
user explicitly saves one.
