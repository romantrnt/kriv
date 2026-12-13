#pragma once
#include "document.hpp"
#include <QtNodes/GraphicsView>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QAction>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QTimer>
#include <QWheelEvent>
#include <cmath>
#include <functional>
namespace kriv {
class GraphCanvas final : public QtNodes::GraphicsView {
    using GraphicsView=QtNodes::GraphicsView;
    using BasicGraphicsScene=QtNodes::BasicGraphicsScene;
    using NodeGraphicsObject=QtNodes::NodeGraphicsObject;
public:
    std::function<void()> commit,remove;
    std::function<void(QtNodes::NodeId)> fold;
    std::function<void(QPoint)> contextRequested;
    Document &document;
    GraphCanvas(BasicGraphicsScene *s,Document &d,QWidget *parent):GraphicsView(s,parent),document(d) {
        for (auto *a:actions()) {a->setEnabled(false);a->setShortcuts({});}
        setObjectName("light-graph-view");setMinimumSize(330,220);setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }
    bool autoFrame=true,frameQueued=false;
    void frame() {
        const auto bounds=scene()->itemsBoundingRect().adjusted(-35,-35,35,35);
        const auto anchor=transformationAnchor();setTransformationAnchor(QGraphicsView::NoAnchor);
        fitInView(bounds,Qt::KeepAspectRatio);
        if (transform().m11()>1.0) scale(1.0/transform().m11(),1.0/transform().m22());
        centerOn(bounds.center());setTransformationAnchor(anchor);
    }
    void resizeEvent(QResizeEvent *event) override {
        GraphicsView::resizeEvent(event);
        if (autoFrame && !frameQueued) {
            frameQueued=true;QTimer::singleShot(0,this,[this]{frameQueued=false;if (autoFrame) frame();});
        }
    }
    void wheelEvent(QWheelEvent *event) override {autoFrame=false;GraphicsView::wheelEvent(event);}
    bool foldedPress=false;
    void mousePressEvent(QMouseEvent *event) override {
        if (event->button()==Qt::LeftButton) {
            for (auto *candidate:scene()->items(mapToScene(event->position().toPoint()))) {
                auto *node=qgraphicsitem_cast<NodeGraphicsObject *>(candidate);if (!node) continue;
                const auto point=node->mapFromScene(mapToScene(event->position().toPoint()));
                if (QRectF(5,0,17,28).contains(point)) {
                    if(fold)fold(node->nodeId());
                    if (commit) commit();
                    foldedPress=true;event->accept();return;
                }
                break;
            }
        }
        GraphicsView::mousePressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (foldedPress) {foldedPress=false;event->accept();return;}
        GraphicsView::mouseReleaseEvent(event);if (commit) commit();
    }
    void drawBackground(QPainter *painter,const QRectF &rect) override {
        painter->fillRect(rect,QColor("#202020"));QVector<QPointF> points;
        constexpr double step=24;
        for (double x=std::floor(rect.left()/step)*step;x<rect.right();x+=step)
            for (double y=std::floor(rect.top()/step)*step;y<rect.bottom();y+=step) points.append({x,y});
        painter->setPen(QPen(QColor("#353535"),1,Qt::SolidLine,Qt::RoundCap));painter->drawPoints(points);
    }

    bool event(QEvent *event) override {
        if (event->type()==QEvent::ShortcutOverride) {
            auto *key=static_cast<QKeyEvent *>(event);
            if (key->key()==Qt::Key_Delete || key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)) {event->accept();return true;}
        }
        return GraphicsView::event(event);
    }
    void keyPressEvent(QKeyEvent *event) override {
        if (event->matches(QKeySequence::Undo)) {document.undo.undo();event->accept();return;}
        if (event->matches(QKeySequence::Redo)) {document.undo.redo();event->accept();return;}
        if (event->key()==Qt::Key_Delete) {if (remove) remove();event->accept();return;}
        GraphicsView::keyPressEvent(event);
    }
    void contextMenuEvent(QContextMenuEvent *event) override {if(contextRequested)contextRequested(event->globalPos());event->accept();}
};
}
