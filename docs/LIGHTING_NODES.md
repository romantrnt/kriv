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

No material or geometry node system is implemented in this change.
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
