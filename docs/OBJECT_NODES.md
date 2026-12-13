# Object material and geometry nodes

This branch starts at `cdbcadba67ca0a88097be67c06de536b65f39b38`.
The native dock has Lighting, Material and Geometry contexts in a single compact header.
Use the 3D shading settings or View menu to open a graph.
The target selector names the object being edited and exposes its full name as a tooltip.
Geometry has Create node object, which frames the actual generated mesh in the viewport.
Selection framing uses an enclosing sphere and the smaller perspective field of view.
Material graphs work on catalogue furniture, imported furniture and node objects.
The toolbar Source/Surface menu’s Assign action or the first edit replaces the target's whole non-emissive material.
The same menu’s Restore source action removes that override. Both actions use document Undo.
The existing per-furniture tint/roughness controls are disabled while a graph overrides them.
Node-object dimensions come from the graph; its ordinary width/depth/height fields are read-only.
Position and object rotation remain available. All three domains share GraphCanvas and the typed node painter.

## Material semantics

Supported nodes: Colour, Value, Image texture, Surface BSDF and Material output.
Colour is a six-digit sRGB hexadecimal value. Evaluation converts it to linear RGB.
The BSDF has independent colour, scalar roughness, scalar metallic and texture inputs.
Unconnected roughness/metallic use the embedded fields. Scalar inputs clamp to [0,1].
The image input multiplies the base colour using existing mesh UV0, repeat wrap and sRGB decoding.
PNG/JPEG files are read locally and embedded in the graph. No network service is used.
The picker limits a file to 6 MiB; schema validation limits total encoded image data to 8 MiB.
Each decoded image is at most 4096×4096. One evaluated surface replaces the object's material slots.
Imported geometry keeps its UV coordinates. Catalogue meshes without UV0 have no useful texture mapping;
use the cube or an imported UV mesh to check a texture. Lamp emitter faces keep their existing light behaviour.
A disconnected material output evaluates to a neutral fallback surface, not the source material.

## Geometry semantics

Supported nodes: Cube, Value, Vector, Transform and Scene output.
The cube is a closed 12-triangle mesh with outward normals and per-face 0–1 UVs.
It is based at Y=0; X/Z are the horizontal axes. Width, height and depth use metres.
Unconnected cube sizes use their fields; scalar inputs clamp to [0.01,30] metres.
Transform accepts geometry, translation, rotation and scale. Unconnected vectors use its fields.
Rotation values are degrees. Column-vector order is T · Rz · Ry · Rx · S.
Scales must be positive and in [0.01,20]. Rotation vectors must be in [-360,360].
Normals use the inverse transpose. Object placement applies after the graph transform.
Output geometry is bounded to 30 m per axis, coordinate magnitude 10000 m, and nondegenerate extents.
Disconnected scene output emits no mesh. An object can remain in the outliner with no output.
The Plan footprint is the exact convex projection of the transformed cube; clearance uses a conservative box.

## Persistence and render path

New graphs use graph schema version 1 inside .kriv document version 5.
The loader rejects unsupported node kinds, cycles, incompatible/duplicate input links, malformed images,
non-finite fields and mismatched generated dimensions. Untouched JSON fields remain intact.
Older applications reject document version 5 rather than drawing a fake primitive for a node object.
The material evaluator returns the existing SurfaceMaterial. The geometry evaluator returns Vertex triangles.
Viewport, GLB export and standalone Cycles use the same prepared scene.
GLB carries baked evaluated geometry, PBR values and embedded texture; its graph stays editable in .kriv.
The viewport's metal/rough lighting is an interactive approximation. Final Cycles uses principled_bsdf.

This is a defined subset, not Blender compatibility. There are no Boolean/subdivision/scatter/instances,
mesh editing, arbitrary scripts, animation, shader groups, normal/displacement/alpha/volume/emission nodes,
per-face material assignment, material graph import, node graph export or B-rep conversion.
Unknown operations are rejected rather than replaced by placeholder nodes.

## Reused components and checks

QtNodes remains the unmodified BSD-3-Clause upstream at
`a3f11b9bc41785cac65d7b1e4fdea7828a501199`. See its existing PROVENANCE and licenses.
Graph adapters, CPU evaluator and analytic cube are original kriv C++. No Blender source/assets were copied.
Existing glTF/GLB serialization, OpenGL preparation and standalone Cycles exporter are reused.
No extra runtime or global MCP installation was added. The dock starts no Blender or Python process.
The optional KRIV_CADCRAFT_PREBUILT CMake argument reuses the checked baseline C ABI library during isolated development.
Normal builds still build the pinned upstream CADCraft library as before.

Run `kriv-object-graph-tests` for independent bounds, normals, UV, type/DAG and image validation.
Run `kriv-qt --verify-object-nodes /fresh/evidence` on a private X11 display for real menu clicks,
inline fields, file picker, socket drags, Undo/Redo, save/reopen, GLB readback and three CPU render comparisons.
Use isolated XDG preferences, the existing KRIV_CYCLES_RUNTIME and its shared libraries.
The public synthetic fixture is a generated cube, a local checker image and a catalogue chair.
No apartment files or user projects are part of this test.

### Canvas grid

Use **Node grid** beside the frame control in each graph header. It changes that canvas without editing the model or the 3D grid. Major lines follow the graph coordinates during pan. Subdivisions fade as you zoom out.
