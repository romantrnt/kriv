# Native lighting nodes

The dock adapts the existing room `lightGraph` directly to QtNodes.
It does not translate the room to a second serialization format.
`validLightGraph` remains the authority for types, bounds and cycle rejection.
`evaluateLightGraph` is shared by the OpenGL viewport and the standalone Cycles exporter.

QtNodes owns temporary graphics interaction commands.
After a completed mouse gesture, the adapter commits the graph once with
`Document::setLightGraph` and clears that temporary history.
Keyboard Undo, toolbar Undo and the application's Undo act on the document.
A document change synchronizes the graph view. Selecting or framing nodes does not edit it.
The output is required. Sources, gains and temperatures can be added or deleted.
Deleting an upstream node removes its incident connections in the same document step.

Material and geometry now use separate object graphs; see [Object nodes](OBJECT_NODES.md).
No Blender process, Python runtime, external editor or watcher is used by the dock.
The existing optional GLB/Blender export is a separate feature.

## Acceptance

Build the Qt target with its existing OCCT, Eigen and Boost dependencies.
QtNodes is vendored and linked statically. It does not fetch packages at configure time.
Set `KRIV_CYCLES_RUNTIME` to the standalone Cycles binary, then run:

```
kriv-qt --verify-light-nodes /absolute/path/to/fresh-evidence
```

Use a fresh evidence directory to avoid overwrite prompts.
The test opens the public synthetic demo. It drives the native entry points,
node mouse drag, typed parameter edits, sockets and keyboard Undo.
It saves and reopens the room and checks exact graph equality.
It captures the real application widget and viewport framebuffer.
It makes three real CPU renders through the File-menu final-render dialog.
It checks that intensity and temperature alter both viewport and final pixels.
User scenes and processes are outside the test.

Upstream provenance and licenses are in `qt/third_party/qtnodes/PROVENANCE.md`
and `licenses/QtNodes-*`.

## Node presentation

The canvas has an original C++ node painter and geometry, not the default QtNodes cards.
Headers identify input, conversion and output families. Sockets and curved wires identify
intensity and colour. Numeric fields and Clamp are real embedded Qt widgets bound to the
same graph. The optional Inspector remains available from the dock toolbar.
The header arrow folds a node. This UI state is stored as the node's `collapsed` boolean.
Folding does not change evaluated lighting. It uses the same document Undo history.

The lighting output combines the intensity and colour stage in the existing four-type
LightGraph. It is not a complete Blender shader graph. Material and geometry nodes are
documented as separate object graph domains. The existing temperature-to-colour approximation is retained.
The Blender Shader Editor was observed as a visual reference only. No Blender application
source or assets are included in the adapter. The product does not require Blender/Python.
For headless GUI acceptance, provide an isolated X11 display and `QT_QPA_PLATFORM=xcb`.

## Workspace integration

The integration branch starts at stable `8616543`. The workspace shading popover and
Lighting properties open the same native dock. New labels are in the EN/RU catalogues.
The initial output has a horizontal gap from the conversion nodes. Existing saved
positions are preserved. The dock frames the graph on opening and resizing; a manual
wheel zoom disables automatic resize framing until Frame graph is used again.
The toolbar groups node creation into Add and uses icon buttons for Undo/Redo.

Acceptance also opens the actual shading popover at 1400 and 960 logical pixels.
It checks node bounds and toolbar button visibility before taking each first-open frame.
Run fresh processes with each language preference and `QT_SCALE_FACTOR=1` or `2`.
`KRIV_LIGHT_LAYOUT_ONLY=1` runs that layout check without repeating the render scenario.
Run GUI acceptance only on a private X11 display with private XDG preference directories.
