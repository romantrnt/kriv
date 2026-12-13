# Krita colour triangle
Cyrille Berger, copyright 2008. LGPL-2.1-or-later.

Upstream: https://github.com/KDE/krita/tree/5bb9beeeebf9bda4abf61a1c982dd4bea9fc4128/libs/widgets

This library adapts the original KoTriangleColorSelector wheel, triangle, mouse hit testing,
and selector cursors. It uses Qt 6 events and QColor in sRGB in place of Krita's internal
colour renderer and selector interface. Krita colour profiles and the full popup palette
are outside this component.

The source and license ship with the package. You may build a modified compatible library
with CMake and replace the shared library beside the Windows executable or under lib on
Linux. Debugging modifications to this library is allowed under its LGPL terms.
