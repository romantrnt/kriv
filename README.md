<img align="right" width="72" height="72" src="assets/branding/kriv-mark.svg" alt="kriv moving box">

# kriv

**Measured rooms. Editable solids. One native workspace.**

A C++/Qt desktop editor for drawing a room from measurements, arranging furniture and building constrained CAD parts in the same plan and 3D scene.

[CAD candidate source](https://github.com/romantrnt/kriv/tree/release/0.6-cad-layout-candidate.4) · [Linux 0.6 RC](https://github.com/romantrnt/kriv/releases/tag/v0.6-cad-layout-candidate.4) · [Controls and build](qt/README.md) · [CAD workflow](docs/CAD.md)

![Morning Room in the accepted 0.6 CAD candidate: furniture and a chamfered CAD coffee plinth in the native rendered viewport](docs/qt/rc-0.6/morning-room-rendered.png)

Morning Room is a synthetic scene. These are live captures from source `9e8336bcb4037e213ca345a429ae200c964f577d`; the box mark and application UI are unchanged.

## From measurements to a room

Draw walls, enter finished dimensions in millimetres and add doors, windows and partitions. Place catalog furniture or an editable CAD body on the floor. Plan, 3D, the Outliner and Properties share the same document and selection.

Changing a wall carries adjoining partition endpoints in the same Undo step. Check a door sweep or a passage width before keeping the layout. Passage checking uses a 150 mm grid, an axis-aligned footprint and a nominal 1.8 m head height; it is a layout aid.

![Morning Room in Plan, with a selected chamfered plinth, its extrusion dimensions and room placement](docs/qt/rc-0.6/morning-room-plan.png)

## Build the part that belongs in the room

- Sketch a closed polygon and add driving dimensions and geometric constraints. The solver reports remaining degrees of freedom and conflicting rows.
- Extrude the profile into an editable solid, add bores and inspect sections. Change the feature values through Properties and the document's Undo history.
- Choose **Place in room…** to use that same solid in the layout. Its CAD features remain editable.
- Exchange supported solids through STEP. Imported bodies retain the documented import and transform limits; they do not become an invented feature history.

![Native constrained-sketch editor: selected driving length, a six-edge profile and zero remaining degrees of freedom](docs/qt/rc-0.6/sketch-constraints.png)

[Build a bracket step by step](docs/CAD.md) · [Constraint verification route](docs/SKETCH.md) · [Versioned room format](docs/FORMAT.md)

## Materials and Blender

Import static GLB furniture with supported embedded base-colour textures, adjust its colour multiplier and roughness, and save it with the room. Export geometry, supported mapped materials, camera and lights as a Blender-compatible GLB.

The key-light workflow opens Blender's native Shader Editor. Supported values, links, node positions and Multiply Clamp settings return to the room in one Undo step. Blender is installed separately; the supported node and GLB subsets are explicit in the guides.

[Material support and fallbacks](docs/MATERIALS.md) · [Blender workflow](docs/BLENDER.md) · [Exact controls and limits](qt/README.md#format-and-blender)

## Current release status

The current CAD source is **0.6-cad-layout-candidate.4**, revision `9e8336bc`. It is a release candidate, not a stable release. The exact source passed [hosted Qt/Linux package checks](https://github.com/romantrnt/kriv/actions/runs/49081470245), including launching the extracted archive and the room, CAD and sketch scenarios.

Download the published [Linux 0.6 RC](https://github.com/romantrnt/kriv/releases/tag/v0.6-cad-layout-candidate.4) for Arch x86-64 or Ubuntu 24.04 amd64. Both archives come with SHA-256 checksums. The earlier Qt preview below does not include the new CAD workspace.

<details>
<summary>Earlier published Qt room-planning preview</summary>

[Download v0.5-qt-preview.3 for Linux x86-64](https://github.com/romantrnt/kriv/releases/download/v0.5-qt-preview.3/kriv-0.5-qt-preview.3-linux-x86_64.zip) · [Its release notes](https://github.com/romantrnt/kriv/releases/tag/v0.5-qt-preview.3)

This older Arch-built preview uses compatible system Qt 6.11.2, a matching XCB or Wayland plugin and OpenGL 3.3 for 3D views. Extract it with all files together and run `./run.sh`. Its source and scope are preserved at its tag.

</details>

## Build and run the current source

Use Linux x86-64, CMake 3.21+, Ninja, a C++20 compiler, Qt 6.4+ development packages for Widgets, OpenGL Widgets, SVG and Test, Boost headers and Open CASCADE modeling/STEP development libraries. The packaging script fetches checksum-pinned Eigen 3.4.0; `KRIV_EIGEN_SOURCE` selects a local archive for offline builds.

```sh
./qt/package-linux.sh build/qt dist 2
unzip dist/kriv-qt-linux-x86_64.zip -d dist/kriv
cd dist/kriv
./run.sh
```

The archive is built for that distribution's Qt, C++ runtime and Open CASCADE. Read `BUILD.txt` before moving a binary to another system. An interrupted session offers **Restore as unsaved copy**, **Later** or **Discard recovery** when reopening the matching document; normal saved files exclude the private source path and recovery identity.

[Installation, examples and controls](qt/README.md) · [Verification and repository layout](docs/REPOSITORY.md)

## Earlier Godot work

[Godot Workbench source](https://github.com/romantrnt/kriv/tree/legacy/godot-workbench) · [v0.4.2-alpha download and notes](https://github.com/romantrnt/kriv/releases/tag/v0.4.2-alpha)

The Godot implementation remains in that branch, tags and Git history. The default branch contains the active native Qt implementation.

## License and source

kriv's original code, synthetic scenes and moving-box mark are MIT licensed. The live plan includes attributed CADCraft routines; the CAD workspace uses Open CASCADE and the replaceable PlaneGCS library with their applicable licenses and source. Qt uses the system runtime, and Blender is a separate installation.

[License](LICENSE) · [Third-party notices and source references](THIRD_PARTY_NOTICES.md) · [PlaneGCS build and replacement](qt/third_party/planegcs/README.md)
