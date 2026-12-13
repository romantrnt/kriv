#pragma once
// SPDX-License-Identifier: MIT
#include <QImage>
#include <QSize>
#include <QVector>
namespace kriv {
struct LinearFrame { QSize size; QVector<float> rgb; };
bool readLinearExr(const QString &,QSize,LinearFrame *,QString *);
QImage displayLinearFrame(const LinearFrame &,bool interior,QString *,double exposure=0);
QImage readInteriorExr(const QString &,QSize,QString *);
}
