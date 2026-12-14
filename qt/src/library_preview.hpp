// SPDX-License-Identifier: MIT
#pragma once
#include "library_model.hpp"
#include <QWidget>
#include <functional>

namespace kriv::studio {

QImage portrait(const Evaluation &,QSize size={384,288});

// The same material-aware depth pass supplies catalogue thumbnails, the
// orbitable preview and per-triangle picking. No room or hidden GL context.
class Preview final : public QWidget {
public:
    explicit Preview(QWidget *parent=nullptr);
    void display(Evaluation model,bool fit=true);
    void select(int index);
    void resetView();
    void setView(double yaw,double pitch);
    const Evaluation &model() const {return m_model;}
    std::function<void(int)> selected;
    std::function<void(QVector3D,bool)> dragged;
    std::function<void()> activated,orbited;
    void showHandles(bool on){m_handles=on;update();}
    void showGrid(bool on){m_grid=on;update();}
    void showWidthGuides(int count){m_widthGuides=count;update();}
private:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    int pick(QPointF) const;
    void invalidate();
    Evaluation m_model;
    QImage m_frame;
    QVector<int> m_ids;
    QVector3D m_centre,m_extent;
    double m_yaw=.56,m_pitch=.39,m_zoom=1;
    QPointF m_origin,m_last,m_pan;
    int m_selection=-1,m_axis=-1,m_widthGuides=0;
    bool m_handles=false,m_grid=true,m_moved=false;
    QLineF m_axes[3];
    float m_scale=1;
    QVector3D m_shift;
};
}
