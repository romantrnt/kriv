// SPDX-License-Identifier: MIT
#pragma once
#include "editor_colors.hpp"
#include <QFrame>
#include <QPainter>

namespace kriv {
// Paint the actual backing once, over the viewport. The controls use the
// same inset on all four sides; idle buttons never repaint a square well.
class CanvasStrip final : public QFrame {
public:
    static constexpr int Radius=7;
    explicit CanvasStrip(QWidget *owner):QFrame(owner) {setAutoFillBackground(false);}
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(editor::graphite(palette())?QColor(editor::well):palette().base().color());
        p.setPen(editor::gutter(palette()));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),Radius-.5,Radius-.5);
    }
};
}
