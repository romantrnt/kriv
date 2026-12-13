# General preferences candidate

This is a separate `candidate/preferences-20261213` branch after the saved workspace shell `7d15d9b`. The working installation and shortcut are unchanged. Open Edit > Preferences or Ctrl+Comma. The resizable native dialog has searchable settings, eight categories, staged section/factory reset, Apply, OK and Cancel. Search is across categories; section reset is disabled during search to avoid resetting a different hidden group. Theme is previewed; Cancel restores the last applied palette. Language changes still require a normal restart.

## Connected user settings

- Navigation: right-button or middle-button orbit, Shift+middle pan, orbit sensitivity and axis inversion, wheel sensitivity/inversion, and pointer/centre anchoring of plan zoom. Left selection/dragging is retained.
- Shortcuts: named workspace QActions, with clear buttons, saved mappings, exact/prefix conflict checks and preservation of factory secondary bindings. Existing text-input shortcut protection remains. Deep sketch/context gestures without QActions are not remappable in this pass.
- Units and snapping: metre/millimetre display for property positions/thickness, previews and cursor coordinates, displayed decimal precision, planner furniture grid and plan snap-capture radius. Model coordinates stay in metres, areas stay in square metres, exact CAD drawing input stays in millimetres. CAD placement retains its separate 1 mm step; Free placement bypasses the furniture grid.
- Recovery: idle delay of the existing recovery-copy timer. Recovery remains enabled; this does not change its locking, size cap, restore prompts or explicit saves.
- View: initial view for new windows; live plan grid and construction-axis visibility.
- Output: width, height, samples, CPU thread count, output folder and PNG name used by newly created render dialogs. Project lights/materials/camera are unchanged.
- Libraries: add a validated manifest through QFileDialog, remove registrations, reload the current catalogue and persist registrations. Removing/resetting a registration does not delete files or already embedded/placed furniture.

Settings use QSettings under `preferences/`, with theme/language at existing `interface/` and manifests at existing `catalog/manifests`. Defaults/reset never overwrite project files. All new visible preferences text is English/Russian through Qt translation catalogs. Advanced non-preferences dialogs retain the documented partial translation limits in INTERFACE.md.

## Reference and reuse

Structure was checked against Blender `v4.5.3` [space_userpref.py](https://github.com/blender/blender/blob/v4.5.3/scripts/startup/bl_ui/space_userpref.py), which carries GPL-2.0-or-later and uses bpy/RNA panels. Its Python code is not vendored or executed. The Qt dialog is an independent implementation against actual kriv controllers. Native Qt Widgets components are used directly, including QFileDialog, QKeySequenceEdit, QSettings, QFormLayout and QScrollArea; no browser shell or additional UI runtime is introduced. QKeySequenceEdit's maximum-length option is guarded for Qt >=6.5; clear buttons are available at the existing Qt >=6.4 baseline. See [Qt documentation](https://doc.qt.io/qt-6/qkeysequenceedit.html).

## Focused checks and limits

The public `prefs-en,prefs-ru200,prefs-defaults` cases in `qt/tools/qa-workspace.py` use an isolated authenticated display and a disposable profile. They cover actual keyboard/dialog input, search and empty results, shortcut collision rejection/remapping, section reset, full reset/Cancel and committed reset over three real launches, native checkbox state, actual middle-button camera motion/wheel zoom, millimetre property values, planner/free placement, recovery timer, PNG defaults and a real public library manifest selected through Qt's file dialog. No private apartment or HOZY is used. Screenshots are actual Qt captures at 100% and 200%, not mockups. The QA process forces Qt's file dialog to keep it inside its private display; ordinary runs retain the platform file picker.

Physical Windows, alternate pointer hardware and full 3D navigation presets are not claimed. This is not a complete Blender keymap or a complete translation of every legacy editing dialog. Private apartment acceptance and the too-dark public CPU render remain the separate shell handoff limitations; Preferences does not mask them.

### System appearance

A new profile follows **System**. On Linux the desktop Settings portal can request dark (1) or light (2) and update that choice while kriv is open. No preference (0) uses the Qt colour scheme when available, then the contrast of the original desktop window and text colours. Dark uses neutral Graphite. Light restores light controls. Select **Light** or **Graphite** to pin the appearance independently of desktop changes. A manual choice is remembered on Save. Cancel restores the previous mode.

The previous release saved either `system` or `graphite`. A missing key and the old `system` value both follow the desktop. A saved `graphite` or `light` stays explicit. No scene data is migrated.
