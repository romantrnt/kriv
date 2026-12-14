// SPDX-License-Identifier: MIT
#pragma once
#include <QWidget>
namespace kriv {
class Viewport;
// Independent Qt port of kriv's own Godot navigator; no Blender code or artwork.
class ViewNavigation final : public QWidget {
    Q_OBJECT
public:
    explicit ViewNavigation(Viewport *viewport);
    QPointF axisPoint(int axis,int sign) const;
    void paintCompass(QPainter &painter) const;
protected:
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    struct Tip {int axis,sign;QPointF point;float depth;};
    QList<Tip> tips() const;
    Viewport *m_viewport;
    QPointF m_press,m_last;
    bool m_tracking=false,m_dragging=false;
};
}
