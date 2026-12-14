#pragma once
#include <QColor>
#include <QPalette>
#include <QString>

namespace kriv::editor {
// The work surface and its controls share a level, not an outline per widget.
// Keep the OS palette intact for Light. Graphite controls use the relative
// luminance of the selected states without borrowing a chromatic accent.
inline constexpr auto desktop="#181818";
inline constexpr auto seam="#161616";
inline constexpr auto canvas="#3f3f3f";
inline constexpr auto header="#353535";
inline constexpr auto panel="#303030";
inline constexpr auto well="#282828";
inline constexpr auto row="#2b2b2b";
inline constexpr auto input="#1d1d1d";
inline constexpr auto section="#3d3d3d";
inline constexpr auto value="#545454";
inline constexpr auto highlight="#4e4e4e";
inline constexpr auto active="#717171";
inline constexpr auto ink="#d9d9d9";

inline bool graphite(const QPalette &palette) {
    return palette.window().color().lightness()<128;
}
inline QColor gutter(const QPalette &p) {
    return graphite(p)?QColor(seam):p.mid().color();
}
inline QColor toolbar(const QPalette &p) {
    return graphite(p)?QColor(header):p.button().color();
}
inline QString style(QString sheet,bool dark) {
    return sheet.replace("@desktop@",dark?desktop:"palette(window)")
        .replace("@seam@",dark?seam:"palette(mid)")
        .replace("@header@",dark?header:"palette(button)")
        .replace("@panel@",dark?panel:"palette(window)")
        .replace("@well@",dark?well:"palette(base)")
        .replace("@row@",dark?row:"palette(alternate-base)")
        .replace("@input@",dark?input:"palette(base)")
        .replace("@section@",dark?section:"palette(button)")
        .replace("@value@",dark?value:"palette(base)")
        .replace("@highlight@",dark?highlight:"palette(highlight)")
        .replace("@active@",dark?active:"palette(highlight)")
        .replace("@ink@",dark?ink:"palette(text)")
        .replace("@chevron@",dark?"graphite-chevron-down":"chevron-down");
}
}
