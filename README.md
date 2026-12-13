<img align="right" width="64" height="64" src="assets/branding/kriv-mark.svg" alt="kriv">

# kriv 0.7.0

[![Qt desktop checks](https://github.com/romantrnt/kriv/actions/workflows/qt.yml/badge.svg?branch=integration%2Fdesktop-070)](https://github.com/romantrnt/kriv/actions/workflows/qt.yml?query=branch%3Aintegration%2Fdesktop-070)
[![Headless checks](https://github.com/romantrnt/kriv/actions/workflows/check.yml/badge.svg?branch=integration%2Fdesktop-070)](https://github.com/romantrnt/kriv/actions/workflows/check.yml?query=branch%3Aintegration%2Fdesktop-070)
[![Windows build](https://github.com/romantrnt/kriv/actions/workflows/windows-compatibility.yml/badge.svg?branch=integration%2Fdesktop-070)](https://github.com/romantrnt/kriv/actions/workflows/windows-compatibility.yml?query=branch%3Aintegration%2Fdesktop-070)

Draw in measured units, model a part and place it in a room. The plan, 3D views, editable sketches and materials share a single `.kriv` document.

[Releases](https://github.com/romantrnt/kriv/releases) · [0.7.0 notes / Примечания / 版本说明](docs/releases/0.7.0.md) · [Build and controls](qt/README.md) · [Format](docs/FORMAT.md) · [Русский](#русский) · [中文](#中文)

This branch is for integration. Check the release tag and the package's `REVISION.txt` before comparing results. The badges show branch checks. A Windows build alone does not establish desktop compatibility.

![English plan with the scene tree, furniture library and drawing tools](docs/qt/070-plan-graphite.jpg)

*Planning, public living room example. Linux build d566fc67 with System following a dark desktop.*

## Try it

The three switches next to Render restore Library, Scene and Properties. **L** toggles the library independently of the **Shift+T** editor tools. **System** follows desktop appearance. Choose **Light** or **Graphite** for a persistent override.

1. Open the built-in room, or press **Ctrl+N** to create one using inside measurements. **D** draws a custom outline. Click an edge dimension to type its length. **P** draws a partition, **O** places a door. Use **Shift+D** and **Shift+P** for door swing and passage checks.
2. Select a piece of furniture in Plan. Choose **Modeling**. In **Free**, move with **G** and constrain with **X**, **Y** or **Z**. **T** gives exact placement in either policy. Choose **Planner** in the editor header for surface placement and fit checks. Drag a small lamp over a table and check the proposed height before releasing.
3. Use **Materials** for a studio preview. Choose **Paint wall side**, select a wall face and press **Q** for brush size, colour, opacity and fill. Open **View → Material nodes…** or **Geometry nodes…** to edit the supported graphs below the view. **Shift+L** opens lighting nodes.
4. Choose **View → Place camera** to set a position and direction in Plan. Use **View → Save camera view** and save the document to keep one framing and lens preset. **F12** renders a PNG locally in packages with Cycles. **Ctrl+,** opens preferences.

![3D grid, axis navigator, selection and item properties](docs/qt/070-materials-graphite.jpg)

*The same room after editing the plan and the sofa material. Linux build d566fc67.*

![Shading workspace with editable material nodes](docs/qt/070-shading-graphite.jpg)

*Material nodes driving a textured object in the native viewport, Linux build 0a9c6d17.*

![Native wall palette and five brush thumbnails](docs/qt/070-ring-graphite.jpg)

*The [Krita Popup Palette extraction](qt/third_party/krita_popup/NOTICE.md) in 0a9c6d17. Wall 1, side A is selected and Fill is available. The five presets adjust diameter and opacity.*

![Room with daylight and an active lamp, rendered in Cycles](docs/qt/070-cycles.jpg)

*F12 output from the public room in Linux build c93dc06d. This is a JPEG copy of a 640 × 400 CPU render. [Render dialog](docs/qt/070-render-dialog.jpg).*

[Saved close-up before the wall visibility fix](docs/qt/070-closeup-before.jpg) · [Same view after reopening](docs/qt/070-closeup.jpg)

The public sofa scene in 0a9c6d17 and 083b9a8b shows the corrected cutaway in the interactive viewport. Both captures use the same saved lens and framing.

## Try a CAD part

![Studio template with 3.8 by 2.8 m inside measurements](docs/qt/070-new-project.jpg)

*New project in Linux build 0a9c6d17. Choose Empty model for an independent part.*

Open `cad-constrained.kriv`, select the bracket and edit its 120 mm edge to 140 mm. Use **K** to inspect constraints. Undo and redo, then save a new `.kriv` before exporting STEP. The STEP solid carries geometry. Reopen the project to continue editing its constraint history. `mixed-constrained.kriv` places the two workflows in one file.

[Sketches](docs/SKETCH.md) · [CAD and STEP](docs/CAD.md) · [Construction references](docs/DATUMS.md) · [Wall layers](docs/WALL_LAYERS.md) · [Material and geometry nodes](docs/OBJECT_NODES.md) · [Lighting](docs/LIGHTING_NODES.md)

## Packages and builds

For the Arch x86-64 review kit, install the runtime packages in [the native guide](qt/README.md) and run `./run.sh` inside the extracted folder, or use `pacman -U` on its matching package. For Windows x64, use the separate experimental build if listed. Ubuntu 24.04 is outside this binary target. The ordinary development ZIP has no standalone renderer.

For a personal copy without a system install, run `python make-portable.py --download ../kriv-personal` inside the unpacked Arch kit. The helper checks cached packages first, then requests missing files from official Arch mirrors. It verifies every package and library against the build manifest. The resulting folder still uses the host graphics stack, glibc and C++ runtime. Keep this copy private.

```sh
./qt/package-linux.sh build/qt build/artifacts 2
unzip build/artifacts/kriv-qt-linux-x86_64.zip -d build/preview
./build/preview/run.sh --revision
./build/preview/run.sh
```

## Русский

Три кнопки рядом с рендером возвращают каталог, дерево сцены и свойства. **L** переключает каталог независимо от панели инструментов **Shift+T**. Оформление по умолчанию следует за системой. Светлую тему и графит можно закрепить вручную.

В одном файле можно начертить помещение, построить деталь по эскизу и расставить мебель. **Ctrl+N** открывает шаблоны с внутренними размерами. **D** начинает произвольный контур, **T** открывает точный ввод. В свободном режиме предметы можно двигать по осям. В планировщике перед отпусканием лампы проверьте название опоры и высоту. **Q** открывает палитру при покраске стены. Сохраните проект для дальнейшего редактирования. В сборке с Cycles **F12** выводит PNG.

## 中文

渲染按钮旁的三个开关可恢复家具库、场景树和属性面板。**L** 切换家具库，**Shift+T** 独立切换工具栏。主题默认跟随系统，也可以手动固定为浅色或石墨色。

在同一个 `.kriv` 项目中绘制房间、编辑参数化零件并摆放家具。按 **Ctrl+N** 选择模板并输入室内净尺寸，按 **D** 绘制轮廓。自由模式支持沿轴移动，规划模式会提示支撑面和高度。两种模式都可以按 **T** 精确输入。涂墙时按 **Q** 打开调色板。保存项目可保留草图和编辑参数。在包含 Cycles 的版本中，按 **F12** 可在本机渲染 PNG。

## Earlier releases and licenses

The [Godot 0.4.2 archive](docs/RELEASE-0.4.2.md) documents an earlier application. Current desktop sources live in [qt](qt/). kriv code is [MIT licensed](LICENSE). See [third-party notices](THIRD_PARTY_NOTICES.md), [Tabler sources](licenses/Tabler-SOURCES.md) and [Krita artwork](licenses/krita-icons/NOTICE.md) for separate components and their terms.
