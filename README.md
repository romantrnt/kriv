<img align="right" width="72" height="72" src="assets/branding/kriv-mark.svg" alt="kriv moving box">

# kriv

Draw a room from measurements, set finished wall dimensions and openings, arrange furniture, check clearances, and render the result.

[Download the Qt preview for Linux x86-64](https://github.com/romantrnt/kriv/releases/download/v0.5-qt-preview.3/kriv-0.5-qt-preview.3-linux-x86_64.zip) · [Release notes](https://github.com/romantrnt/kriv/releases/tag/v0.5-qt-preview.3) · [Installation and controls](qt/README.md) · [Room file format](docs/FORMAT.md)

![Plan view with measured walls and furniture in the Qt preview](docs/qt/plan.png)

## Native CAD candidate

The current desktop candidate adds constrained sketches, editable solids and STEP to the room editor. It also previews embedded base-colour textures and exports mapped furniture and parquet to Blender. [Material exchange](docs/MATERIALS.md) [Sketch verification route](docs/SKETCH.md) · [CAD workflow and format limits](docs/CAD.md). The download above is the published Qt room-planning preview.

## Build and run the Qt editor

The Qt prerelease runs on Linux x86-64 with Qt Widgets and OpenGL 3.3 for 3D views. The downloadable build was tested with Qt 6.11.2 on X11 and Wayland. It uses a compatible system Qt runtime and the corresponding platform plugin.

To build from source, install CMake 3.21+, Ninja, a C++20 compiler, Eigen 3.4.0 and Boost development headers, the Open CASCADE modeling and STEP development libraries, and the Qt 6 development packages for Widgets, OpenGL Widgets, SVG and Test. The native CADCraft module also needs Rust and Cargo. See the [drafting guide](docs/CADCRAFT.md). Then run:

```sh
cmake -S qt -B build/qt -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/qt --parallel 2
./build/qt/kriv-qt
```

Extract the download to one folder and run `./run.sh` or `./run.sh living-room.kriv`. Use `./run.sh --verify ./evidence` to run the acceptance scenario and capture the native window. See [installation and controls](qt/README.md) for the current source build and published preview links.

## From a drawing to a rendered room

- Draw walls and edit the finished dimensions in the plan. Assign a reading in millimetres to the selected wall, preview the result, then apply. Adjust wall thickness, doors and windows and check the door sweep or a passage width.
- Drag furniture from the catalog. Plan and the four viewport shading modes share the same room and selection. Use the Outliner or the scene to select objects. Use exact transforms or inspect an X or Z section when you need more detail.
- Open the key light in Blender’s Shader Editor and apply the graph back to the room. Node values, links, positions and Multiply’s Clamp setting travel with the room file and support Undo. Save the room as `.kriv` or export the geometry, camera and lights as a Blender-compatible GLB.

![The furnished room in kriv after applying a Blender light graph](docs/qt/rendered.png)

[Native Blender lighting editor](docs/qt/blender-nodes.png) · [How the two applications connect](docs/BLENDER.md)

[Viewport and panels](docs/qt/viewport-panels.png) · [Solid 3D](docs/qt/solid.png) · [Door sweep](docs/qt/door-sweep.png) · [Qt format support and limits](qt/README.md#format-and-blender)

## Earlier Godot release

[Download v0.4.2-alpha for Linux x86-64](https://github.com/romantrnt/kriv/releases/download/v0.4.2-alpha/KRIV-Room-0.4.2-alpha-linux-x86_64.zip). Extract the archive and run `./run.sh` with the executable and PCK beside it. This release uses Godot. Its existing controls, platform requirements, and examples are described in [the published release guide](docs/RELEASE-0.4.2.md).

## License

kriv is [MIT licensed](LICENSE). The plan uses selected MIT-licensed CADCraft drafting routines. Qt is linked through the system runtime. The Blender export uses standard glTF and an independently installed Blender. [Third-party notices](THIRD_PARTY_NOTICES.md) · [CADCraft source attribution](qt/README.md#reused-source-and-assets)
