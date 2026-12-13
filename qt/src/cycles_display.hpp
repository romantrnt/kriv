#pragma once
// SPDX-License-Identifier: MIT
#include <QColorSpace>
#include <QImage>
namespace kriv {
// The pinned standalone runtime emits linear Combined bytes even though its
// PNG writer tags them sRGB. Convert once at the display/file boundary, never
// by altering scene materials or lights. Other runtimes can declare sRGB input.
inline QImage cyclesDisplayImage(QImage image,bool linear=true) {
    if(image.isNull())return {};
    if(linear){image.setColorSpace(QColorSpace(QColorSpace::SRgbLinear));image.convertToColorSpace(QColorSpace(QColorSpace::SRgb));}
    else image.setColorSpace(QColorSpace(QColorSpace::SRgb));
    return image;
}
}
