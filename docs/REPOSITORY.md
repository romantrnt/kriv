# Repository layout and verification

The default branch contains the active C++/Qt editor in `qt/`. Its unchanged application code comes from CAD candidate `9e8336bcb4037e213ca345a429ae200c964f577d`. The exact candidate remains on [release/0.6-cad-layout-candidate.4](https://github.com/romantrnt/kriv/tree/release/0.6-cad-layout-candidate.4).

The historical Godot source, root launcher, tests and workflow are preserved together on [legacy/godot-workbench](https://github.com/romantrnt/kriv/tree/legacy/godot-workbench), at `4f7922b53eba59e8756e4015628193cfb036dfa5`. Existing tags, released downloads and all history remain. Old `STUDIO.md`, `WORKBENCH.md` and v0.4.2 release notes describe those historical implementations.

## Current entry points

- `qt/package-linux.sh BUILD_DIR OUTPUT_DIR [JOBS]` builds and stages a Linux ZIP against the build distribution.
- Extract the ZIP and run its `run.sh`, with an optional local `.kriv` path.
- `--version` and `--revision` identify the actual executable. `BUILD.txt` records the runtime ABI and dependencies.
- `--verify DIR`, `--verify-cad DIR` and `--verify-sketch DIR` exercise the native widgets and synthetic documents.
- [Qt desktop checks](../.github/workflows/qt.yml) builds and launches an extracted package on Ubuntu 24.04. It does not publish tags or releases.

The accepted candidate passed [hosted Linux CI](https://github.com/romantrnt/kriv/actions/runs/49081470245). Separate local Arch and Ubuntu package acceptance is described with the actual release when published. A successful regression run does not establish every GPU driver, native Ubuntu Wayland or long-duration soak.

## Public assets

`assets/demo.kriv`, the catalog, CAD examples and Morning Room are synthetic. The screenshots under `docs/qt/rc-0.6/` were captured during candidate.4 acceptance; [provenance](qt/rc-0.6/README.md) records their source. No real apartment or HOZY assets belong in this repository or its releases.

The original moving-box mark is unchanged. Source and dependency attributions remain in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md). No Linguist language override is used; language statistics follow the files on the default branch.
