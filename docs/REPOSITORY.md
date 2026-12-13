# Repository layout and verification

The default branch contains the active C++/Qt editor in `qt/`. Its 0.7.0 application code comes from frozen source `a1eabbab4c911ecbe95782dc3b2bd6083ce2387a`, the common source for the Arch and Windows packages. The historical 0.6 candidate remains on [release/0.6-cad-layout-candidate.4](https://github.com/romantrnt/kriv/tree/release/0.6-cad-layout-candidate.4).

The historical Godot source, root launcher, tests and workflow are preserved together on [legacy/godot-workbench](https://github.com/romantrnt/kriv/tree/legacy/godot-workbench), at `4f7922b53eba59e8756e4015628193cfb036dfa5`. Existing tags, released downloads and all history remain. Old `STUDIO.md`, `WORKBENCH.md` and v0.4.2 release notes describe those historical implementations.

## Current entry points

- `qt/package-linux.sh BUILD_DIR OUTPUT_DIR [JOBS]` builds and stages a Linux ZIP against the build distribution.
- Extract the ZIP and run its `run.sh`, with an optional local `.kriv` path.
- `--version` and `--revision` identify the actual executable. `BUILD.txt` records the runtime ABI and dependencies.
- `--verify DIR`, `--verify-cad DIR` and `--verify-sketch DIR` exercise the native widgets and synthetic documents.
- [Qt desktop checks](../.github/workflows/qt.yml) builds and launches an extracted package in an Arch container. It does not publish tags or releases.

Frozen 0.7.0 passed [Arch package and desktop checks](https://github.com/romantrnt/kriv/actions/runs/49138253661) and [Windows packaging and DLL audit](https://github.com/romantrnt/kriv/actions/runs/49138253669). The Windows interactive desktop remains unverified. The Arch binaries target current Arch, not Ubuntu 24.04. A successful regression run does not establish every GPU driver or a long-duration soak.

## Public assets

`assets/demo.kriv`, the catalog, CAD examples and Morning Room are synthetic. The screenshots under `docs/qt/rc-0.6/` were captured during candidate.4 acceptance; [provenance](qt/rc-0.6/README.md) records their source. No real apartment or HOZY assets belong in this repository or its releases.

The original moving-box mark is unchanged. Source and dependency attributions remain in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md). No Linguist language override is used; language statistics follow the files on the default branch.
