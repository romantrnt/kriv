#pragma once
#include <QLineF>
// The only Krita-global helper used by the unchanged upstream HUD button.
inline qreal kisDistance(const QPointF &a,const QPointF &b) {return QLineF(a,b).length();}
