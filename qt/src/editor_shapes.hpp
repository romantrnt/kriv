// SPDX-License-Identifier: MIT
#pragma once
#include <QRegion>
#include <algorithm>
#include <cmath>

namespace kriv::editor {
// Opaque X11 popups need a real input and window region. Flattening a
// rounded path to an integer polygon leaves straight bevels and asymmetry.
// Sample both corners from one quarter-circle by logical pixel centre.
inline QRegion popupShape(QSize size,int radius) {
    const int w=size.width(),h=size.height();
    const int r=std::min(radius,std::min(w,h)/2);
    if(r<=0)return QRegion(0,0,w,h);
    QRegion mask(0,r,w,h-2*r);
    for(int y=0;y<r;++y) {
        const double dy=r-y-.5;
        const int x=qRound(r-std::sqrt(double(r)*r-dy*dy));
        mask+=QRect(x,y,w-2*x,1);
        mask+=QRect(x,h-1-y,w-2*x,1);
    }
    return mask;
}
}
