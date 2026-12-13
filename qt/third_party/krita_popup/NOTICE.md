# Krita Popup Palette · Qt extraction

Copyright 2009 Vera Lukman, 2011 Sven Langkamp, 2016 Scott Petrovic.
GNU Library General Public License version 2 only (LGPL-2.0-only). See LICENSE.

Upstream [kis_popup_palette.cpp](https://github.com/KDE/krita/blob/5bb9beeeebf9bda4abf61a1c982dd4bea9fc4128/libs/ui/kis_popup_palette.cpp)
and [kis_popup_palette.h](https://github.com/KDE/krita/blob/5bb9beeeebf9bda4abf61a1c982dd4bea9fc4128/libs/ui/kis_popup_palette.h).

Changed by kriv contributors on 2026-12-13. This Qt 6 library extracts the one-row
calculatePresetLayout and createPathFromPresetIndex paths, findPresetSlot, the
background and clipped high-DPI image passes from paintEvent, and the hover and
sigChangeActivePaintop selection path. It adds a persistent active outline,
keyboard navigation and a release-in-the-pressed-slot check. The host supplies
images and names in place of KisFavoriteResourceManager and owns the popup window.
No canvas rotation, tag database, multi-row layout, color history, paintop engine,
resource manager or GPL HUD is linked. Presets are physical wall settings in kriv.

Modification and reverse engineering for debugging modifications are permitted.
The complete library source, CMake project and license are included. The full host
source archive under sources/ is provided for rebuilding and relinking. Replace
the corresponding shared library in lib on Linux or beside the EXE on Windows.

Kriv added a short, optional radial hover transition to the display paths.
The original hit paths are stationary. The independent helper
`radial_motion.hpp` is by kriv contributors and shared with the transform
wheel. The modified Krita source remains LGPL-2.0-only.
