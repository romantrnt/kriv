# Workspace and physical layer integration

Isolated branch `candidate/workspace-wall-layers` starts at the accepted native
shell `861654314548e33aa9cd3b46130e8e77a82b89b6`. It integrates the accepted
wall/area/linear-PNG slice `a874f9d418f3ea53a65268afd61ac6adfcaea313`.
No user scene, desktop window, launcher or published branch is changed.

The shell's preferences, translations, contextual workspace and existing painting
remain intact. New room-area labels and the layer menu have EN/RU catalog entries.
The advanced layer dialog remains English, consistent with the existing partial
translation boundary. The linear PNG conversion still applies once to both final
preview and saved output. The base shell's third-party license boundary remains
as documented in WORKSPACE.md; this is a local integration, not a public release.

## Layer integration checks

- Native workspace scenario at normal scale passes, including actual CPU render.
- Layer geometry 57/57, area zones 20/20, construction datums 49/49,
  upstream CADCraft 9, native CADCraft 33/33 and parent motion pass.
- Integrated native layer scenario 23/23 plus 20/20 checks pass: real editor,
  material-bearing meshes, aperture volumes, exposed-side painting, Undo,
  v5 save/reopen, explicit classified areas and actual final PNG.
- Existing wall-paint and final-render regressions pass after their fixture
  preparation explicitly opens 3D in the new Plan-first shell. The product's
  initial view is not changed just to satisfy a test assumption.
- Real CPU Cycles scene/PNG-transfer tests pass, including reference 0.18 linear
  gray reaching display RGB 118 rather than 46.
- EN preferences acceptance passes, including the newly translated area-report
  checks. RU translation/preferences checks pass except the pre-existing narrow
  shell layout: at 820 × 600 logical pixels, the left library dock exceeds the
  available bounds. This is recorded as a limitation, not reported as a green run.

Logs are under `build/integration/`; frames and synthetic projects under
`evidence/`. `qt/tools/verify_headless.py` runs actual Qt Widgets input tests on
private Xvfb with isolated XDG settings, Mesa llvmpipe and no physical desktop.
The source build uses the ordinary CMake/Cargo path with an offline public cache.
The hash-identical CADCraft library was initially copied as a cache seed, but
Ninja still rebuilt the pinned Rust dependencies normally; no build bypass is used.

## Pending independent slices

At initial integration, `candidate/cadcraft-dynamic-input` still pointed to
`94db2e6`; its new files were uncommitted. The shell-release-fixes branch still
pointed to `8616543` with uncommitted changes. Neither working tree was copied.
Only subsequent exact committed candidates explicitly supplied for integration
are eligible for a separate step and native re-test.

Reproduce core checks with CTest `area-zones`, `wall-layers`,
`construction-datums`, `parent-motion`, `cadcraft-native`, `cadcraft-upstream`,
`standalone-cycles`, and `cycles-display-transfer`. Native entry points are
`--verify-workspace`, `--verify-layer-integration`, `--verify-wall-paint`,
`--verify-render`, `--verify-interface`. Use private preference directories and
fresh output paths; set `KRIV_CYCLES_RUNTIME` to the verified runtime. Run the
interface test twice in the same private settings directory: EN saves RU,
then the next process checks RU. `QT_SCALE_FACTOR=2` selects the high-DPI run.

## Lighting graph integration

The exact accepted graph `cdbcadba67ca0a88097be67c06de536b65f39b38` is merged
as a separate step, preserving its commit ancestry and QtNodes notices. Its full
native test passed EN/RU at both 100% and 200%, including Delete/Undo/reopen,
connections, typed values, and three actual CPU images per variant. The PNG
conversion remains active; measured pixel changes still verify intensity and
colour changes in the viewport and final render.

The long opening status is replaced by the localized `Lighting graph active.`.
Area and object statistics have explicit left padding. Layout acceptance checks
the short message, the gap before statistics, and the complete numeric text.
Actual EN/RU 200% first-open screenshots were inspected. A 3200×2200-pixel private
display gives the 200% test a usable logical desktop; the helper now accepts
`--screen` rather than constraining high-DPI windows to 700×500 logical pixels.

The combined native layer scenario also opens the graph in its authored layered
v5 room. Setting the graph is one Undo action, Undo/Redo preserves all layers,
and native save/reopen preserves both graph and physical layers exactly. It now
passes 23 base native checks and 25 combined checks. Evidence is under
`evidence/combined-layers/`, including `11-layered-light-graph.png` and
`layered-node-room.kriv`. Full graph matrix receipts are in
`evidence/nodes-{en,ru}-{1,2}/`; logs under `build/integration/`.

## Verified shell follow-up

The now committed and reported shell fix
`7d15d9bf5e5457982b868ac2f7ce7f12826d036b` (including `d9be488` and `e00c5c0`)
is integrated separately. The layer-aware area report keeps locale-aware numbers;
its tooltip and classified areas are preserved. Renderer translations use the
new placeholder forms while the linear reader and normalized PNG remain intact.
The build defines revision metadata only in the main and graph-receipt sources.

After this merge all eight CTest cases pass. Native layers pass 23+25 checks;
paint and renderer cancel/retry pass; EN/RU Preferences pass. The formerly failing
820-pixel Russian library bounds check now passes. The shell's own public runner
passes EN, RU 200%, built-in/external size preview, the bound public lamp click,
and the real 1280×800 CPU frame. That frame is technical evidence, not an approved
release cover. All four full graph-language/DPI runs pass again with the short
status and visible numeric statistics. Twelve exact JSON roundtrips include the
combined v5 layers-and-nodes scene and unchanged shipped v1–4 documents.

The public QA runner now recognizes a portable kit by its plugins and renderer,
not the mere existence of `lib/`: QtNodes also creates a build-time static-library
directory with that name. Logs use the `final-` prefix under `build/integration/`;
artifacts are under `evidence/final-*`. No working launcher or private scene is used.
