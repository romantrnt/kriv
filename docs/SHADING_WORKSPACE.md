# Compact native Shading workspace

This UI-only layer starts at c4d73b703fe3ff0549cd560f682bed755569692a.
It leaves document version 5, graph schema 1 and all evaluators unchanged.

The graph now has one 30 logical pixel toolbar. Lighting, Material and Geometry
are selected in its context combo. Material/Geometry show the target object;
Material shows Source or Surface, with Assign/Restore source in that menu.
There are no reusable named material slots yet. Full target names are in tooltips.
Undo/Redo, Add, Delete and Frame remain bound to the same document actions.
A canvas context menu exposes Add, Frame and Delete. Create node object is the
compact + button with an accessible name. Native dock-title and domain-tab strips
are hidden; the internal domain widgets and document model are retained.

Opening a graph shows Scene above Properties in a right column. Its first-open
width is 260 logical pixels; right docks span the graph height rather than taking
a strip from it. Subsequent openings preserve manual dock sizing.

The visual proportions were compared to an actual Blender 4.5.15 Shader Editor
reference: node header 28, row rhythm 24, content inset 10, corner radius 6.5,
socket radius 4.3 logical pixels. Toolbar controls use 3 pixel radii and 2 pixel
spacing. Qt scales these for the display. This is an original native Qt painter,
not Blender source, a Blender theme import or a claim of pixel-identical UI.
The existing kriv main header, properties controls and whole-object material
model remain native kriv. No material slots, groups or extra node semantics are
introduced by this workspace layer.

The actual UI smoke pass checks wide (1500) and narrow (960) logical pixel
windows, 100% and 200% display scale, one header, unobstructed nodes/buttons,
right dock placement, context switching, real Outliner selection followed by
node picking/editing, no edit leakage to the other object, Undo, context menu,
Delete isolation, exact native save/reopen, GLB and final CPU render output.
Screenshots supplied for review use English; Russian is checked separately.
Tests use only synthetic public fixtures in a private Xvfb session.
