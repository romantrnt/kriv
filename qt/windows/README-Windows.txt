kriv @VERSION@ for Windows x64
Windows: experimental; runtime not yet verified.

Extract the entire ZIP to a writable directory, preserving subdirectories.
Open kriv-qt.exe. No installer, administrator rights or subscription is needed.
A current graphics driver providing OpenGL 3.3 is required for the 3D viewport.
The bundled render/cycles.exe performs final rendering on the CPU.
Do not copy just the EXE: the DLLs, plugins and render directory are required.

The default System theme follows Windows where Qt reports the current scheme.
Use the panel buttons to restore Library, Scene or Properties. Shift+T toggles
the editor tools. In Materials choose Paint wall side, then Q for the preset
ring. Use the grid button in the node editor to toggle its own background.

Shift+C opens the 3D section handle. Choose All walls to see the full scene.
Select a picture in Properties to embed a local PNG or JPEG. The Window light
option in the render dialog applies only to that render.

The included .kriv examples are public synthetic projects. No apartment or game
files are part of this distribution. Work on a copy of your own projects.

Ctrl+N starts a room from interior measurements. D draws a custom perimeter.
Alt+1 switches between Plan and the last 3D view. Alt+2 switches Free and
Planner. T opens the transform wheel. Ctrl+T opens numeric placement.
In Planner, drag the lamp onto a clear part of a table. Hold Ctrl to move
between grid lines while retaining support. Check the height before release.
Use Alt+3 to compare with Rendered and Alt+4 for section handles.
The Controls page lets you change the command shortcuts.

One native acceptance pass (not yet performed for this experimental build):
1. Open living-room.kriv using File > Open. Change one item or a plan dimension.
2. File > Save As to a different .kriv file. Close the application.
3. Start kriv-qt.exe with the saved file and confirm the change remains.
4. Press F12, select a writable PNG destination, click Render and inspect PNG.
5. Save one English screenshot and run .\verify.ps1 to record the build and PNG.

REVISION.txt is the exact source revision; it must match the Linux release.
BUILD.txt and DEPENDENCIES-msys2.txt identify the compiler and dependencies.
DLLS.json records transitive imports and SHA-256 of the three local DLLs,
their sources and licenses. SHA256SUMS covers payload files.
See LICENSE, THIRD_PARTY_NOTICES.md, and licenses/ for distribution notices.
