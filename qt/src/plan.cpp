#include "plan.hpp"
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QMimeData>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <numbers>
#include <functional>

namespace kriv {
using namespace drafting;
namespace {
const QColor paper("#f0ece2"), floorColour("#f8f4eb"), ink("#343732");
const QColor dimensionInk("#6b685d"), activeInk("#8c452f"), hintInk("#1b6a61");
constexpr int Ruler = 23;

class WallEditor final : public QDoubleSpinBox {
public:
    using QDoubleSpinBox::QDoubleSpinBox;
    std::function<void()> apply, cancel;
protected:
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) {
            const auto field=findChild<QLineEdit *>();
            if (field && field->hasAcceptableInput()) {
                interpretText();
                apply();
            }
            event->accept();
        } else if (event->key()==Qt::Key_Escape) {
            cancel();
            event->accept();
        } else {
            QDoubleSpinBox::keyPressEvent(event);
        }
    }
};

QPointF outward(const QPolygonF &polygon,const QLineF &wall) {
    auto normal=perpendicular(unit(wall.p2()-wall.p1()));
    if (polygon.containsPoint(wall.center()+normal*.02,Qt::OddEvenFill)) normal=-normal;
    return normal;
}
}

Plan::Plan(Document &document,QWidget *parent) : QWidget(parent),m_document(document) {
    setObjectName("plan");
    setAcceptDrops(true);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    connect(&document,&Document::changed,this,qOverload<>(&Plan::update));
    connect(&document,&Document::selectionChanged,this,qOverload<>(&Plan::update));
    connect(&document,&Document::replaced,this,[this] { m_wall=-1; fit(); });
}
QPointF Plan::fromWorld(QPointF value) const {
    return QPointF((width()+Ruler)*.5,(height()+Ruler)*.5)+(value-m_centre)*m_scale;
}
QPointF Plan::toWorld(QPointF value) const {
    return (value-QPointF((width()+Ruler)*.5,(height()+Ruler)*.5))/m_scale+m_centre;
}
void Plan::fit() {
    m_fit=true;
    const auto bounds=outline(m_document.room()).boundingRect();
    if (bounds.width()>.1 && bounds.height()>.1) {
        m_centre=bounds.center();
        m_scale=std::clamp(std::min((width()-170.0)/bounds.width(),(height()-158.0)/bounds.height()),12.0,250.0);
    }
    update();
}
void Plan::resizeEvent(QResizeEvent *) { if (m_fit) fit(); }
void Plan::showGrid(bool enabled) { m_grid=enabled; update(); }
void Plan::drawRoom(bool enabled) {
    m_drawing=enabled;
    m_partition=false;
    m_sketch.clear();
    m_snap.reset();
    m_preview={};
    if (enabled) {
        m_document.select({});
        m_wall=-1;
        setCursor(Qt::CrossCursor);
        emit notice("Click corners, then click the first point or press Enter to close. Shift keeps edges square.");
    } else {
        unsetCursor();
    }
    setFocus();
    update();
}

void Plan::drawPartition() {
    drawRoom(false);
    m_drawing=m_partition=true;
    setCursor(Qt::CrossCursor);
    emit notice("Click the start and end of the partition. Esc cancels.");
}

void Plan::paintGrid(QPainter &p) const {
    if (!m_grid) return;
    const auto step=adaptiveGrid(.10,m_scale,10.0);
    const auto first=toWorld({Ruler,Ruler}), last=toWorld({double(width()),double(height())});
    const int x0=int(std::floor(first.x()/step)), x1=int(std::ceil(last.x()/step));
    const int y0=int(std::floor(first.y()/step)), y1=int(std::ceil(last.y()/step));
    if (x1-x0>1000 || y1-y0>1000) return;
    auto lineColor=[](int index) {
        return index==0 ? QColor("#bdb9ac") : (index%5==0 ? QColor("#dcd6c8") : QColor("#e7e1d5"));
    };
    p.setRenderHint(QPainter::Antialiasing,false);
    for (int i=x0;i<=x1;++i) {
        const auto x=std::floor(fromWorld({i*step,0}).x())+.5;
        p.setPen(lineColor(i));
        p.drawLine(QPointF(x,Ruler),QPointF(x,height()));
    }
    for (int i=y0;i<=y1;++i) {
        const auto y=std::floor(fromWorld({0,i*step}).y())+.5;
        p.setPen(lineColor(i));
        p.drawLine(QPointF(Ruler,y),QPointF(width(),y));
    }
    p.setRenderHint(QPainter::Antialiasing,true);
}
void Plan::paintRulers(QPainter &p) const {
    p.fillRect(QRect(0,0,width(),Ruler),QColor("#e7e2d7"));
    p.fillRect(QRect(0,0,Ruler,height()),QColor("#e7e2d7"));
    p.setPen(QColor("#b2ab9d"));
    p.drawLine(Ruler-1,0,Ruler-1,height());
    p.drawLine(0,Ruler-1,width(),Ruler-1);
    const auto step=adaptiveGrid(.10,m_scale,7.0);
    const auto a=toWorld({Ruler,Ruler}), b=toWorld({double(width()),double(height())});
    auto rulerFont=font(); rulerFont.setPixelSize(10); p.setFont(rulerFont);
    for (int i=int(std::floor(a.x()/step));i<=int(std::ceil(b.x()/step));++i) {
        const auto x=fromWorld({i*step,0}).x();
        if (x<Ruler) continue;
        const bool major=i%5==0;
        p.drawLine(QPointF(x,Ruler-1),QPointF(x,Ruler-(major?8:4)));
        if (major) p.drawText(QPointF(x+3,10),QLocale::c().toString(i*step,'g',4));
    }
    for (int i=int(std::floor(a.y()/step));i<=int(std::ceil(b.y()/step));++i) {
        const auto y=fromWorld({0,i*step}).y();
        if (y<Ruler) continue;
        const bool major=i%5==0;
        p.drawLine(QPointF(Ruler-1,y),QPointF(Ruler-(major?8:4),y));
        if (major) {
            p.save(); p.translate(10,y-2); p.rotate(-90);
            p.drawText(QPointF(0,0),QLocale::c().toString(i*step,'g',4)); p.restore();
        }
    }
    p.setPen(ink);
    p.drawText(QRect(0,0,Ruler,Ruler),Qt::AlignCenter,"m");
}

void Plan::paintItem(QPainter &p,const QJsonObject &item,bool preview) {
    if (item.isEmpty()) return;
    QPolygonF shape;
    for (const auto &position : footprint(item)) shape.append(fromWorld(position));
    const auto picked=!preview && m_document.selection()==item.value("id").toString();
    const auto rug=item.value("kind").toString()=="rug";
    const auto tint=QColor(item.value("color").toString("#625d50"));
    QColor body=preview?(m_document.fits(item)?QColor(57,133,116,76):QColor(177,69,53,72)):tint;
    if (!preview) body.setAlpha(rug?39:72);
    p.setPen(QPen(picked?activeInk:ink,picked?1.8:0.85,preview?Qt::DashLine:Qt::SolidLine));
    p.setBrush(body);
    p.drawPolygon(shape);
    if (rug) {
        p.setBrush(Qt::NoBrush);
        const auto center=shape.boundingRect().center();
        QPolygonF inset;
        for (const auto &corner : shape) inset.append(center+(corner-center)*.92);
        p.setPen(QPen(QColor("#918371"),.7));
        p.drawPolygon(inset);
    }
    if (item.value("kind").toString()=="sofa" || item.value("kind").toString()=="chair") {
        p.setPen(QPen(QColor("#756257"),.85));
        const auto at=[&](double u,double v) {
            return shape[0]+(shape[1]-shape[0])*u+(shape[3]-shape[0])*v;
        };
        p.drawLine(at(.12,.24),at(.88,.24));
        p.drawLine(at(.12,.25),at(.12,.93));
        p.drawLine(at(.88,.25),at(.88,.93));
        if (item.value("kind").toString()=="sofa") p.drawLine(at(.5,.24),at(.5,.93));
    }
    const auto box=shape.boundingRect();
    if ((picked || preview) && box.width()>42 && box.height()>23) {
        p.setPen(picked?activeInk:ink);
        p.drawText(box,Qt::AlignCenter,item.value("name").toString());
    }
}
void Plan::paintDimension(QPainter &p,QLineF edge,QPointF offset,const QString &label,int wall) {
    const auto a=fromWorld(edge.p1()), b=fromWorld(edge.p2());
    auto type=font(); type.setPixelSize(13); type.setStyleHint(QFont::Monospace);
    p.setFont(type);
    const auto metrics=QFontMetricsF(type);
    const QPointF origin=a+offset;
    const auto line=dimension(a,b,origin,{metrics.horizontalAdvance(label),metrics.height()});
    const auto color=wall==m_wall?activeInk:dimensionInk;
    p.setPen(QPen(color,.85));
    const auto normal=unit(offset);
    if (length(offset)>8) {
        p.drawLine(a+normal*4.0,line.first+normal*5.0);
        p.drawLine(b+normal*4.0,line.last+normal*5.0);
    }
    const auto slash=unit(QPointF(1,-1))*4;
    p.drawLine(line.first-slash,line.first+slash);
    p.drawLine(line.last-slash,line.last+slash);
    for (const auto &stroke : line.lines) p.drawLine(stroke);
    const QSizeF size(metrics.horizontalAdvance(label)+10,metrics.height()+4);
    const QRectF text(line.caption-QPointF(size.width(),size.height())*.5,size);
    p.fillRect(text,paper);
    p.drawText(text,Qt::AlignCenter,label);
    if (wall>=0) m_labels.insert(wall,text);
}

void Plan::paintRoom(QPainter &p) {
    const auto room=m_document.room();
    const auto walls=outline(room);
    if (walls.isEmpty()) return;
    QPolygonF inner;
    for (const auto &corner : insideOutline(room)) inner.append(fromWorld(corner));
    p.setPen(Qt::NoPen);
    p.setBrush(floorColour);
    p.drawPolygon(inner);
    const auto objects=m_document.objects();
    for (const auto &value : objects)
        if (value.toObject().value("kind").toString()=="rug") paintItem(p,value.toObject());
    for (const auto &value : objects) {
        const auto item=value.toObject();
        if (item.value("kind").toString()!="rug" && !(m_moving&&item.value("id").toString()==m_document.selection()))
            paintItem(p,item);
    }
    const auto thickness=room.value("thickness").toDouble();
    auto paintWall=[&](const QLineF &edge,const QJsonObject &door,bool picked,bool isExterior,int index) {
        const auto a=edge.p1(), b=edge.p2();
        const auto axis=unit(b-a);
        const auto color=picked?activeInk:ink;
        p.setPen(QPen(color,std::max(2.0,m_scale*thickness),Qt::SolidLine,Qt::SquareCap));
        if (door.isEmpty()) {
            p.drawLine(fromWorld(a),fromWorld(b));
        } else {
            const auto width=door.value("width").toDouble();
            const auto hinge=a+axis*(door.value("offset").toDouble()-width*.5);
            const auto end=hinge+axis*width;
            p.setPen(QPen(color,std::max(2.0,m_scale*thickness),Qt::SolidLine,Qt::FlatCap));
            p.drawLine(fromWorld(a),fromWorld(hinge));
            p.drawLine(fromWorld(end),fromWorld(b));
            const auto open=isExterior?-outward(walls,edge):perpendicular(axis);
            QPolygonF arc;
            for (int i=0;i<=24;++i) {
                const auto angle=std::numbers::pi*.5*i/24.0;
                arc.append(fromWorld(hinge+(axis*std::cos(angle)+open*std::sin(angle))*width));
            }
            p.setPen(QPen(QColor("#655d4f"),1));
            p.drawPolyline(arc);
            const auto pose=std::clamp(door.value("angle").toDouble(),0.0,90.0)*std::numbers::pi/180.0;
            p.drawLine(fromWorld(hinge),fromWorld(hinge+(axis*std::cos(pose)+open*std::sin(pose))*width));
        }
        if (!isExterior) return;
        for (const auto &value : room.value("windows").toArray()) {
            const auto w=value.toObject();
            if (w.value("wall").toInt()!=index) continue;
            const auto mid=w.value("offset").toDouble(), half=w.value("width").toDouble()*.5;
            const QLineF window(fromWorld(a+axis*(mid-half)),fromWorld(a+axis*(mid+half)));
            p.setPen(QPen(QColor("#81a4ab"),std::max(2.0,thickness*m_scale-3),Qt::SolidLine,Qt::FlatCap));
            p.drawLine(window);
            p.setPen(QPen(floorColour,1));
            p.drawLine(window);
        }
    };
    for (int i=0;i<walls.size();++i) {
        QJsonObject door;
        for (const auto &value : room.value("doors").toArray())
            if (value.toObject().value("wall").toInt()==i) door=value.toObject();
        const QLineF edge(walls[i],walls[(i+1)%walls.size()]);
        paintWall(edge,door,m_wall==i,true,i);
    }
    for (const auto &value : room.value("partitions").toArray()) {
        const auto part=value.toObject();
        paintWall({point(part.value("a")),point(part.value("b"))},part.value("door").toObject(),false,false,-1);
    }
    for (int i=0;i<walls.size();++i) {
        const QLineF axis(walls[i],walls[(i+1)%walls.size()]);
        const auto edge=insideEdge(room,i);
        paintDimension(p,edge,outward(walls,axis)*(thickness*m_scale+20.0),
                       QString::number(qRound64(edge.length()*1000)),i);
    }
    if (!m_preview.isEmpty()) paintItem(p,m_preview,true);
}
void Plan::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing,true);
    p.fillRect(rect(),paper);
    p.save();
    p.setClipRect(QRect(Ruler,Ruler,width()-Ruler,height()-Ruler));
    paintGrid(p);
    m_labels.clear();
    if (!m_drawing || m_partition) paintRoom(p);
    if (m_drawing && !m_sketch.isEmpty()) {
        QPolygonF points;
        for (const auto &value : m_sketch) points.append(fromWorld(value));
        p.setPen(QPen(activeInk,2));
        p.setBrush(activeInk);
        p.drawPolyline(points);
        for (const auto &value : points) p.drawEllipse(value,3,3);
        p.setPen(QPen(activeInk,1,Qt::DashLine));
        p.drawLine(points.last(),fromWorld(m_pointer));
        const QLineF last(m_sketch.last(),m_pointer);
        if (last.length()>.10) {
            const auto offset=perpendicular(unit(last.p2()-last.p1()))*16.0;
            paintDimension(p,last,offset,QString::number(qRound64(last.length()*1000)),-2);
        }
    }
    if (m_snap && m_drawing) {
        const auto pnt=fromWorld(m_snap->point);
        p.setPen(QPen(hintInk,1.4));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(pnt-QPointF(5,5),QSizeF(10,10)));
    }
    p.restore();
    paintRulers(p);
}
QPointF Plan::snap(QPointF position,Qt::KeyboardModifiers modifiers) {
    m_snap.reset();
    if (modifiers.testFlag(Qt::AltModifier)) return position;
    if (!m_sketch.isEmpty() && modifiers.testFlag(Qt::ShiftModifier)) {
        const auto base=m_sketch.last();
        const auto d=position-base;
        const auto quantized=gridSnap(d,.1);
        return base+(std::abs(d.x())>std::abs(d.y())?QPointF(quantized.x(),0):QPointF(0,quantized.y()));
    }
    QVector<QLineF> lines;
    for (qsizetype i=1;i<m_sketch.size();++i) lines.append({m_sketch[i-1],m_sketch[i]});
    if (m_partition) {
        const auto room=m_document.room();
        const auto corners=outline(room);
        for (int i=0;i<corners.size();++i) lines.append({corners[i],corners[(i+1)%corners.size()]});
        for (const auto &value : room.value("partitions").toArray()) {
            const auto part=value.toObject();
            lines.append({point(part.value("a")),point(part.value("b"))});
        }
    }
    const auto base=m_sketch.isEmpty()?std::optional<QPointF>{}:std::optional<QPointF>{m_sketch.last()};
    m_snap=objectSnap(lines,position,11.0/m_scale,base,m_partition);
    if (m_snap && (m_sketch.isEmpty() || length(m_snap->point-m_sketch.last())>.01)) return m_snap->point;
    return gridSnap(position,.1);
}
void Plan::mousePressEvent(QMouseEvent *e) {
    const auto pixel=e->position();
    m_press=pixel;
    m_last=pixel;
    if (e->button()==Qt::MiddleButton || e->button()==Qt::RightButton) {
        m_panning=true; m_fit=false; setCursor(Qt::ClosedHandCursor); return;
    }
    if (e->button()!=Qt::LeftButton) return;
    auto world=toWorld(pixel);
    if (m_drawing) {
        if (m_sketch.size()>=3 && length(fromWorld(m_sketch.first())-pixel)<13) { finishSketch(); return; }
        world=snap(world,e->modifiers());
        if (m_partition && !m_sketch.isEmpty()) {
            QString reason;
            if (m_document.addPartition(m_sketch.first(),world,&reason)) {
                drawRoom(false);
                emit sketchCanceled();
                emit notice("Partition added.");
            } else {
                m_pointer=world;
                emit notice(reason);
                update();
            }
            return;
        }
        if ((m_sketch.isEmpty() || length(m_sketch.last()-world)>=.20) && m_sketch.size()<24) m_sketch.append(world);
        m_pointer=world; update(); return;
    }
    for (auto i=m_labels.constBegin();i!=m_labels.constEnd();++i) {
        if (i.value().contains(pixel)) { editDimension(i.key()); return; }
    }
    const auto id=m_document.objectAt(world);
    m_document.select(id);
    m_moving=false;
    m_wall=-1;
    if (!id.isEmpty()) {
        const auto item=m_document.selectedObject();
        m_moveOffset=QPointF(item.value("x").toDouble(),item.value("z").toDouble())-world;
    } else {
        const auto walls=outline(m_document.room());
        auto limit=std::max(m_document.room().value("thickness").toDouble()*.5,9.0/m_scale);
        for (int i=0;i<walls.size();++i) {
            const auto distance=length(closest({walls[i],walls[(i+1)%walls.size()]},world)-world);
            if (distance<=limit) { m_wall=i; limit=distance; }
        }
        if (m_wall>=0) emit notice("Enter or click the dimension to edit the finished wall length.");
    }
    update();
}
void Plan::mouseMoveEvent(QMouseEvent *e) {
    const auto pixel=e->position();
    if (m_panning) m_centre-=(pixel-m_last)/m_scale;
    const auto world=toWorld(pixel);
    m_last=pixel;
    emit coordinate(world);
    if (m_drawing) m_pointer=snap(world,e->modifiers());
    if (!m_drawing && e->buttons().testFlag(Qt::LeftButton) && !m_document.selection().isEmpty() && length(pixel-m_press)>5.0) {
        m_moving=true;
        m_preview=m_document.moved(world+m_moveOffset);
    }
    if (m_panning || m_drawing || m_moving) update();
}
void Plan::mouseReleaseEvent(QMouseEvent *e) {
    if (m_panning) {
        m_panning=false;
        setCursor(m_drawing?Qt::CrossCursor:Qt::ArrowCursor);
    }
    if (m_moving && e->button()==Qt::LeftButton) {
        QString error;
        if (!m_document.fits(m_preview,&error)) emit notice(error);
        else m_document.move(m_preview);
        m_preview={}; m_moving=false; update();
    }
}
void Plan::mouseDoubleClickEvent(QMouseEvent *e) {
    if (!m_drawing && m_wall>=0 && e->button()==Qt::LeftButton) editDimension(m_wall);
}
void Plan::wheelEvent(QWheelEvent *e) {
    const auto point=e->position();
    const auto anchor=toWorld(point);
    m_scale=std::clamp(m_scale*std::pow(1.0016,e->angleDelta().y()),6.0,480.0);
    m_centre+=anchor-toWorld(point);
    m_fit=false; update();
}
void Plan::keyPressEvent(QKeyEvent *e) {
    if (e->key()==Qt::Key_Escape) {
        if (m_drawing) { drawRoom(false); emit sketchCanceled(); }
        else { m_document.select({}); m_wall=-1; m_preview={}; update(); }
    } else if (e->key()==Qt::Key_Return || e->key()==Qt::Key_Enter) {
        if (m_drawing && !m_partition) finishSketch();
        else if (m_wall>=0) editDimension(m_wall);
    } else QWidget::keyPressEvent(e);
}
void Plan::editDimension(int wall) {
    const auto mark=m_labels.value(wall);
    if (mark.isNull()) return;
    if (m_editor) { m_editor->hide(); m_editor->deleteLater(); }
    m_wall=wall;
    auto *entry=new WallEditor(this);
    m_editor=entry;
    entry->setObjectName("inline-dimension");
    entry->setAccessibleName("Finished wall length");
    entry->setRange(200,60000);
    entry->setDecimals(1);
    entry->setValue(insideEdge(m_document.room(),wall).length()*1000);
    entry->setSuffix(" mm");
    entry->setFrame(true);
    entry->setKeyboardTracking(false);
    entry->setButtonSymbols(QAbstractSpinBox::NoButtons);
    entry->setAlignment(Qt::AlignCenter);
    entry->setGeometry(QRect(QPoint(qBound(Ruler+3,qRound(mark.center().x())-60,width()-123),
                                     qBound(Ruler+3,qRound(mark.center().y())-14,height()-31)),QSize(120,28)));
    entry->show();
    entry->setFocus();
    entry->selectAll();
    entry->apply=[this,entry,wall] {
        QString error;
        if (!m_document.resizeWall(wall,entry->value()/1000,&error)) { emit notice(error); return; }
        m_editor=nullptr;
        entry->hide(); entry->deleteLater(); setFocus();
        emit notice("Wall length applied.");
    };
    entry->cancel=[this,entry] {
        m_editor=nullptr;
        entry->hide(); entry->deleteLater(); setFocus();
    };
    connect(entry,&QAbstractSpinBox::editingFinished,this,[this,entry] {
        if (m_editor==entry && !entry->hasFocus()) { m_editor=nullptr; entry->hide(); entry->deleteLater(); }
    });
    update();
}
void Plan::finishSketch() {
    if (m_sketch.size()<3) { emit notice("Draw at least three corners."); return; }
    emit sketchReady(m_sketch);
}
void Plan::dragPreview(const QMimeData *data,QPointF position) {
    m_dragCatalog=true;
    m_preview=m_document.candidate(QString::fromUtf8(data->data(FurnitureMime)),toWorld(position));
    QString error;
    if (!m_document.fits(m_preview,&error)) emit notice(error);
    else emit notice("Release to place "+m_preview.value("name").toString()+".");
    update();
}
void Plan::dragEnterEvent(QDragEnterEvent *e) {
    if (m_drawing || !e->mimeData()->hasFormat(FurnitureMime)) return;
    dragPreview(e->mimeData(),e->position());
    e->acceptProposedAction();
}
void Plan::dragMoveEvent(QDragMoveEvent *e) {
    if (m_dragCatalog && e->mimeData()->hasFormat(FurnitureMime)) {
        dragPreview(e->mimeData(),e->position()); e->acceptProposedAction();
    }
}
void Plan::dragLeaveEvent(QDragLeaveEvent *) { m_dragCatalog=false; m_preview={}; update(); }
void Plan::dropEvent(QDropEvent *e) {
    if (m_dragCatalog && e->mimeData()->hasFormat(FurnitureMime)) {
        dragPreview(e->mimeData(),e->position());
        if (m_document.place(m_preview)) e->acceptProposedAction();
    }
    m_dragCatalog=false; m_preview={}; update();
}
}
