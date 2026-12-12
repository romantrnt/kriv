# Lighting with Blender

Open a room in kriv and choose View → Lighting graph in Blender. This starts a separate Blender session with the room GLB and the editable key light. kriv finds Blender on PATH, uses the path in `KRIV_BLENDER`, or asks for the executable on the first run.

The graph opens in Blender's Shader Editor. Its sockets, wire drawing, node movement, editor navigation, editing controls and Blender Undo are those of the installed Blender. Common operations include pressing Home to frame the graph, using the wheel to zoom and dragging a socket to connect nodes.

Multiply's **Clamp** is saved and evaluated at that node in kriv and in the reconstructed Blender graph. Earlier documents without the field default to Clamp off.

Use **Node → Apply to kriv** or **Ctrl+Shift+Enter** in the Shader Editor. kriv applies the validated graph in one Undo step. Save the `.kriv` room to retain node values, links and positions. Reopen the Shader Editor from kriv to edit the saved graph. After replacing the room or independently undoing its graph, reopen the Blender editor before applying further changes.

[Blender Shader Editor showing the key light](qt/blender-nodes.png) · [The same furnished room after applying its lighting in kriv](qt/rendered.png)

## What is shared

- **Blender runs the editor and its native node definitions.** The integration constructs Value, Math/Multiply, Blackbody, Emission and Light Output via Blender's Python API. The built-in editor draws and edits them. It runs in a separate executable and no GPL Blender source or libraries are linked or copied into kriv. [Blender node editor implementation](https://github.com/blender/blender/tree/19b49268ac05cb5f3acdecb16927c0342a6836f8/source/blender/editors/space_node)
- **kriv owns document persistence, data validation and its live preview.** It imports a bounded key-light graph through an atomic per-session JSON exchange. Other shader types remain editable in Blender and kriv rejects unsupported graphs when applying. The native Blender viewport and Cycles apply Blender's own light math, while the Qt renderer uses a simpler key-light colour approximation.
- **GLB carries meshes, camera and punctual lights.** The optional renderer tool reconstructs the editable graph from the room metadata for Blender. Normal GLB viewers receive the evaluated light values.

Qt does not require Blender for drafting, furnishing, rendering its live preview or reopening a previously applied graph. Graph authoring is available when Blender is installed.

## Viewport and panels

kriv uses its own Qt Widgets and OpenGL workspace. The Blender Shader Editor in the separate Blender process is reused directly. The external session also displays Blender's native Outliner and Properties over the exported scene. Its object tree and property tabs address the interchange meshes. Room measurements, attachment joints, opening checks, collision constraints and Undo belong to the kriv document, so those controls remain in kriv.

[Native Blender with Armchair selected](qt/blender-viewport-reference.png) · [kriv with the same scene and selection](qt/viewport-panels.png)

The installed Blender controls are the behavioral reference for the upper-right shading row and popover, the hideable left toolbar, the N-key sidebar, Outliner selection sync and collapsible Properties tabs. The integrated Qt controls and shading marks are kriv implementations. The reference code is GPL-2.0-or-later and was consulted for behavior. No Blender UI code or icon data is shipped inside kriv. The distinct Qt materials rig gives a consistent studio view, while Rendered uses the room graph and lamps. Plan is a separate drawing, with the previous 3D shading, camera and selection restored on return.

- [Viewport shading enum and adjacent popover](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/scripts/startup/bl_ui/space_view3d.py#L1158-L1166)
- [Blender tool definitions and toolbar](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/scripts/startup/bl_ui/space_toolsystem_toolbar.py)
- [Outliner selection synchronization](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/source/blender/editors/space_outliner/outliner_sync.cc)
- [Native Properties object panels](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/scripts/startup/bl_ui/properties_object.py)
- [Blender licensing](https://github.com/blender/blender/blob/19b49268ac05cb5f3acdecb16927c0342a6836f8/COPYING)
