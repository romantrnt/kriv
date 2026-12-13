/*
 *  SPDX-FileCopyrightText: 2008 Cyrille Berger <cberger@cberger.net>
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *  kriv adaptation: QWidget and QColor in place of Krita colour management.
 */
#pragma once

#include "kriv_krita_triangle_export.h"
#include <QColor>
#include <QWidget>

class KRIV_KRITA_TRIANGLE_EXPORT KoTriangleColorSelector : public QWidget {
    Q_OBJECT
public:
    explicit KoTriangleColorSelector(QWidget *parent);
    ~KoTriangleColorSelector() override;
    QColor color() const;
    void setColor(const QColor &color);

Q_SIGNALS:
    void colorChanged(const QColor &color);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;

private:
    int hue() const;
    int value() const;
    int saturation() const;
    int rotation() const;
    void setHue(int);
    void setHSV(int,int,int);
    void tellColorChanged();
    void generateTriangle();
    void generateWheel();
    void updateTriangleCircleParameters();
    void selectColorAt(int,int);
    struct Private;
    Private *const d;
};
