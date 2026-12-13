# Third-party notices

## Qt Linux archive

The archive contains kriv application code, original furniture meshes, the synthetic woven chair and procedural materials, the moving-box mark and synthetic examples under MIT. See `LICENSE`. The 0.7.0 portable Arch kit includes replaceable Qt shared libraries with notices and corresponding source. The development ZIP uses system Qt. Arch supplies the GCC shared runtimes separately. The optional light editor and renderer run in a separately installed Blender through its public Python API and standard glTF.

- **Open CASCADE Technology** by Open Cascade SAS and contributors. The CAD workspace links Open CASCADE 7.9.3 (`V7_9_3`, `a016080bf6738d6aeae020badee4e888ad1540a5)) for B-rep construction, Boolean operations, solid analysis, triangulation and STEP. It uses LGPL-2.1-or-later with the OCCT exception. The Arch Linux review bundle carries the unmodified shared libraries from `opencascade 1:7.9.3-3`, the two license texts and the corresponding upstream and packaging source archives. Use `KRIV_OCCT_LIBRARY_DIR` to substitute ABI-compatible libraries. [OCCT source and license](https://github.com/Open-Cascade-SAS/OCCT/tree/a016080bf6738d6aeae020badee4e888ad1540a5) · [Arch packaging source](https://gitlab.archlinux.org/archlinux/packaging/packages/opencascade/-/tree/67aa1c3d121ef99a55227ea89b8fafbcb76b9821)
- **PlaneGCS** by Konstantinos Poulios and FreeCAD contributors. The sketch editor links the replaceable `libkriv-planegcs.so`, built from the solver shipped with FreeCAD 1.1.1 at `0108fd4b4850cc46e625b60e53cea7a7bbe69f8d` under LGPL 2.1 (the upstream headers say GNU Library GPL version 2 or later). The ZIP includes the library sources, changes, its build recipe and license alongside it. **Eigen** 3.4.0 by the Eigen contributors is compiled with `EIGEN_MPL2_ONLY`; the archive carries the matching source and license. **Boost Graph** headers use BSL-1.0. The shared-library build and replacement instructions are in `sources/planegcs/README.md`. [FreeCAD source](https://github.com/FreeCAD/FreeCAD/tree/0108fd4b4850cc46e625b60e53cea7a7bbe69f8d/src/Mod/Sketcher/App/planegcs) · [Eigen](https://gitlab.com/libeigen/eigen/-/tree/3.4.0) · [Boost Graph](https://www.boost.org/libs/graph/)
- **Tabler Icons**, Paweł Kuna. The original outline SVGs listed in [Tabler-SOURCES.md](licenses/Tabler-SOURCES.md), Tabler Icons v3.30.0, commit `a90ddb1fb22fbb28bcafcace6a43fe66ff1f16e2`. The MIT copyright and permission are included in `licenses/Tabler-MIT.txt`. [Upstream SVGs](https://github.com/tabler/tabler-icons/tree/a90ddb1fb22fbb28bcafcace6a43fe66ff1f16e2/icons/outline)
- **Native CADCraft integration**: `qt/cadcraft` links the unmodified `cadcraft-engine` crate and its `doc`, `geom`, `render`, `color`, `constraints` and `fonts` dependencies at revision `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0`, under MIT. Copyright (c) 2026 ArtCraft Team and the CADCraft contributors. The adapter calls real Drawing/EntityKind, render::build, select::pick and snap::osnap from the Qt Plan. It does not embed CADCraft brand assets or launch its GUI. `Cargo.lock` pins transitive sources, including craft-libs `85856141f16244b6487273426b6b72973bc1225c`. [Exact use and limits](docs/CADCRAFT.md); [resolved Linux dependency index](licenses/cadcraft/DEPENDENCIES.json) and [license/notice texts](licenses/cadcraft/THIRD_PARTY_LICENSES.txt). CADCraft MIT permission is in `licenses/CADCraft-MIT.txt`; each dependency retains its listed terms, including Unicode/BSD/IJG where applicable. No DWG/acadrust dependency is linked by this slice.
- The Plan also uses selected drafting routines from CADCraft at `8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0`. They were ported to `qt/src/drafting.hpp` under the MIT option. Copyright (c) 2026 ArtCraft Team and CADCraft contributors. See `licenses/CADCraft-MIT.txt` and the [upstream NOTICE](https://github.com/storytold/cadcraft/blob/8273ef22d6170d81c2aeec8bcf5d53d9f8c02ff0/NOTICE).
- Revit's model/view organization and Properties workflow were visual and interaction references. The shipped controls are implemented in Qt. [Autodesk Revit interface](https://help.autodesk.com/cloudhelp/2026/ENU/Revit-GetStarted/files/GUID-7793667D-5657-4382-9BEC-F7CB6AC8F53E.htm) · [Official tour](https://www.autodesk.com/learn/ondemand/tutorial/revit-user-interface-tour)

## Historical Godot downloads

The earlier Linux artifacts used Godot Engine's official native export template under MIT. Find the matching engine notice and source links with the [v0.4.2-alpha release](https://github.com/romantrnt/kriv/releases/tag/v0.4.2-alpha) and the [license directory at its source tag](https://github.com/romantrnt/kriv/tree/v0.4.2-alpha/licenses). For the former Godot Workbench's CADCraft port, see [Workbench source attribution](https://github.com/romantrnt/kriv/blob/4f7922b53eba59e8756e4015628193cfb036dfa5/docs/WORKBENCH.md).

## Krita Popup Palette

The one-row preset layout, high-DPI preset painting, hit tests and selection code
from Krita's kis_popup_palette.cpp and .h are adapted in a separate shared library.
Copyright 2009 Vera Lukman, 2011 Sven Langkamp and 2016 Scott Petrovic.
LGPL-2.0-only. See [modifications and authors](qt/third_party/krita_popup/NOTICE.md)
and [license](qt/third_party/krita_popup/LICENSE). Packages contain sources/krita-popup,
licenses/krita-popup and the corresponding kriv sources for rebuilding and relinking.

## Krita colour triangle

Cyrille Berger (2008), LGPL-2.1-or-later. kriv uses a Qt 6 adaptation of
`KoTriangleColorSelector.cpp` and `KoTriangleColorSelector.h` from
[Krita commit 5bb9beee](https://github.com/KDE/krita/tree/5bb9beeeebf9bda4abf61a1c982dd4bea9fc4128/libs/widgets).
The hue wheel, saturation/value triangle, cursor geometry and pointer selection
come from those files. The adapter uses sRGB QColor instead of Krita's
internal colour pipeline. The LGPL component is built as a separate shared
library. Its source, build instructions and license are installed with the
application under `sources/krita-triangle` and `licenses/krita-triangle`.

## QtNodes

The native lighting editor uses QtNodes from https://github.com/paceholder/nodeeditor,
commit a3f11b9bc41785cac65d7b1e4fdea7828a501199 (BSD-3-Clause).
See licenses/QtNodes-BSD-3-Clause.txt. Its Lucide icon shapes use ISC;
see licenses/QtNodes-Lucide-ISC.txt. Source provenance is recorded in
qt/third_party/qtnodes/PROVENANCE.md. The kriv adapter is original C++ code.

## Interior display pipeline

OpenColorIO 2.5.1 (BSD-3-Clause) performs the explicitly named ACES SDR display
transform. The built-in ASWF studio config is part of that library. See
`licenses/colour/OpenColorIO-BSD-3-Clause.txt`. OpenImageIO reads float EXR
(Apache-2.0; complete upstream notice in
`licenses/colour/OpenImageIO-Apache-2.0.txt`). No Blender colour configuration or
HOZY shader, asset or binary is bundled with kriv. Runtime dependencies retain
their own licenses. The local package dependency inventory is not a relicensing
of the separately licensed components documented above and in the package.

## Palette swatches in 0.7.0

The public native build uses an original QAbstractButton swatch implementation.
It does not compile or link the experimental GPL Krita HUD. The LGPL Krita colour
triangle remains a separate shared library with its complete adapter/source and
license included. Historical HUD research files retain their original license and
are not application code in this build.

## Krita artwork

Six unmodified paint, fill and popup SVGs by Timothée Giet (CC BY-SA 4.0) and five CC0 preview images from Krita 4 Default Resources (Deevad and contributors). See [asset provenance and license texts](licenses/krita-icons/NOTICE.md). The previews select kriv diameter and opacity pairs.
