[**English**](README.md) | [Русский](README.ru.md) | [简体中文](README.zh-CN.md)

<img align="right" width="64" height="64" src="assets/branding/kriv-mark.svg" alt="kriv">

[![Arch Linux: x86-64](https://img.shields.io/badge/Arch_Linux-x86--64-1793D1?style=flat-square&logo=archlinux&logoColor=white)](https://github.com/romantrnt/kriv/releases)
[![Windows x64: experimental](https://img.shields.io/badge/Windows_x64-experimental-9A6A26?style=flat-square)](docs/WINDOWS_RELEASE.md)
[![C++: 20](https://img.shields.io/badge/C%2B%2B-20-3776AB?style=flat-square)](qt/CMakeLists.txt)
[![Rust: CADCraft bridge](https://img.shields.io/badge/Rust-CADCraft_bridge-6B7280?style=flat-square&logo=rust&logoColor=white)](qt/cadcraft/Cargo.toml)
[![Qt: 6](https://img.shields.io/badge/Qt-6-486A43?style=flat-square&logo=qt&logoColor=white)](qt/CMakeLists.txt)
[![Source license: MIT](https://img.shields.io/badge/Source_license-MIT-6B7280?style=flat-square)](LICENSE)
[![Qt integration checks](https://github.com/romantrnt/kriv/actions/workflows/qt.yml/badge.svg?branch=main)](https://github.com/romantrnt/kriv/actions/workflows/qt.yml?query=branch%3Amain)
[![Windows build](https://github.com/romantrnt/kriv/actions/workflows/windows-compatibility.yml/badge.svg)](https://github.com/romantrnt/kriv/actions/workflows/windows-compatibility.yml)

# kriv 0.8.0

**Measured rooms, editable CAD and local rendering in one native workspace.**

Draw a room from inside measurements, build a constrained part and place it beside furniture. Plan, 3D, materials and node editors share one `.kriv` document and Undo history.

[Downloads](https://github.com/romantrnt/kriv/releases) &ensp; [0.8.0 release notes](docs/releases/0.8.0.md) &ensp; [Controls and source build](qt/README.md) &ensp; [Document format](docs/FORMAT.md)

## The same furnished room in daylight and evening

| Daylight | Evening |
| --- | --- |
| ![Daylight](https://raw.githubusercontent.com/romantrnt/kriv/ab7d7a17d55617e1132f0607d51b954fb3c92c50/tests/interaction/day-9a5e2156.png) | ![Evening](https://raw.githubusercontent.com/romantrnt/kriv/ab7d7a17d55617e1132f0607d51b954fb3c92c50/tests/interaction/evening-9a5e2156.png) |

*Live Rendered view in the 0.8.0 Linux build `9a5e2156`. Follow the sunlight across the floor, then switch on the table lamps without moving the camera.*

- Drag furniture and roll the wheel to turn it. In Free, the Move arrows constrain one axis and the squares constrain two. Hold **T** for context tools or press **Ctrl+T** for coordinates. Hold **Ctrl** during a drag to move between grid lines. The floor or tabletop still supports the item and collisions still block the drop. Release **Ctrl** to snap again.
- **Alt+1** swaps Plan and the last 3D view. **Alt+2** switches Free and Planner. **Alt+3** compares the current view with Rendered. **Alt+4** hides or restores the handles of an active section. Toggle material, geometry and light nodes with **Shift+M**, **Shift+G** and **Shift+L**.
- In **Properties**, aim a light down, forward or up. The beam turns with the fixture. Choose **Ember diffuser** for orange-red light on just this item. **Original light** restores its own emitters. [Lighting and catalogue settings](docs/INTERIOR_RENDER.md#light-distribution)
- Double-click while painting to bring the palette to your pointer. **Wall canvas** lays the face flat. Press **Esc** to see your strokes in the room.
- Use the middle button to orbit, **Shift** and the middle button to pan, and right-click for context actions. Use **Help → Controls** to change the orbit and pan scheme, movement axis keys and primary or alternate shortcuts. Resolve any conflicts before applying. The checked View commands and the panel close buttons both dismiss node editors.
- Open **Updates → Update center** to check GitHub Releases. Startup checks are off by default. After SHA-256 verification, installed Windows Setup builds and writable AppImages in a directory you own offer **Update and restart** with confirmation. Portable ZIP, tar.gz and read-only AppImage users can save a verified copy. Use pacman for the system package. [Update and recovery details](docs/UPDATE_CENTER.md)

## Packages and platform status

Check which files are available on the [releases page](https://github.com/romantrnt/kriv/releases). Do not mix a preview with a stable release. Match `REVISION.txt` or the output of `--revision` to the same source commit for every package.

| Platform | Package | Status and requirements |
| --- | --- | --- |
| Arch Linux x86-64 | `kriv-0.8.0-arch-portable-x86_64.tar.gz` | Includes Qt, CAD, Cycles and OpenImageIO. Extract the folder and use `./run.sh`. No FUSE required. |
| Arch Linux x86-64 | `kriv-0.8.0-arch-x86_64.tar.gz` | Extract and run on a fully updated Arch desktop with the required system libraries and OpenGL 3.3. |
| Arch Linux x86-64 | `kriv-0.8.0-1-x86_64.pkg.tar.zst` | Matching pacman package. Installs `kriv` and `kriv-qt`. |
| Linux x86-64 | `kriv-0.8.0-linux-x86_64.AppImage` | Same Arch runtime baseline. Make the file executable and launch it. |
| Windows x64 | `kriv-0.8.0-windows-x64-setup.exe` | Per-user install, unsigned. Interactive Windows desktop testing is still outstanding. |
| Windows x64 | `kriv-0.8.0-windows-x64.zip` | **Experimental. Normal Windows desktop runtime not yet verified.** Keep the entire folder, including DLLs, plugins and `render/`. |

Verify the matching file in `SHA256SUMS`. The Arch binaries, including the AppImage, target glibc 2.44, GLIBCXX 3.4.32 and OpenGL 3.3. Ubuntu 24.04 is outside this target. The development ZIP omits standalone CPU Cycles.

```sh
sha256sum --check --ignore-missing SHA256SUMS
chmod +x kriv-0.8.0-linux-x86_64.AppImage
./kriv-0.8.0-linux-x86_64.AppImage
```

### Run on Arch

**Portable archive.** From the download directory, check that the archive is listed as OK, then launch it from its own folder. To upgrade, unpack into a new folder.

```sh
sha256sum --check --ignore-missing SHA256SUMS
tar -xzf kriv-0.8.0-arch-portable-x86_64.tar.gz
cd kriv-0.8.0-arch-portable-x86_64
./run.sh --revision
./run.sh
```

**Smaller archive with system libraries.** Use these commands instead if the filename does not contain `portable`:

```sh
sha256sum --check --ignore-missing SHA256SUMS
sudo pacman -Syu
sudo pacman -S --needed qt6-base qt6-svg opencascade openimageio opencolorio pugixml onetbb
tar -xzf kriv-0.8.0-arch-x86_64.tar.gz
cd kriv-0.8.0-arch-x86_64
./run.sh --revision
./run.sh
# Open the included public example:
./run.sh living-room.kriv
```

On Wayland, install `qt6-wayland` as needed. A working graphics driver is still required. Keep the extracted files together. `START.txt`, `ARCH-RUNTIME.txt` and `BUILD.txt` describe that package's environment.

To install the matching pacman package instead, run from its download directory:

```sh
sudo pacman -U ./kriv-0.8.0-1-x86_64.pkg.tar.zst
kriv
```

For a personal copy with the build's pinned Qt, CAD and imaging libraries, run this inside the extracted tarball:

```sh
python make-portable.py --download ../kriv-personal
../kriv-personal/run.sh
```

This optional helper requires Python 3.11+, `bsdtar` and `curl`. It checks the pacman cache first and downloads missing packages only with `--download`, verifying package and library SHA-256 against the build manifest. The host's glibc, C++ runtime, graphics drivers and desktop libraries remain necessary. Keep this personal copy for your own use.

### Run on Windows x64

In PowerShell, compare the ZIP's hash with the published `SHA256SUMS`, extract the whole archive and launch the application:

```powershell
Get-FileHash .\kriv-0.8.0-windows-x64.zip -Algorithm SHA256
Expand-Archive .\kriv-0.8.0-windows-x64.zip -DestinationPath .
.\kriv-0.8.0-windows-x64\kriv-qt.exe
```

Windows packaging checks build the application and renderer, audit DLL dependencies, licences and sources, and perform a minimal offscreen project round trip. The interactive desktop, GPU and F12 still need testing on Windows.

A current OpenGL 3.3 driver is required for 3D. The separate `render/cycles.exe` renders on the CPU. No Authenticode signature is provided. Do not copy only the EXE. Follow `README-Windows.txt` and `verify.ps1` inside the package for the still-required desktop acceptance pass. [Windows build and evidence boundaries](docs/WINDOWS_RELEASE.md)

## First project

Choose **Arrange furniture** on the start screen for a lit 3D view in Planner. **Esc** or a click outside the card returns to the editor. Opening a project directly skips the card.

1. **Ctrl+N** opens room templates with inside measurements or an empty model. **D** draws a custom outline. Click an edge dimension to type a length. **P** draws partitions and **O** places doors. **Shift+D** checks door swing. **Shift+P** checks passages.
2. Select furniture and choose **Modeling**. **Free** permits unconstrained placement. **G**, then **X/Y/Z**, moves along an axis. **Planner** adds snapping, support-height and fit checks. Hover a small lamp over a table and inspect the proposed surface and height before releasing. Hold **T**, point to a sector and release. Release at the centre to cancel. **Ctrl+T** opens exact placement.
3. Choose **Materials** for a studio preview. Use **Paint wall side**, select a face and hold **Q** to pick a brush. Double-click to keep colour, size, opacity, presets and fill open. **View → Material nodes…** and **Geometry nodes…** open the supported object graphs. **Shift+L** opens lighting nodes.
4. Set a position and direction in Plan with **View → Place camera**. **Shift+F** lets you fly through the 3D view. Press **Enter** to keep the framing or **Esc** to go back. **View → Save camera view** stores a camera in the project.
5. Press **F12** to open Photo in the editor. **Pin A** starts a split view. Change the light without moving the camera. **Save preview…** writes the full current image (B), without the split. Start a CPU render separately in a kit with Cycles.

**Ctrl+,** opens Preferences.

**L** toggles Library independently of **Shift+T** for editor tools. The three switches beside Render restore Library, Scene and Properties. **System** follows desktop appearance. **Light** and **Graphite** are persistent overrides. The node canvas has its own grid toggle.

![English Plan with measured walls, furniture library, scene tree and room properties](docs/qt/070-plan-graphite.jpg)

*Public room in Linux build `d566fc67`, with System following a dark desktop.*

## Room, CAD and scene tools

- Room planning, constrained sketches, solids and furniture stay in the same project. The Free/Planner selector changes placement policy without moving the geometry.
- Tools follow Planning, Modeling and Materials. Library, Scene and Properties can be reopened independently.
- Close framing preserves the wall behind the object. Mouse picking follows the visible part of the model. Temporary sections and room focus do not alter the drawing, GLB or final render. [Before](docs/qt/070-closeup-before.jpg) &ensp; [After reopening](docs/qt/070-closeup.jpg)
- **By angle** can focus on one enclosed room. **Shift+C** opens **Section** in 3D. Pull the arrow, drag either arc, flip the side or use **Exact**. Switch off **Handles** to furnish the cut view. **All walls** restores the full view without moving the furniture.

[Inclined section](docs/qt/070-section.jpg) &ensp; [Working with handles hidden](docs/qt/070-section-furnish.jpg) &ensp; [Room focus](docs/qt/070-focus.jpg)

- The native QtNodes workspace edits the supported lighting, material and procedural geometry graphs. The wall palette and side panel share five size/opacity presets.
- Construction axes/levels, wall layers and explicit area data are documented with their format and verification limits.
- The Arch kit brings standalone local Cycles CPU rendering and a matching pacman package. Windows x64 has a separate experimental packaging path.

### Furniture and finishes

To edit a chair, open **File → Browse models…** (**Ctrl+Shift+L**), pick a category and double-click the chair. Change the fabric or the back angle and choose **Save & place**. Find the editable copy in **My models**. The original is unchanged.

For an external JSON catalogue, use **File → Open furniture library…**. Each imported row uses the manifest’s `preview` where available. Without one, the cube changes to a cached 3D thumbnail after selection. Use **3D preview** below the list to switch between the supplied image and the live model. Check width, depth and height before dragging.

![Imported chair shown in two rows, with a cached thumbnail and a supplied preview](docs/qt/070-import-rows.jpg)

*Linux build `7fe0a776`. The same public GLB demonstrates both thumbnail sources. [Built-in icons and sofa preview](docs/qt/070-catalogue.jpg).*

In 3D Planner, drag a rug along the floor. Hold **Alt** over a clear wall face to hang it. Turn it in the plane of the wall, or choose **Lay on floor**. A click selects a lamp; **Alt**-click switches it on or off.

A flat tablecloth is a separate object. In Picture properties, embed a local JPEG or PNG and choose [Fit](docs/qt/070-print-fit.jpg) or [Crop](docs/qt/070-print-crop.jpg). Edit sun direction, shadow softness, sky fill, lamps and exposure in **Window light**. Save one settings copy in the project or override the look for F12. [Room views and decor](qt/README.md#room-views-and-decor)

[Sketches](docs/SKETCH.md) &ensp; [CAD / STEP](docs/CAD.md) &ensp; [Construction references](docs/DATUMS.md) &ensp; [Wall layers](docs/WALL_LAYERS.md) &ensp; [Area data](docs/AREA_ZONES.md) &ensp; [Object nodes](docs/OBJECT_NODES.md) &ensp; [Lighting](docs/LIGHTING_NODES.md)

## Try a CAD part

![New-project dialog with a studio template and inside dimensions](docs/qt/070-new-project.jpg)

*Native dialog in Linux build `0a9c6d17`. Choose Empty model for an independent part.*

Open `cad-constrained.kriv`, select the bracket and change its 120 mm edge to 140 mm. **K** inspects constraints. Undo and redo, then save a new `.kriv` before exporting STEP. STEP carries the solid's geometry. Reopen the project to continue editing its constraints. `mixed-constrained.kriv` keeps the room and part together.

## Materials, wall paint and rendering

![Native material-node editor driving a textured object](docs/qt/070-shading-graphite.jpg)

*Real material-node workspace in Linux build `0a9c6d17`.*

![Wall palette with a colour triangle, five preset thumbnails and fill controls](docs/qt/070-ring-graphite.jpg)

*The separate Krita Popup Palette extraction in Linux build `0a9c6d17`. Wall 1, side A is selected. kriv implements wall strokes and fill. The Krita brush engine is not included.*

| Neutral | Window light |
| --- | --- |
| ![Cycles A](docs/qt/070-cycles-neutral.jpg) | ![Cycles B](docs/qt/070-cycles-window.jpg) |

*Public example on Linux `bdaec564`. Same camera, 640 × 400 pixels, 32 samples per pixel in Cycles CPU. JPEG copies of the local F12 output. [Render settings](docs/qt/070-render-dialog.jpg).*

Supported static GLB furniture can carry embedded base-colour textures. Material multiplier and roughness remain editable. GLB exports an evaluated scene, camera and supported materials/lights. Preserve the `.kriv` file to keep editable constraints and graphs. Blender is a separate optional application for the documented interchange workflow. [Materials](docs/MATERIALS.md) &ensp; [Blender](docs/BLENDER.md) &ensp; [Cycles display transfer](docs/CYCLES_TRANSFER.md)

## Limits and project safety

- Use **Save As** and keep an older project copy before using new-format features. The current Qt reader supports document versions 1–5. Supported new fields may not be editable in older releases.
- Planner collision, door and passage checks are design aids, not building-code certification. Free intentionally permits overlap and positions outside the room.
- The editor supports a focused node/GLB subset, not arbitrary Blender graphs or every GLB variant. Physical Bluetooth measurements and wider hardware compatibility require separate testing.
- The Windows desktop pass remains outstanding. Package audit and offscreen checks do not replace it.
- Recovery snapshots are separate from the saved project. Restore opens an unsaved copy. Review it before overwriting your work.

## Build from source

On Arch, install the development prerequisites described in [the native guide](qt/README.md). They include CMake 3.21+, Ninja, a C++20 compiler, Qt 6.4+ development packages, Boost, Open CASCADE, OpenImageIO/OpenColorIO and Rust/Cargo for the pinned CADCraft bridge.

```sh
./qt/package-linux.sh build/qt build/artifacts 2
unzip build/artifacts/kriv-qt-linux-x86_64.zip -d build/preview
./build/preview/run.sh --revision
./build/preview/run.sh
```

This development ZIP uses system libraries and omits standalone Cycles. The build fetches checksum-pinned Eigen 3.4.0. `KRIV_EIGEN_SOURCE` can supply a local archive. The Arch release kit is assembled by `qt/arch/package.sh`. Windows follows [its separate procedure](docs/WINDOWS_RELEASE.md). CI badges link to actual workflows and do not certify every physical desktop.

## License and earlier work

Original kriv code, synthetic examples and the moving-box mark use the [MIT License](LICENSE). This does not relicense bundled components: Qt, Open CASCADE, PlaneGCS, the separate Krita palette/triangle libraries, QtNodes, CADCraft, Cycles, colour/image libraries and artwork retain their own notices and source/relinking requirements.

[Third-party notices](THIRD_PARTY_NOTICES.md) &ensp; [Krita extraction](qt/third_party/krita_popup/NOTICE.md) &ensp; [Artwork provenance](licenses/krita-icons/NOTICE.md) &ensp; [Tabler sources](licenses/Tabler-SOURCES.md)

[Godot 0.4.2](docs/RELEASE-0.4.2.md) documents an earlier implementation. Current native sources are in [qt/](qt/).

[Native 0.6 Linux release](https://github.com/romantrnt/kriv/releases/tag/v0.6-cad-layout-candidate.4) | [0.6 acceptance archive](docs/qt/rc-0.6/README.md). The historical Godot source remains on [legacy/godot-workbench](https://github.com/romantrnt/kriv/tree/legacy/godot-workbench).
