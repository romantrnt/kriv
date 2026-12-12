# Third-party notices

Original application code, furniture meshes, procedural materials, icons, generated sound and demonstration fixtures: KRIV Room contributors, MIT. See LICENSE.

Godot Engine 4.7.2: MIT, Godot Engine contributors. The Linux package uses the official native release export template. See licenses/Godot-LICENSE.txt and licenses/Godot-COPYRIGHT.txt for the engine and its bundled third-party notices. Engine sources: https://github.com/godotengine/godot and https://github.com/godotengine/godot-builds.

No proprietary game code, binaries, graphics, fonts or sound are distributed. No private apartment photos or reconstructed private scene are included. All demonstration graphics and audio are original project assets.

The kriv mascot in docs/readme/mascot.svg and assets/branding/kriv.png is an original hand-drawn design by kriv contributors, MIT. It contains no third-party mascot or game artwork.

CADCraft-derived drafting code in src/cadcraft_drafting.gd: copyright (c) 2026 ArtCraft Team and the CADCraft contributors. MIT, selected from the upstream MIT OR Apache-2.0 terms. See licenses/CADCraft-MIT.txt and docs/WORKBENCH.md for the source files, exact commit, and upstream NOTICE. No CADCraft branding or DWG dependencies are included.

The optional Blender script operates through a separately installed Blender executable and standard glTF. kriv does not ship Blender source or binaries.


The Qt candidate uses system Qt libraries. The repository does not distribute those libraries in the Qt preview archive. The CADCraft attribution listed above also applies to `qt/src/drafting.hpp`. The Blender Python tool runs in a separately installed Blender through its public API and contains no copied Blender source.

## Native CAD candidate

- **Open CASCADE Technology** by Open Cascade SAS and contributors. The CAD workspace links Open CASCADE 7.9.3 (`V7_9_3`, `a016080bf6738d6aeae020badee4e888ad1540a5)) for B-rep construction, Boolean operations, solid analysis, triangulation and STEP. It uses LGPL-2.1-or-later with the OCCT exception. The Arch Linux review bundle carries the unmodified shared libraries from `opencascade 1:7.9.3-3`, the two license texts and the corresponding upstream and packaging source archives. Use `KRIV_OCCT_LIBRARY_DIR` to substitute ABI-compatible libraries. [OCCT source and license](https://github.com/Open-Cascade-SAS/OCCT/tree/a016080bf6738d6aeae020badee4e888ad1540a5) · [Arch packaging source](https://gitlab.archlinux.org/archlinux/packaging/packages/opencascade/-/tree/67aa1c3d121ef99a55227ea89b8fafbcb76b9821)
- **Tabler Icons**, Paweł Kuna. The three original outline SVGs `polygon`, `box` and `circle-dot`, Tabler Icons v3.30.0, commit `a90ddb1fb22fbb28bcafcace6a43fe66ff1f16e2`. The MIT copyright and permission are included in `licenses/Tabler-MIT.txt`. [Upstream SVGs](https://github.com/tabler/tabler-icons/tree/a90ddb1fb22fbb28bcafcace6a43fe66ff1f16e2/icons/outline)
- The Plan reuses the existing CADCraft ports for profile snapping and dimension annotations. The CAD evaluator and native Qt controls are kriv code. Revit's model/view organization and Properties workflow were visual and interaction references. [Autodesk Revit interface](https://help.autodesk.com/cloudhelp/2026/ENU/Revit-GetStarted/files/GUID-7793667D-5657-4382-9BEC-F7CB6AC8F53E.htm) · [Official tour](https://www.autodesk.com/learn/ondemand/tutorial/revit-user-interface-tour)
