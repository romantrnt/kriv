kriv 0.7.0 for Windows x64
Windows: experimental; runtime not yet verified.

Extract the entire ZIP to a writable directory, preserving subdirectories.
Open kriv-qt.exe. No installer, administrator rights or subscription is needed.
A current graphics driver providing OpenGL 3.3 is required for the 3D viewport.
The bundled render/cycles.exe performs final rendering on the CPU.
Do not copy just the EXE: the DLLs, plugins and render directory are required.

The included .kriv examples are public synthetic projects. No apartment or game
files are part of this distribution. Work on a copy of your own projects.

One native acceptance pass (not yet performed for this experimental build):
1. Open living-room.kriv using File > Open. Change one item or a plan dimension.
2. File > Save As to a different .kriv file. Close the application.
3. Start kriv-qt.exe with the saved file and confirm the change remains.
4. Press F12, select a writable PNG destination, click Render and inspect PNG.
5. Save one English screenshot and run .\verify.ps1 to record the build and PNG.

REVISION.txt is the exact source revision; it must match the Linux release.
BUILD.txt and DEPENDENCIES-msys2.txt identify the compiler and dependencies.
DLLS.json records the transitive binary imports. SHA256SUMS covers payload files.
See LICENSE, THIRD_PARTY_NOTICES.md, and licenses/ for distribution notices.
