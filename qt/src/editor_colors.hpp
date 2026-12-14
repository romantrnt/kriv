#pragma once
#include <QColor>
#include <QPalette>
#include <QString>

namespace kriv::editor {
// The work surface and its controls share a level, not an outline per widget.
// Light inherits OS surface and text roles. Graphite controls use the relative
// luminance of the selected states without borrowing a chromatic accent.
// An uninterrupted band between the application bars and every editor.
// The menu's native corner widget is outside the QSS content box.
inline constexpr int divider=6;
inline constexpr int menuRadius=6;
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
    return sheet.replace("@divider@",QString::number(divider)+"px")
        .replace("@menuRadius@",QString::number(menuRadius)+"px")
        .replace("@workspaceActive@",dark?panel:"#cfcfcf")
        .replace("@toolActive@",dark?section:"#d8d8d8")
        .replace("@railHover@",dark?"#3a3a3a":"#dfdfdf")
        .replace("@railActive@",dark?"#494949":"#cfcfcf")
        .replace("@desktop@",dark?desktop:"palette(window)")
        .replace("@seam@",dark?seam:"palette(mid)")
        .replace("@header@",dark?header:"palette(button)")
        .replace("@panel@",dark?panel:"palette(window)")
        .replace("@well@",dark?well:"palette(base)")
        .replace("@row@",dark?row:"palette(alternate-base)")
        .replace("@input@",dark?input:"palette(base)")
        .replace("@section@",dark?section:"palette(button)")
        .replace("@value@",dark?value:"palette(base)")
        .replace("@highlight@",dark?highlight:"palette(highlight)")
        .replace("@active@",dark?active:"#a8a8a8")
        .replace("@ink@",dark?ink:"palette(text)")
        .replace("@chevronUp@",dark?"graphite-chevron-up":"chevron-up")
        .replace("@chevron@",dark?"graphite-chevron-down":"chevron-down");
}
}
