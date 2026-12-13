# Appearance and interface language

Open **Edit > Preferences…** (`Ctrl+,`). The separate general-preferences branch adds the connected groups documented in [PREFERENCES.md](PREFERENCES.md). Theme previews immediately. Cancel restores the previous palette. System uses the platform style and palette; Graphite uses flat neutral colours and palette-aware tool icons. The choice is stored by `QSettings` under `interface/theme` and `interface/language`, separately from the document and workspace layout.

English, Russian and the system language are available. A language change takes effect on the next normal launch. This preserves the open editor and its document instead of reconstructing the hand-written panels. System language currently selects Russian for a Russian locale and English otherwise.

The first Russian catalog covers the main menus and tools, furniture-library controls and built-in labels, scene-tree branches, properties, CAD feature inspector and the main PNG export dialog. User document, object and imported asset names remain unchanged. Counts use Qt numerus forms; translated messages use QString placeholders. Catalog category data and file-format identifiers stay language-independent.

## Remaining English areas

This is not a complete application translation. Advanced opening, exact-transform, measurement and section dialogs; sketch-constraint editors and canvas prompts; parts of extrusion, hole and STEP dialogs; recovery and Blender-graph dialogs; viewport drawing instructions; undo-operation descriptions; model, OCCT and solver diagnostics still contain English. The Preferences dialog states this limitation.

## Build and focused verification

Qt 6.4 or newer is supported. In addition to the existing modules, install Qt LinguistTools (`qt6-tools-dev` and `qt6-tools-dev-tools` on Ubuntu, `mingw-w64-ucrt-x86_64-qt6-tools` on MSYS2). CMake compiles and embeds `qt/i18n/kriv_en.ts` and `kriv_ru.ts`; the application strings need no external translation files at runtime. A local Linux kit also carries the standard Qt Russian dialog translations.

`kriv-qt --verify-interface <output-directory> <public-example.kriv>` exercises the real Qt Widgets window, native menus, keyboard preferences, live theme preview/cancel and persisted choices without editing the document. Run in a disposable `XDG_CONFIG_HOME`. For a two-launch check, start with English/System, then relaunch with the saved Russian/Graphite preferences and `QT_SCALE_FACTOR=2`. Native menus need an active window; Wayland direct synthetic test events do not provide compositor input serials, so the automated check uses an isolated authenticated Xwayland session.

Actual Linux screenshots and results are generated locally under `build/interface-evidence/`. Windows build dependencies are updated, but Windows runtime and native platform-theme changes have not been verified in this pass. The application source, public examples and translations contain no private scene or imported user assets.
