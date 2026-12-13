#pragma once
#include "document.hpp"
#include "ui_icons.hpp"
#include <QToolBar>
#include <QCoreApplication>
#include <algorithm>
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
    bool gridVisible=true;
    void addGridControl(QToolBar *bar) {
        auto *grid=bar->addAction(outlineIcon("grid-4x4"),QCoreApplication::translate("GraphCanvas","Node grid"));
        grid->setObjectName("graph-grid");
        grid->setCheckable(true);
        grid->setChecked(gridVisible);
        connect(grid,&QAction::toggled,this,[this](bool visible) {
            gridVisible=visible;
            resetCachedContent();
            viewport()->update();
        });
    }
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
        painter->fillRect(rect,QColor("#202020"));
        if(!gridVisible)return;
        // Keep every fourth line anchored to the same scene coordinates when
        // zooming. At the LOD boundary, the major lines become minor ones.
        const double zoom=std::abs(painter->worldTransform().m11());
        if(!std::isfinite(zoom) || zoom<1e-6)return;
        double step=24.;
        while(step*zoom<9.)step*=4.;
        while(step*zoom>=36.)step/=4.;
        const double fade=std::clamp((step*zoom-9.)/15.,0.,1.);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing,false);
        auto lines=[&](bool major,int level) {
            if(level<=32)return;
            QPen pen(QColor(level,level,level));
            pen.setCosmetic(true);
            pen.setWidthF(1.);
            painter->setPen(pen);
            const int x0=int(std::floor(rect.left()/step)), x1=int(std::ceil(rect.right()/step));
            const int y0=int(std::floor(rect.top()/step)), y1=int(std::ceil(rect.bottom()/step));
            for(int i=x0;i<=x1;++i)if((i%4==0)==major)
                painter->drawLine(QLineF(i*step,rect.top(),i*step,rect.bottom()));
            for(int i=y0;i<=y1;++i)if((i%4==0)==major)
                painter->drawLine(QLineF(rect.left(),i*step,rect.right(),i*step));
        };
        lines(false,32+qRound(11*fade));
        lines(true,43+qRound(9*fade));
        painter->restore();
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
