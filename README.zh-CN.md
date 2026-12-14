[English](README.md) | [Русский](README.ru.md) | [**简体中文**](README.zh-CN.md)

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

**按尺寸绘制房间、编辑 CAD，并在同一个原生工作空间中本地渲染。**

按室内净尺寸绘制房间，创建带约束的零件，再将其放在家具旁。平面图、3D、材质和节点编辑器共用一个 `.kriv` 文档及 Undo 历史。

[下载](https://github.com/romantrnt/kriv/releases) &ensp; [0.8.0 发布说明](docs/releases/0.8.0.md) &ensp; [操作与源码构建](qt/README.md) &ensp; [文档格式](docs/FORMAT.md)

## 同一间客厅的日景和夜景

| 白天 | 夜晚 |
| --- | --- |
| ![白天](https://raw.githubusercontent.com/romantrnt/kriv/ab7d7a17d55617e1132f0607d51b954fb3c92c50/tests/interaction/day-9a5e2156.png) | ![夜晚](https://raw.githubusercontent.com/romantrnt/kriv/ab7d7a17d55617e1132f0607d51b954fb3c92c50/tests/interaction/evening-9a5e2156.png) |

*Linux 0.8.0 构建 `9a5e2156` 的 Rendered 实时视图。相机位置不变，可以比较地板上的阳光和台灯照亮的区域。*

- 拖动家具时滚动滚轮即可旋转。在 Free 模式下，Move 箭头沿单轴移动，方块在平面内移动。按住 **T** 打开操作轮盘，**Ctrl+T** 精确输入坐标。 拖动时按住 **Ctrl** 可暂时关闭网格步进，同时保留地面或桌面的支撑高度与碰撞检查。松开 **Ctrl** 即恢复网格吸附。
- **Alt+1** 切换平面图与上次的 3D 视图，**Alt+2** 切换 Free 与 Planner，**Alt+3** 在当前视图和 Rendered 之间来回比较。**Alt+4** 显示或隐藏剖切面手柄。**Shift+M**、**Shift+G** 和 **Shift+L** 分别开关材质、几何和灯光节点。
- 在**属性**中选择向下、向前或向上的光束。转动灯具时，光束随之转动。选择 **Ember diffuser** 仅将当前灯具设为橙红色漫射光。**Original light** 可恢复模型本身的光源设置。[灯光与目录参数](docs/INTERIOR_RENDER.md#light-distribution)
- 绘画时双击，在光标处打开调色板。**Wall canvas** 将墙面展平。按 **Esc** 返回房间查看笔触。
- 按住中键环绕，**Shift** 加中键平移，右键打开上下文菜单。在 **Help → Controls** 中可以修改环绕和平移方案、移动轴按键以及主快捷键和备用快捷键。应用前请先解决按键冲突。点关闭按钮或再次选择 View 菜单中已勾选的命令即可关闭节点编辑器。
- 在 **更新 → 更新中心** 中检查 GitHub Releases。默认关闭启动检查。通过 SHA-256 校验后，使用 Windows Setup 安装的版本和本人目录下可写的 AppImage 可以选择 **更新并重启**，并在确认后安装。ZIP、tar.gz 和只读 AppImage 可另存经过校验的副本。系统包请使用 pacman 更新。[更新与恢复说明](docs/UPDATE_CENTER.md)

## 安装包与平台状态

请先查看[发布页](https://github.com/romantrnt/kriv/releases)上的实际文件列表。不要混用预览版与稳定版。用 `REVISION.txt` 或 `--revision` 确认所有软件包都对应同一个提交。

| 平台 | 安装包 | 状态与要求 |
| --- | --- | --- |
| Arch Linux x86-64 | `kriv-0.8.0-arch-portable-x86_64.tar.gz` | 包含 Qt、CAD、Cycles 和 OpenImageIO。解压后运行 `./run.sh`，无需 FUSE。 |
| Arch Linux x86-64 | `kriv-0.8.0-arch-x86_64.tar.gz` | 解压后在完整更新的 Arch 桌面运行，需要相应系统库和 OpenGL 3.3。 |
| Arch Linux x86-64 | `kriv-0.8.0-1-x86_64.pkg.tar.zst` | 对应的 pacman 包，安装 `kriv` 和 `kriv-qt` 命令。 |
| Linux x86-64 | `kriv-0.8.0-linux-x86_64.AppImage` | 与 Arch 版本的系统要求相同。添加执行权限后启动。 |
| Windows x64 | `kriv-0.8.0-windows-x64-setup.exe` | 仅为当前用户安装，无数字签名。普通 Windows 桌面交互仍待验证。 |
| Windows x64 | `kriv-0.8.0-windows-x64.zip` | **实验性构建，尚未验证普通 Windows 桌面运行。** 必须保留包含 DLL、插件和 `render/` 的整个目录。 |

请用 `SHA256SUMS` 校验下载的文件。包括 AppImage 在内的 Arch 版本面向 glibc 2.44、GLIBCXX 3.4.32 和 OpenGL 3.3，不适用于 Ubuntu 24.04。开发版 ZIP 不含独立 CPU Cycles。

```sh
sha256sum --check --ignore-missing SHA256SUMS
chmod +x kriv-0.8.0-linux-x86_64.AppImage
./kriv-0.8.0-linux-x86_64.AppImage
```

### 在 Arch 上运行

**便携版。** 在下载目录中确认此压缩包的校验结果为 OK，再解压并运行。升级时请将新版本解压到另一个目录。

```sh
sha256sum --check --ignore-missing SHA256SUMS
tar -xzf kriv-0.8.0-arch-portable-x86_64.tar.gz
cd kriv-0.8.0-arch-portable-x86_64
./run.sh --revision
./run.sh
```

**使用系统库的精简包。** 如果压缩包的文件名不含 `portable`，请改用以下命令：

```sh
sha256sum --check --ignore-missing SHA256SUMS
sudo pacman -Syu
sudo pacman -S --needed qt6-base qt6-svg opencascade openimageio opencolorio pugixml onetbb
tar -xzf kriv-0.8.0-arch-x86_64.tar.gz
cd kriv-0.8.0-arch-x86_64
./run.sh --revision
./run.sh
# 打开随包提供的公开示例：
./run.sh living-room.kriv
```

Wayland 环境按需安装 `qt6-wayland`，仍需可用的图形驱动。不要拆散解压文件。包内 `START.txt`、`ARCH-RUNTIME.txt` 和 `BUILD.txt` 说明该包的运行环境。

如改用对应的 pacman 包，请在下载目录执行：

```sh
sudo pacman -U ./kriv-0.8.0-1-x86_64.pkg.tar.zst
kriv
```

如需包含构建时固定 Qt、CAD 和图像库的个人副本，在解压后的 tar.gz 目录中执行：

```sh
python make-portable.py --download ../kriv-personal
../kriv-personal/run.sh
```

该可选辅助程序需要 Python 3.11+、`bsdtar` 和 `curl`。它先检查 pacman 缓存，仅在提供 `--download` 时下载缺失包，并按构建清单验证软件包及库的 SHA-256。主机 glibc、C++ 运行时、图形驱动与桌面库仍然必要。请将此个人副本留作自用。

### 在 Windows x64 上运行

在 PowerShell 中将 ZIP 哈希与已发布的 `SHA256SUMS` 比较，再解压整个归档并启动：

```powershell
Get-FileHash .\kriv-0.8.0-windows-x64.zip -Algorithm SHA256
Expand-Archive .\kriv-0.8.0-windows-x64.zip -DestinationPath .
.\kriv-0.8.0-windows-x64\kriv-qt.exe
```

Windows 打包流程会构建应用和渲染器，审核 DLL 依赖、许可证和源码，并执行基本的离屏项目读写测试。仍需在真实 Windows 桌面验证交互编辑、GPU 和 F12。

3D 需要当前可用的 OpenGL 3.3 驱动。独立的 `render/cycles.exe` 在 CPU 上渲染。无 Authenticode 发布者签名。不要只复制 EXE。普通桌面上仍待完成的验收步骤见包内 `README-Windows.txt` 和 `verify.ps1`。[Windows 构建与证据边界](docs/WINDOWS_RELEASE.md)

## 第一个项目

在启动页选择 **Arrange furniture**，直接进入带有光照的 Planner 三维视图。按 **Esc** 或单击卡片外部即可返回编辑器。直接打开项目文件时不显示启动页。

1. **Ctrl+N** 打开按室内净尺寸创建的房间模板，或创建空模型。**D** 绘制自定义轮廓，点击边长尺寸可输入长度。**P** 绘制隔墙，**O** 放置门。**Shift+D** 检查门扇开启范围，**Shift+P** 检查通道。
2. 选择家具并切换到 **Modeling**。**Free** 允许自由放置。**G** 后按 **X/Y/Z** 沿轴移动。**Planner** 添加吸附、支撑高度和放置检查。将小灯悬停到桌面上方，在松开鼠标前确认提示的表面和高度。按住 **T**，将指针移到扇区上并松开。在中心松开可取消。按 **Ctrl+T** 精确输入。
3. **Materials** 提供工作室光照预览。选择 **Paint wall side**，选中墙面后按住 **Q** 选择画笔。双击可保持调色板打开，设置颜色、大小、不透明度、预设和填充。**View → Material nodes…**、**Geometry nodes…** 打开受支持的物体节点图。**Shift+L** 打开灯光节点。
4. 用 **View → Place camera** 在平面图中设置相机位置和方向。按 **Shift+F** 在三维视图中自由飞行，按 **Enter** 保留新视角，按 **Esc** 返回原视角。用 **View → Save camera view** 将相机保存到项目中。
5. 按 **F12** 在编辑器中打开摄影模式。单击 **Pin A** 立即显示分屏对比。保持机位不变，调整光照。**Save preview…** 保存完整的当前画面 B，不含分隔线。包含 Cycles 的版本可另行启动 CPU 渲染。

按 **Ctrl+,** 打开偏好设置。

**L** 切换家具库，**Shift+T** 单独切换编辑器工具栏。渲染旁的三个按钮可恢复家具库、场景树和属性。**系统**主题跟随桌面，也可手动固定浅色或石墨色。节点画布的网格可单独开关。

![英文 Plan：标注尺寸的墙体、家具库、场景树和房间属性](docs/qt/070-plan-graphite.jpg)

*Linux 构建 `d566fc67` 中的公开房间，System 跟随深色桌面。*

## 房间、CAD 与场景工具

- 房间规划、约束草图、实体和家具保留在同一个项目。Free/Planner 切换放置策略，不移动几何体。
- 工具随 Planning、Modeling、Materials 切换。家具库、场景树和属性可分别恢复。
- 近距离取景时保留物体背后的墙。鼠标只拾取可见部分。临时剖切和房间聚焦不会改变平面图、GLB 或最终渲染。 [之前](docs/qt/070-closeup-before.jpg) &ensp; [重新打开后](docs/qt/070-closeup.jpg)
- 按视角显示时可以聚焦一个封闭房间。**Shift+C** 在三维视图中开启剖切。拖动箭头平移，拖动圆弧旋转，也可以翻转或精确输入。关闭控制柄即可在剖切状态下摆放家具。显示全部墙体后家具仍保留在原位。

[倾斜剖切](docs/qt/070-section.jpg) &ensp; [隐藏控制柄后摆放家具](docs/qt/070-section-furnish.jpg) &ensp; [房间聚焦](docs/qt/070-focus.jpg)

- 原生 QtNodes 工作区编辑受支持的灯光、材质和程序化几何图。墙面调色板和侧栏共享五个大小/不透明度预设。
- 文档介绍构造轴线/标高、墙体分层和显式面积数据，并说明格式与验证限制。
- Arch 套件包含独立本地 Cycles CPU 渲染器及对应 pacman 包。Windows x64 使用独立的实验性打包流程。

### 家具和装饰

要修改椅子，打开 **File → Browse models…**（**Ctrl+Shift+L**），选择类别，双击椅子。更换面料或调整靠背角度，再单击 **Save & place**。可在 **My models** 中继续编辑副本，原模型不变。

要载入外部 JSON 目录，请选择 **File → Open furniture library…**。条目优先使用清单里的 `preview` 图片。没有图片时，选中模型后立方体图标会变成缓存的三维缩略图。在列表下方用 **3D preview** 切换图片和模型。拖入前可以查看宽度、深度和高度。

![带有两种缩略图的家具条目](docs/qt/070-import-rows.jpg)

*Linux 构建 `7fe0a776`。使用同一个公开 GLB 展示两种缩略图来源。[内置家具图标与沙发预览](docs/qt/070-catalogue.jpg)。*

在 Planner 三维视图中拖动地毯时，地毯会沿地面滑动。拖到空白墙面时按住 **Alt** 即可挂上。随后可以沿墙面旋转，或选择 **Lay on floor** 放回地面。单击灯具可选中它，按住 **Alt** 单击可开关灯。

平面桌布是独立物体。在画框属性中嵌入本地 JPEG 或 PNG，选择[完整显示](docs/qt/070-print-fit.jpg)或[居中裁剪](docs/qt/070-print-crop.jpg)。在窗光设置中调节太阳方向、阴影柔和度、天空补光、灯光强度与曝光。项目可保存一份设置副本，F12 可单独选择效果。[视图和装饰](qt/README.md#room-views-and-decor)

[草图](docs/SKETCH.md) &ensp; [CAD / STEP](docs/CAD.md) &ensp; [构造参考](docs/DATUMS.md) &ensp; [墙体分层](docs/WALL_LAYERS.md) &ensp; [面积数据](docs/AREA_ZONES.md) &ensp; [物体节点](docs/OBJECT_NODES.md) &ensp; [灯光](docs/LIGHTING_NODES.md)

## 试用 CAD 零件

![原生新建项目对话框：工作室模板和室内净尺寸](docs/qt/070-new-project.jpg)

*Linux 构建 `0a9c6d17` 的原生对话框。独立零件可选 Empty model。*

打开 `cad-constrained.kriv`，选择支架，将 120 mm 边改为 140 mm。**K** 检查约束。执行 Undo/Redo，再保存一个新的 `.kriv` 后导出 STEP。STEP 携带实体几何。继续编辑约束时请重新打开项目。`mixed-constrained.kriv` 将房间和零件放在同一个文件。

## 材质、墙面绘制与渲染

![原生材质节点编辑器驱动带纹理的物体](docs/qt/070-shading-graphite.jpg)

*Linux 构建 `0a9c6d17` 中实际的材质节点工作区。*

![墙面调色板：颜色三角、五个预设缩略图和填充控件](docs/qt/070-ring-graphite.jpg)

*Linux 构建 `0a9c6d17` 中单独提取适配的 Krita Popup Palette。已选墙 1 的 A 面。墙面笔触和填充由 kriv 实现，不包含 Krita 笔刷引擎。*

| 中性光照 | 窗光 |
| --- | --- |
| ![Cycles A](docs/qt/070-cycles-neutral.jpg) | ![Cycles B](docs/qt/070-cycles-window.jpg) |

*Linux 构建 `bdaec564` 的公开场景。使用同一相机，分辨率为 640 × 400，Cycles CPU 每像素采样 32 次。两图为本地 F12 输出的 JPEG 副本。[渲染设置](docs/qt/070-render-dialog.jpg)。*

受支持的静态 GLB 家具可携带内嵌基础色纹理，材质乘数与粗糙度仍可编辑。GLB 导出求值后的场景、摄像机和受支持材质/灯光。保留 `.kriv` 才能继续编辑约束和节点图。Blender 是用于文档所述交换流程的独立可选应用。[材质](docs/MATERIALS.md) &ensp; [Blender](docs/BLENDER.md) &ensp; [Cycles 显示传递](docs/CYCLES_TRANSFER.md)

## 限制与项目保护

- 使用 **Save As**，在采用新格式功能前保留旧项目副本。当前 Qt 读取器支持文档版本 1–5。早期版本可能无法编辑新字段。
- Planner 碰撞、门扇和通道检查是设计辅助，不是建筑规范认证。Free 有意允许重叠及房间外放置。
- 编辑器支持有限的节点/GLB 子集，并不支持任意 Blender 图或所有 GLB 变体。真实蓝牙测量和更广硬件兼容性需要单独测试。
- 普通 Windows 桌面验收仍未完成，打包审计和离屏检查不能代替它。
- 恢复快照与已保存项目分开。Restore 打开未保存副本，覆盖自己的工作前请先检查。

## 从源码构建

在 Arch 上安装[原生指南](qt/README.md)列出的开发依赖，包括 CMake 3.21+、Ninja、C++20 编译器、Qt 6.4+ 开发包、Boost、Open CASCADE、OpenImageIO/OpenColorIO，以及固定 CADCraft 桥接所需的 Rust/Cargo。

```sh
./qt/package-linux.sh build/qt build/artifacts 2
unzip build/artifacts/kriv-qt-linux-x86_64.zip -d build/preview
./build/preview/run.sh --revision
./build/preview/run.sh
```

开发 ZIP 使用系统库，不含独立 Cycles。构建会获取固定校验和的 Eigen 3.4.0。`KRIV_EIGEN_SOURCE` 可提供本地归档。Arch 发行套件由 `qt/arch/package.sh` 组装，Windows 使用[独立流程](docs/WINDOWS_RELEASE.md)。CI 徽章链接实际工作流，并不认证所有实体桌面。

## 许可证与早期工作

kriv 原创代码、模拟示例和搬家纸箱标志采用 [MIT License](LICENSE)。这不会重新许可其他组件：Qt、Open CASCADE、PlaneGCS、独立 Krita 调色板/颜色三角库、QtNodes、CADCraft、Cycles、颜色/图像库和美术资源保留各自声明、源码和重新链接要求。

[第三方声明](THIRD_PARTY_NOTICES.md) &ensp; [Krita 提取适配](qt/third_party/krita_popup/NOTICE.md) &ensp; [美术资源来源](licenses/krita-icons/NOTICE.md) &ensp; [Tabler 来源](licenses/Tabler-SOURCES.md)

[Godot 0.4.2](docs/RELEASE-0.4.2.md) 介绍较早实现，当前原生源码位于 [qt/](qt/)。

[原生 Linux 0.6 版本](https://github.com/romantrnt/kriv/releases/tag/v0.6-cad-layout-candidate.4) | [0.6 验收存档](docs/qt/rc-0.6/README.md)。历史 Godot 源码保留在 [legacy/godot-workbench](https://github.com/romantrnt/kriv/tree/legacy/godot-workbench)。
