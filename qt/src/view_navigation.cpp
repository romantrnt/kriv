// SPDX-License-Identifier: MIT
#include "view_navigation.hpp"
#include "viewport.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
namespace kriv {
ViewNavigation::ViewNavigation(Viewport *v):QWidget(v),m_viewport(v) {
    setObjectName("view-navigation");setFixedSize(112,106);
    setAccessibleName(tr("View navigation"));
    setToolTip(tr("Click an axis for an orthographic view. Drag to orbit. Double-click to reset perspective."));
    setCursor(Qt::OpenHandCursor);
}
QList<ViewNavigation::Tip> ViewNavigation::tips() const {
    QList<Tip> result;const auto view=m_viewport->cameraView();
    for(int axis=0;axis<3;++axis)for(int sign:{-1,1}) {
        QVector3D direction;direction[axis]=sign;const auto v=view.mapVector(direction);
        result.append({axis,sign,QPointF(56+v.x()*35,53-v.y()*35),v.z()});
    }
    std::stable_sort(result.begin(),result.end(),[](auto a,auto b){return a.depth<b.depth;});return result;
}
QPointF ViewNavigation::axisPoint(int axis,int sign) const {for(auto tip:tips())if(tip.axis==axis&&tip.sign==sign)return tip.point;return {};}
void ViewNavigation::paintCompass(QPainter &p) const {
    // Keep the native widget for picking, focus, tooltips and accessibility.
    // Its ink is composited in the same GL frame as the view it represents.
    p.save();p.translate(pos());
    p.setRenderHint(QPainter::Antialiasing);auto f=font();f.setPixelSize(11);f.setBold(true);p.setFont(f);
    const QColor colours[]={QColor("#d4777b"),QColor("#85b77c"),QColor("#7c9ed8")};
    for(auto tip:tips()) {
        auto c=colours[tip.axis];p.setPen(QPen(tip.sign>0?c:c.darker(135),1.4));p.drawLine(QPointF(56,53),tip.point);
        const double r=tip.sign>0?9:6;
        p.setBrush(tip.sign>0?c:QColor("#303235"));p.drawEllipse(tip.point,r,r);
        if(tip.sign>0){p.setPen(QColor("#202226"));p.drawText(QRectF(tip.point-QPointF(9,9),QSizeF(18,18)),Qt::AlignCenter,QString("XYZ")[tip.axis]);}
    }
    p.restore();
}
void ViewNavigation::mouseDoubleClickEvent(QMouseEvent *e) {
    if(e->button()!=Qt::LeftButton){QWidget::mouseDoubleClickEvent(e);return;}
    m_tracking=m_dragging=false;setCursor(Qt::OpenHandCursor);
    m_viewport->isometricView();e->accept();
}
void ViewNavigation::mousePressEvent(QMouseEvent *e) {if(e->button()==Qt::LeftButton){m_press=m_last=e->position();m_tracking=true;m_dragging=false;setCursor(Qt::ClosedHandCursor);e->accept();}}
void ViewNavigation::mouseMoveEvent(QMouseEvent *e) {
    if(!m_tracking)return;
    if(QLineF(m_press,e->position()).length()>QApplication::startDragDistance())m_dragging=true;
    if(m_dragging)m_viewport->orbitBy(e->position()-m_last);
    m_last=e->position();e->accept();
}
void ViewNavigation::mouseReleaseEvent(QMouseEvent *e) {
    if(e->button()!=Qt::LeftButton||!m_tracking)return;
    m_tracking=false;setCursor(Qt::OpenHandCursor);
    if(!m_dragging) {
        auto list=tips();std::reverse(list.begin(),list.end());
        for(auto tip:list)if(QLineF(tip.point,e->position()).length()<11){m_viewport->axisView(tip.axis,tip.sign);break;}
    }
    e->accept();
}
}
