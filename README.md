<img align="right" width="96" height="96" src="docs/readme/mascot.png" alt="">

# kriv

[![Headless checks](https://github.com/romantrnt/kriv/actions/workflows/check.yml/badge.svg)](https://github.com/romantrnt/kriv/actions/workflows/check.yml) [![MIT](https://img.shields.io/badge/license-MIT-637582?style=flat-square)](LICENSE)

**Arrange furniture in a native 3D room, then set exact dimensions and wall clearances.** Built with Godot 4.

[**Download for Linux x86_64**](https://github.com/romantrnt/kriv/releases/download/v0.4.2-alpha/KRIV-Room-0.4.2-alpha-linux-x86_64.zip) · [Alpha release notes](https://github.com/romantrnt/kriv/releases/tag/v0.4.2-alpha)

![kriv running on Linux](docs/images/workspace.png)

[Native drag-and-drop recording](https://github.com/romantrnt/kriv/releases/download/v0.4.2-alpha/kriv-0.4.2-native-interaction.mp4) · [Selected furniture](docs/images/inspector.png) · [Measured outline](docs/images/outline.png)

## What works

- Create rectangular or irregular rooms with physical walls, floor, ceiling, doors and editable window openings. Edit wall endpoints, length and angle in Room; dimensions in Plan follow the geometry.
- Drag furniture from the catalog into the room with a live footprint preview. Escape and invalid drops leave the document and undo history unchanged. A catalog click is also available.
- Move, rotate and resize furniture with grid/wall snapping, collisions, exact coordinates and editable wall clearances. Compare layouts and measure distances and angles.
- Check an 80cm passage and the complete 0–90° door swing, including collisions between the endpoints.
- Import separate GLB furniture roots or measured room metadata, with explicit unit conversion. Save embedded models and reopen without the original files.
- Undo/redo, local autosave, material colours, perspective/plan/inside views. The fixed inspector appears on selection; controls are listed in Help. A navigation gizmo snaps to all six axis views and drags to orbit.

The demonstration models, procedural materials, hand-drawn mascot, control icons and sound are original. Project files stay local; there are no accounts or uploads.

## Run on Linux

Download the [**Linux x86_64 alpha**](https://github.com/romantrnt/kriv/releases/download/v0.4.2-alpha/KRIV-Room-0.4.2-alpha-linux-x86_64.zip). [Release notes](https://github.com/romantrnt/kriv/releases/tag/v0.4.2-alpha). Extract it, keep the executable and PCK together, then run:

```sh
chmod +x KRIV-Room.x86_64 run.sh
./run.sh
```

To add the application launcher and icon for your user, run `python3 install_launcher.py` from the extracted folder. It refuses to overwrite an unrelated launcher.

Vulkan Forward+ was verified on an NVIDIA GeForce RTX 2060. The executable uses the Godot release template; no browser or installed Godot is needed. An OpenGL fallback can be selected with `./run.sh --rendering-method gl_compatibility --rendering-driver opengl3`, but that fallback has not had graphical QA. Windows and macOS builds are not provided.

## Build from source

Open `project.godot` in official **Godot 4.7.2** and run F5. There are no Godot plugins to install.

For a native Linux release, install the matching official export templates in your chosen Godot environment and export preset `Linux`. The included helper also accepts explicit isolated tools:

```sh
python3 tools/export_native.py --godot /path/to/Godot --template /path/to/linux_release.x86_64
```

It writes the executable and PCK under `build/` and restores the original export preset afterwards. [Document/import format](docs/FORMAT.md).

## Verification and limits

**Alpha 0.4.2**. The UI and scene presentation are still under active review. The final native release passed 118 assertions on Linux: closed/irregular rooms, real window geometry, furniture input and collision, measurements, door sweep, undo/redo, import failure recovery and embedded save/open. Cold-start, selected-object, Import and Save states were inspected on the GPU. CI checks model and scenario behaviour headlessly; it does not certify graphics. [Verification](docs/VERIFICATION.md).

Outline area is measured at wall centre lines; wall thickness and partitions are not deducted. This is not a room-zone area schedule.

One floor, one ceiling height, up to 24 outline vertices, straight partitions and rectangular exterior windows/doors. Furniture collision uses oriented boxes and conservatively fills mesh gaps. Passage checking is approximate, not a building-code assessment. Merged GLBs are not automatically split into semantic furniture. Supported objects do not yet follow a moving table. Gamepad, listening tests, long-session usability and large imports need more work. No exact parity with another game's camera or interaction timing is claimed.

<details>
<summary>Selected furniture and window editing</summary>

![Selected furniture in a separate inspector](docs/images/inspector.png)
![Window openings in an irregular room](docs/images/windows.png)

</details>

## License

[MIT](LICENSE). Godot and bundled dependency notices are in [licenses](licenses/) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
