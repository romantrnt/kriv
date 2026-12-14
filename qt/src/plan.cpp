#include "user_settings.hpp"
#include "plan.hpp"
#include "wall_layers.hpp"
#include "cad.hpp"
#include "cadcraft.hpp"
#include <QAction>
#include <QApplication>
#include <QMenu>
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
    connect(&document,&Document::changed,this,[this] {
        cancelCadPlacement();
        m_datumSnap.reset();
        m_doorCheck={};
        m_passage={};
        m_roomPreview={};
        refreshCurves();
        if (m_fit) fit(); else update();
    });
    connect(&document,&Document::selectionChanged,this,[this] {
        cancelCadPlacement();
        const auto partition=m_document.selectedPartitionWall();
        if (partition>=0 || !m_document.selection().isEmpty() || m_wall>=outline(m_document.room()).size())
            m_wall=partition;
        update();
    });
    connect(&document,&Document::replaced,this,[this] { drawRoom(false); m_wall=-1; fit(); });
}
QPointF Plan::fromWorld(QPointF value) const {
    return QPointF((width()+Ruler)*.5,(height()+Ruler)*.5)+(value-m_centre)*m_scale;
}
QPointF Plan::toWorld(QPointF value) const {
    return (value-QPointF((width()+Ruler)*.5,(height()+Ruler)*.5))/m_scale+m_centre;
}
void Plan::fit() {
    m_fit=true;
    const auto shell=outline(m_document.room());
    auto bounds=shell.boundingRect();
    if (!m_curveRender.isEmpty()) bounds=bounds.isEmpty()?m_curveBounds:bounds.united(m_curveBounds);
    if (!m_placingCad)
        for (const auto &entry : m_document.objects())
            bounds=bounds.united(objectFootprint(entry.toObject()).boundingRect());
    // An empty CAD scene can still have useful off-origin construction axes.
    // Fit their origins with context, never the infinite drawing extents.
    if (bounds.width()<=.0004 && bounds.height()<=.0004 && m_datumsVisible) {
        for (const auto &value : m_document.constructionAxes()) {
            const auto axis=value.toObject();
            if (!axis.value("visible").toBool()) continue;
            const auto at=datums::origin(axis);
            bounds=bounds.united(QRectF(at-QPointF(.5,.5),QSizeF(1,1)));
        }
    }
    if (bounds.width()>.0004 && bounds.height()>.0004) {
        m_centre=bounds.center();
        m_scale=std::clamp(std::min((width()-170.0)/bounds.width(),(height()-158.0)/bounds.height()),
                           12.0,shell.isEmpty()?18000.0:250.0);
    } else if (shell.isEmpty()) {
        m_centre={};
        m_scale=2000;
    }
    update();
}
void Plan::frameSelection() {
    const auto item=m_document.selectedObject();
    if (item.isEmpty()) return;
    const auto bounds=objectFootprint(item).boundingRect();
    if (bounds.isEmpty()) return;
    m_centre=bounds.center();
    m_scale=std::clamp(std::min((width()-170.0)/bounds.width(),(height()-158.0)/bounds.height()),12.0,18000.0);
    m_fit=false;
    update();
}
void Plan::resizeEvent(QResizeEvent *) { if (m_fit) fit(); }
void Plan::showConstructionAxes(bool enabled) {m_datumsVisible=enabled;m_datumSnap.reset();update();}
void Plan::showGrid(bool enabled) { m_grid=enabled; update(); }
void Plan::drawRoom(bool enabled) {
    m_cameraPlacement=false;m_cameraOrigin.reset();
    m_drawing=enabled;
    m_curveTool.clear();
    m_curvePoints.clear();
    m_curveSnap.reset();
    m_partition=m_profileTool=m_placingCad=false;
    m_openingTool=-1;
    m_sketch.clear();
    m_snap.reset();
    m_datumSnap.reset();
    m_preview={};
    if (enabled) {
        if (outline(m_document.room()).isEmpty() && m_document.objects().isEmpty() && m_document.constructionAxes().isEmpty()) {
            m_centre={};
            m_scale=120;
            m_fit=false;
        }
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
    m_document.select({});
    m_wall=-1;
    m_drawing=m_partition=true;
    setCursor(Qt::CrossCursor);
    emit notice("Click the start and end of the partition. Esc cancels.");
}

void Plan::drawProfile() {
    drawRoom(false);
    m_drawing=m_profileTool=true;
    m_document.select({});
    m_wall=-1;
    setCursor(Qt::CrossCursor);
    emit notice("Draw a closed profile. Shift makes an orthogonal edge. Enter closes the sketch.");
}
void Plan::armCadPlacement() {
    drawRoom(false);
    m_placingCad=true;
    fit();
    m_wall=-1;
    setCursor(Qt::CrossCursor);
    emit notice("Click a clear position to place this CAD body on the floor. Esc cancels.");
}
void Plan::cancelCadPlacement() {
    if (!m_placingCad) return;
    m_placingCad=false;
    m_preview={};
    unsetCursor();
    update();
}
void Plan::paintConstructionAxes(QPainter &p) const {
 if(!m_datumsVisible)return;
 const QRectF visible(toWorld({Ruler+16.0,Ruler+16.0}),toWorld({width()-16.0,height()-26.0}));
 p.save();auto labelFont=font();labelFont.setPixelSize(11);p.setFont(labelFont);
 for(const auto &v:m_document.constructionAxes()){
  const auto axis=v.toObject();if(!axis.value("visible").toBool())continue;
  const auto line=datums::clippedAxis(axis,visible);if(!line)continue;
  const auto a=fromWorld(line->p1()),b=fromWorld(line->p2());p.setPen(QPen(QColor("#668390"),1,Qt::DashDotLine));p.drawLine(a,b);
  const auto name=axis.value("name").toString();
  for(const auto point:{a,b}){
   p.setPen(QPen(QColor("#476575"),1));p.setBrush(paper);p.drawEllipse(point,10,10);
   if(name.size()<=3)p.drawText(QRectF(point-QPointF(10,10),QSizeF(20,20)),Qt::AlignCenter,name);
   else {
    const double textWidth=p.fontMetrics().horizontalAdvance(name);
    p.drawText(point+QPointF(point.x()>width()/2.0?-13-textWidth:13,4),name);
   }
  }
 }
 p.restore();
}
void Plan::paintGrid(QPainter &p) const {
    if (!m_grid) return;
    const auto step=adaptiveGrid(m_scale>600?.001:.1,m_scale,10.0);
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
    const bool millimetres=m_scale>600;
    const auto step=adaptiveGrid(millimetres?.001:.1,m_scale,7.0);
    const auto a=toWorld({Ruler,Ruler}), b=toWorld({double(width()),double(height())});
    auto rulerFont=font(); rulerFont.setPixelSize(10); p.setFont(rulerFont);
    for (int i=int(std::floor(a.x()/step));i<=int(std::ceil(b.x()/step));++i) {
        const auto x=fromWorld({i*step,0}).x();
        if (x<Ruler) continue;
        const bool major=i%5==0;
        p.drawLine(QPointF(x,Ruler-1),QPointF(x,Ruler-(major?8:4)));
        if (major) p.drawText(QPointF(x+3,10),QLocale::c().toString(i*step*(millimetres?1000:1),'g',5));
    }
    for (int i=int(std::floor(a.y()/step));i<=int(std::ceil(b.y()/step));++i) {
        const auto y=fromWorld({0,i*step}).y();
        if (y<Ruler) continue;
        const bool major=i%5==0;
        p.drawLine(QPointF(Ruler-1,y),QPointF(Ruler-(major?8:4),y));
        if (major) {
            p.save(); p.translate(10,y-2); p.rotate(-90);
            p.drawText(QPointF(0,0),QLocale::c().toString(i*step*(millimetres?1000:1),'g',5)); p.restore();
        }
    }
    p.setPen(ink);
    p.drawText(QRect(0,0,Ruler,Ruler),Qt::AlignCenter,millimetres?"mm":"m");
}

void Plan::paintItem(QPainter &p,const QJsonObject &item,bool preview) {
    if (item.isEmpty()) return;
    QPolygonF shape;
    for (const auto &position : footprint(item)) shape.append(fromWorld(position));
    const auto picked=!preview && m_document.selection()==item.value("id").toString();
    const auto rug=item.value("kind").toString()=="rug";
    const auto tint=QColor(item.value("color").toString("#625d50"));
    const bool fits=!preview || (m_placingCad?m_document.fits(item):m_document.canPlace(item));
    QColor body=preview?(fits?QColor(57,133,116,76):QColor(177,69,53,72)):tint;
    if (!preview) body.setAlpha(rug?39:72);
    p.setPen(QPen(picked?activeInk:ink,picked?1.8:0.85,preview?Qt::DashLine:Qt::SolidLine));
    p.setBrush(body);
    if (isCad(item)) {
        const auto origin=fromWorld({});
        QTransform screen;
        screen.translate(origin.x(),origin.y());
        screen.scale(m_scale,m_scale);
        p.drawPath(screen.map(objectFootprint(item)));
        const auto cad=item.value("cad").toObject();
        if (picked && !cad.value("profile").toArray().isEmpty() && shape.boundingRect().width()>38) {
            if (cad.contains("sketch")) {
                const auto points=profileMm(cad);
                double winding=0;
                for (int i=0;i<points.size();++i) {
                    const auto a=points[i],b=points[(i+1)%points.size()];
                    winding+=a.x()*b.y()-b.x()*a.y();
                }
                const auto constraints=cad.value("sketch").toObject().value("constraints").toArray();
                for (int i=0;i<constraints.size();++i) {
                    const auto dimension=constraints[i].toObject();
                    if (dimension.value("type")!="length") continue;
                    const int index=dimension.value("a").toInt();
                    if (index<0 || index>=points.size()) continue;
                    const auto a=cadToWorld(item,points[index]),b=cadToWorld(item,points[(index+1)%points.size()]);
                    const QLineF edge(a,b);
                    if (edge.length()*m_scale<28) continue;
                    const auto offset=perpendicular(unit(b-a))*(winding<0?20:-20);
                    paintDimension(p,edge,offset,QString::number(dimension.value("x").toDouble(),'g',7)+" mm",-100-i);
                }
            } else {
                const auto w=cad.value("width").toDouble(),d=cad.value("depth").toDouble();
                const auto a=cadToWorld(item,{0,0}),b=cadToWorld(item,{w,0}),c=cadToWorld(item,{0,d});
                const QLineF width(a,b), depth(a,c);
                paintDimension(p,width,-perpendicular(unit(b-a))*24,QString::number(w,'f',1)+" mm",-3);
                paintDimension(p,depth,perpendicular(unit(c-a))*24,QString::number(d,'f',1)+" mm",-4);
            }
            if (!item.value("solid").toBool()) {
                p.setBrush(activeInk);
                for (const auto &corner : shape) p.drawEllipse(corner,3.5,3.5);
            }
        }
        return;
    }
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
    for (const auto &stroke : line.lines) p.drawLine(stroke);
    const auto axis=unit(line.last-line.first);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPolygon(architecturalTick(line.first,axis,9));
    p.drawPolygon(architecturalTick(line.last,axis,9));
    p.setPen(color);
    const QSizeF size(metrics.horizontalAdvance(label)+10,metrics.height()+4);
    const QRectF text(line.caption-QPointF(size.width(),size.height())*.5,size);
    p.fillRect(text,paper);
    p.drawText(text,Qt::AlignCenter,label);
    if (wall>=0 || wall<=-3) m_labels.insert(wall,text);
}

void Plan::paintRoom(QPainter &p) {
    const auto room=m_document.room();
    const auto walls=outline(room);
    if (walls.isEmpty()) {
        for (const auto &entry : m_document.objects()) {
            const auto item=entry.toObject();
            if (!(m_moving && item.value("id")==m_document.selection())) paintItem(p,item);
        }
        if (!m_preview.isEmpty()) paintItem(p,m_preview,true);
        return;
    }
    QPolygonF inner;
    for (const auto &corner : insideOutline(room)) inner.append(fromWorld(corner));
    p.setPen(Qt::NoPen);
    p.setBrush(floorColour);
    p.drawPolygon(inner);
    auto objects=m_document.objects();
    if(m_moving && !m_preview.isEmpty()){
        const auto group=m_document.placementGroup(m_preview);
        for(int i=0;i<objects.size();++i){
            const auto id=objects.at(i).toObject()["id"].toString();
            if(group.contains(id))objects[i]=group.value(id);
        }
    }
    for (const auto &value : objects)
        if (value.toObject().value("kind").toString()=="rug" &&
            !(m_moving && value.toObject()["id"]==m_document.selection()))paintItem(p,value.toObject());
    for (const auto &value : objects) {
        const auto item=value.toObject();
        if (item.value("kind").toString()!="rug" && !(m_moving&&item.value("id").toString()==m_document.selection()))
            paintItem(p,item);
    }
    const auto thickness=room.value("thickness").toDouble();
    if (!m_passage.reachable.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(49,132,110,84));
        const auto size=m_passage.spacing*m_scale;
        for (const auto &cell : m_passage.reachable) {
            const auto pixel=fromWorld(cell);
            p.drawRect(QRectF(pixel-QPointF(size*.45,size*.45),QSizeF(size*.90,size*.90)));
        }
    }
    const bool layered=walllayers::enabled(room);
    const auto layers=layered?walllayers::section(room,1.0):QVector<walllayers::Piece>{};
    QTransform screen;const auto origin=fromWorld({});screen.translate(origin.x(),origin.y());screen.scale(m_scale,m_scale);
    for (int wall=0;wall<walls.size()+room.value("partitions").toArray().size();++wall) {
        const auto edge=wallAxis(room,wall);
        const auto a=edge.p1(), b=edge.p2();
        const auto axis=unit(b-a);
        const auto color=wall==m_wall?activeInk:ink;
        if(layered) {
            for(const auto &piece:layers)if(piece.wall==wall) {
                p.setPen(QPen(wall==m_wall?activeInk:ink,wall==m_wall?1.2:.65));
                p.setBrush(piece.core?ink:QColor(piece.material.value("color").toString()));
                p.drawPath(screen.map(piece.footprint));
            }
        } else {
            p.setPen(QPen(color,std::max(2.0,m_scale*thickness),Qt::SolidLine,Qt::SquareCap));
            p.drawLine(fromWorld(a),fromWorld(b));
        }
        for (const auto &opening : roomOpenings(room,wall)) {
            const auto &data=opening.data;
            const auto width=data.value("width").toDouble();
            const auto start=a+axis*(data.value("offset").toDouble()-width*.5);
            const auto end=start+axis*width;
            const auto openingPixels=std::max(2.0,m_scale*thickness);
            if(!layered) {
                p.setPen(QPen(opening.ref.window?QColor("#81a4ab"):floorColour,openingPixels,Qt::SolidLine,Qt::FlatCap));
                p.drawLine(fromWorld(start),fromWorld(end));
            }
            p.setPen(QPen(opening.ref.window?floorColour:QColor("#655d4f"),1));
            if (opening.ref.window) {
                p.drawLine(fromWorld(start),fromWorld(end));
                continue;
            }
            QPolygonF arc;
            QPointF hinge;
            for (int i=0;i<=24;++i) arc.append(fromWorld(doorTip(room,opening,i*90.0/24,&hinge)));
            p.drawPolyline(arc);
            const auto pose=std::clamp(data.value("angle").toDouble(),0.0,90.0);
            p.drawLine(fromWorld(hinge),fromWorld(doorTip(room,opening,pose)));
        }
    }
    if (m_doorCheck.exists) {
        p.setPen(QPen(m_doorCheck.blockedBy.isEmpty()?QColor("#167467"):QColor("#ae492a"),3,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(fromWorld(m_doorCheck.hinge),fromWorld(m_doorCheck.leaf));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(fromWorld(m_doorCheck.leaf),4,4);
    }
    for (int i=0;i<walls.size();++i) {
        const QLineF axis(walls[i],walls[(i+1)%walls.size()]);
        const auto edge=insideEdge(room,i);
        paintDimension(p,edge,outward(walls,axis)*(thickness*m_scale+20.0),
                       (layered?QString::number(edge.length()*1000,'f',2):QString::number(qRound64(edge.length()*1000))),i);
    }
    const auto section=room.value("section").toObject();
    if (section.value("enabled").toBool()) {
        const auto bounds=walls.boundingRect().adjusted(-.3,-.3,.3,.3);
        const auto offset=section.value("offset").toDouble();
        const bool z=section.value("axis").toInt()==1;
        const QPointF a=z?QPointF(bounds.left(),offset):QPointF(offset,bounds.top());
        const QPointF b=z?QPointF(bounds.right(),offset):QPointF(offset,bounds.bottom());
        p.setPen(QPen(QColor("#804b6d"),2,Qt::DashDotLine));
        p.drawLine(fromWorld(a),fromWorld(b));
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
    if (!m_drawing || m_partition || m_profileTool) paintRoom(p);
    paintConstructionAxes(p);
    if(m_cameraPlacement && m_cameraOrigin) {
        const auto a=fromWorld(*m_cameraOrigin),b=fromWorld(m_pointer);
        p.setPen(QPen(activeInk,2,Qt::DashLine));p.setBrush(activeInk);p.drawEllipse(a,5,5);p.drawLine(a,b);
    }
    if (!m_roomPreview.isEmpty()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#237268"),2,Qt::DashLine));
        const auto count=outline(m_roomPreview).size()+m_roomPreview.value("partitions").toArray().size();
        for (int i=0;i<count;++i) {
            const auto line=wallAxis(m_roomPreview,i);
            p.drawLine(fromWorld(line.p1()),fromWorld(line.p2()));
        }
    }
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
        if (last.length()>(m_profileTool?.002:.10)) {
            const auto offset=perpendicular(unit(last.p2()-last.p1()))*16.0;
            paintDimension(p,last,offset,QString::number(qRound64(last.length()*1000)),-2);
        }
    }
    paintCurves(p);
    if (m_snap && m_drawing) {
        const auto pnt=fromWorld(m_snap->point);
        p.setPen(QPen(hintInk,1.4));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(pnt-QPointF(5,5),QSizeF(10,10)));
    }
    if(m_datumSnap && m_drawing){const auto at=fromWorld(m_datumSnap->point);p.setPen(QPen(hintInk,1.5));p.setBrush(Qt::NoBrush);p.drawEllipse(at,5,5);p.drawText(at+QPointF(9,-9),(m_datumSnap->intersection?"Axes ":"Axis ")+m_datumSnap->names.join(" × "));}
    p.restore();
    paintRulers(p);
    const auto level=m_document.workingLevelId();
    if(!level.isEmpty())for(const auto &v:m_document.elevationLevels()){const auto l=v.toObject();if(l.value("id").toString()==level){const auto label=QString("Working level: %1 at %2 mm").arg(l.value("name").toString()).arg(l.value("elevation").toDouble()*1000,0,'f',2);p.setPen(hintInk);p.drawText(QPointF(Ruler+8,height()-10),label);break;}}

}
QPointF Plan::snap(QPointF position,Qt::KeyboardModifiers modifiers) {
    m_snap.reset();
    m_datumSnap.reset();
    if (modifiers.testFlag(Qt::AltModifier)) return position;
    const double step=m_profileTool?(m_scale>600?.005:.01):.1;
    if (!m_sketch.isEmpty() && modifiers.testFlag(Qt::ShiftModifier)) {
        const auto base=m_sketch.last();
        const auto d=position-base;
        const auto quantized=gridSnap(d,step);
        return base+(std::abs(d.x())>std::abs(d.y())?QPointF(quantized.x(),0):QPointF(0,quantized.y()));
    }
    QVector<QLineF> lines;
    for (qsizetype i=1;i<m_sketch.size();++i) lines.append({m_sketch[i-1],m_sketch[i]});
    if (m_profileTool) {
        for (const auto &entry : m_document.objects()) {
            const auto item=entry.toObject();
            if (!isCad(item)) continue;
            for (const auto &polygon : objectFootprint(item).toSubpathPolygons()) {
                for (qsizetype n=1;n<polygon.size();++n)
                    lines.append({polygon[n-1],polygon[n]});
            }
        }
    }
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
    m_snap=objectSnap(lines,position,preferenceNumber("snapping/captureRadius",3,30)/m_scale,base,m_partition);
    if (!m_snap && !m_document.drafting().isEmpty()) {
        const auto result=cadcraft::evaluate(m_document.drafting(),position,preferenceNumber("snapping/captureRadius",3,30)/m_scale,true);
        const auto hit=result.value("snap").toObject();
        if (!hit.isEmpty()) m_snap=drafting::Hit{drafting::Snap::Nearest,point(hit.value("point"))};
    }
    if (m_datumsVisible) {
        const auto datum=datums::snap(m_document.constructionAxes(),position,preferenceNumber("snapping/captureRadius",3,30)/m_scale);
        const bool separated=datum && (m_sketch.isEmpty() ||
            length(datum->point-m_sketch.last())>(m_profileTool?.0003:.01));
        if (separated && (!m_snap || length(datum->point-position)-
                (datum->intersection?1.65/m_scale:0)<length(m_snap->point-position))) {
            m_snap.reset();
            m_datumSnap=datum;
            return datum->point;
        }
    }
    if (m_snap && (m_sketch.isEmpty() || length(m_snap->point-m_sketch.last())>(m_profileTool?.0003:.01))) return m_snap->point;
    return gridSnap(position,step);
}
int Plan::partitionAt(QPointF world) const {
    // Match paintRoom's stacking order: a partition is opaque above a rug,
    // but neither its door gap nor the margin around it is a delete target.
    const auto room=m_document.room();
    const auto parts=room["partitions"].toArray();
    if (parts.isEmpty()) return -1;
    const int first=int(outline(room).size());
    if (walllayers::enabled(room)) {
        int hit=-1;
        for (const auto &piece:walllayers::section(room,1.0))
            if (piece.wall>=first && piece.footprint.contains(world)) hit=piece.wall;
        return hit;
    }
    const double half=std::max(room["thickness"].toDouble()*.5,1./m_scale);
    for (int i=int(parts.size())-1;i>=0;--i) {
        const auto axis=wallAxis(room,first+i);
        if (axis.isNull()) continue;
        const auto u=unit(axis.p2()-axis.p1());
        const auto along=QPointF::dotProduct(world-axis.p1(),u);
        if (along < -half || along>axis.length()+half ||
            std::abs(QPointF::dotProduct(world-axis.p1(),perpendicular(u)))>half) continue;
        const auto door=parts.at(i).toObject()["door"].toObject();
        if (!door.isEmpty() && std::abs(along-door["offset"].toDouble())<door["width"].toDouble()*.5) continue;
        return first+i;
    }
    return -1;
}
int Plan::nearestWall(QPointF at) const {
    const auto room=m_document.room();
    const int walls=outline(room).size()+room.value("partitions").toArray().size();
    auto limit=std::max(room.value("thickness").toDouble()*.5,12.0/m_scale);
    int chosen=-1;
    for (int i=0;i<walls;++i) {
        const auto distance=length(closest(wallAxis(room,i),at)-at);
        if (distance<=limit) { chosen=i; limit=distance; }
    }
    return chosen;
}
void Plan::armOpening(bool window) {
    drawRoom(false);
    m_document.select({});
    m_wall=-1;
    m_openingTool=window?1:0;
    setCursor(Qt::CrossCursor);
    emit notice(window?"Click an exterior wall to place a window.":"Click a wall to place a door.");
}
void Plan::showDoorCheck(DoorCheck result) {
    m_doorCheck=std::move(result);
    m_passage={};
    update();
}
void Plan::showRoomPreview(QJsonObject room) {
    m_roomPreview=std::move(room);
    update();
}
void Plan::showPassage(PassageCheck result) {
    m_passage=std::move(result);
    m_doorCheck={};
    update();
}
void Plan::armCameraPlacement() {
    drawRoom(false);cancelCadPlacement();m_openingTool=-1;m_cameraPlacement=true;
    m_cameraOrigin.reset();setCursor(Qt::CrossCursor);setFocus();
    emit notice(tr("Click a camera position inside the room."));update();
}
void Plan::mousePressEvent(QMouseEvent *e) {
    const auto pixel=e->position();
    m_press=pixel;
    m_waitForRelease=false;
    m_last=pixel;
    if (e->button()==Qt::MiddleButton || e->button()==Qt::RightButton) {
        m_panning=true; m_panMoved=false; setCursor(Qt::ClosedHandCursor); return;
    }
    if (e->button()!=Qt::LeftButton) return;
    auto world=toWorld(pixel);
    if(m_cameraPlacement) {
        const auto room=m_document.room();
        if(!m_cameraOrigin) {
            const auto interior=walllayers::offsetOutline(room,false,true);
            if(!interior.containsPoint(world,Qt::OddEvenFill) || walllayers::solidFootprint(room,1.25).contains(world)) {
                emit notice(tr("Place the camera inside the room, clear of walls."));return;
            }
            m_cameraOrigin=world;m_pointer=world;emit notice(tr("Click the direction to look. Esc cancels."));update();return;
        }
        if(QLineF(*m_cameraOrigin,world).length()<.10){emit notice(tr("Choose a direction farther from the camera."));return;}
        const auto eye=*m_cameraOrigin;m_cameraPlacement=false;m_cameraOrigin.reset();unsetCursor();update();
        emit cameraPlaced(eye,world);return;
    }
    if (!m_curveTool.isEmpty()) { curveClick(world,e->modifiers()); return; }
    if (m_placingCad) {
        const auto at=m_document.cadRoomPlacement(world);
        QString reason;
        if (!m_document.fits(at,&reason)) {
            m_preview=at;
            emit notice(reason);
            update();
            return;
        }
        if (m_document.move(at)) {
            cancelCadPlacement();
            emit notice("Placed "+at.value("name").toString()+" in the room. Its CAD features remain editable.");
        }
        return;
    }
    if (m_openingTool>=0) {
        const auto room=m_document.room();
        const int wall=nearestWall(world);
        if (wall<0 || (m_openingTool==1 && wall>=outline(room).size())) {
            emit notice("Click the centre line of an eligible wall.");
            return;
        }
        const auto axis=wallAxis(room,wall);
        if (axis.length()<.35) { emit notice("Choose a wall at least 350 mm long."); return; }
        const bool window=m_openingTool==1;
        const auto width=std::min(window?1.2:.9,axis.length()-.10);
        const auto offset=std::clamp(length(closest(axis,world)-axis.p1()),width*.5+.05,axis.length()-width*.5-.05);
        m_openingTool=-1;
        m_document.selectPartitionWall(wall);
        m_wall=wall;
        unsetCursor();
        emit openingEdit({wall,-1,window},{{"width",width},{"offset",offset},{"height",window?1.10:2.05},
                                          {"sill",window?.90:0.0}});
        return;
    }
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
        if ((m_sketch.isEmpty() || length(m_sketch.last()-world)>=(m_profileTool?.0005:.20)) && m_sketch.size()<(m_profileTool?32:24)) m_sketch.append(world);
        m_pointer=world; update(); return;
    }
    const auto picked=cadcraft::evaluate(m_document.drafting(),world,8.0/m_scale,false).value("picked").toString();
    if (!picked.isEmpty()) {
        m_document.select(picked);
        m_wall=-1;
        m_moving=false;
        emit notice(m_document.selectedDrafting().value("type").toString()+" selected. Delete removes it; Undo restores it.");
        update();
        return;
    }
    for (auto i=m_labels.constBegin();i!=m_labels.constEnd();++i) {
        if (i.value().contains(pixel)) { editDimension(i.key()); return; }
    }
    const int partition=partitionAt(world);
    m_moving=false;
    if (m_document.selectPartitionWall(partition)) {
        m_wall=partition;
        emit notice(tr("Partition selected. Delete removes it; Undo restores it."));
        update();
        return;
    }
    const auto id=m_document.objectAt(world);
    m_document.select(id);
    m_wall=-1;
    if (!id.isEmpty()) {
        const auto item=m_document.selectedObject();
        m_moveOffset=QPointF(item.value("x").toDouble(),item.value("z").toDouble())-world;
    } else {
        const auto nearest=nearestWall(world);
        m_wall=m_document.isPartitionWall(nearest)?-1:nearest;
        if (m_wall>=0) emit notice("Click a dimension to edit its length. Double-click an opening to edit it.");
    }
    update();
}
void Plan::mouseMoveEvent(QMouseEvent *e) {
    const auto pixel=e->position();
    if (m_panning) {
        if (!m_panMoved && e->buttons().testFlag(Qt::RightButton) &&
            (pixel-m_press).manhattanLength()<QApplication::startDragDistance()) return;
        m_panMoved=true;
        m_fit=false;
        m_centre-=(pixel-m_last)/m_scale;
    }
    const auto world=toWorld(pixel);
    if(m_cameraPlacement){m_pointer=world;update();return;}
    m_last=pixel;
    emit coordinate(world);
    if (m_placingCad) {
        m_preview=m_document.cadRoomPlacement(world);
        QString reason;
        emit notice(m_document.fits(m_preview,&reason)?"Click to place the CAD body on the floor. Esc cancels.":reason);
        update();
        return;
    }
    if (!m_curveTool.isEmpty()) {
        m_pointer=snapCurve(world,e->modifiers());
        update();
        return;
    }
    if (m_drawing) m_pointer=snap(world,e->modifiers());
    if (!m_waitForRelease && !m_drawing && e->buttons().testFlag(Qt::LeftButton) && !m_document.selectedObject().isEmpty() && length(pixel-m_press)>5.0) {
        if(!m_moving && m_document.plannerPlacement() && !isCad(m_document.selectedObject()))
            emit notice(tr("Hold Ctrl for smooth placement. Esc cancels."));
        m_moving=true;
        m_preview=m_document.moved(world+m_moveOffset,e->modifiers().testFlag(Qt::ControlModifier));
    }
    if (m_panning || m_drawing || m_moving) update();
}
void Plan::mouseReleaseEvent(QMouseEvent *e) {
    if (m_panning) {
        m_panning=false;
        setCursor(m_drawing || m_placingCad || !m_curveTool.isEmpty()?Qt::CrossCursor:Qt::ArrowCursor);
        if (!m_panMoved && e->button()==Qt::RightButton && !m_drawing && !m_placingCad &&
            m_openingTool<0 && m_curveTool.isEmpty() && !m_cameraPlacement &&
            (e->position()-m_press).manhattanLength()<QApplication::startDragDistance()) {
            auto *remove=window()->findChild<QAction *>("edit-delete");
            if (remove && m_document.selectPartitionWall(partitionAt(toWorld(m_press)))) {
                auto *menu=new QMenu(this);
                menu->setObjectName("plan-partition-context");
                connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
                menu->addAction(remove);
                menu->popup(e->globalPosition().toPoint());
            }
        }
    }
    if (m_moving && e->button()==Qt::LeftButton) {
        QString error;
        if (!m_document.canPlace(m_preview,&error)) emit notice(error);
        else m_document.move(m_preview);
        m_preview={}; m_moving=false; update();
    }
}
void Plan::mouseDoubleClickEvent(QMouseEvent *e) {
    if (!m_curveTool.isEmpty() || m_drawing || m_placingCad || m_openingTool>=0 || e->button()!=Qt::LeftButton) return;
    const auto here=toWorld(e->position());
    const auto wall=nearestWall(here);
    if (wall<0) return;
    const auto room=m_document.room();
    const auto axis=wallAxis(room,wall);
    const auto along=length(closest(axis,here)-axis.p1());
    for (const auto &opening : roomOpenings(room,wall)) {
        if (std::abs(along-opening.data.value("offset").toDouble())<=opening.data.value("width").toDouble()*.5) {
            emit openingEdit(opening.ref,opening.data);
            return;
        }
    }
    editDimension(wall);
}
void Plan::wheelEvent(QWheelEvent *e) {
    const auto point=userPreference("navigation/planZoomAnchor")==QStringLiteral("centre")?QPointF(rect().center()):e->position();
    const auto anchor=toWorld(point);
    m_scale=std::clamp(m_scale*std::pow(1.0016,e->angleDelta().y()*preferenceNumber("navigation/zoomSensitivity",.1,4)*(userPreference("navigation/invertZoom").toBool()?-1:1)),6.0,18000.0);
    m_centre+=anchor-toWorld(point);
    m_fit=false; update();
}
void Plan::keyReleaseEvent(QKeyEvent *e) {
    if(m_moving && e->key()==Qt::Key_Control && !e->isAutoRepeat()){
        m_preview=m_document.moved(toWorld(m_last)+m_moveOffset);update();e->accept();return;
    }
    QWidget::keyReleaseEvent(e);
}
void Plan::keyPressEvent(QKeyEvent *e) {
    if(m_moving && e->key()==Qt::Key_Control && !e->isAutoRepeat()){
        m_preview=m_document.moved(toWorld(m_last)+m_moveOffset,true);update();e->accept();return;
    }
    if(m_moving && e->key()==Qt::Key_Escape){
        m_waitForRelease=true;m_moving=false;m_preview={};update();e->accept();return;
    }
    if (e->key()==Qt::Key_Escape) {
        if(m_cameraPlacement){m_cameraPlacement=false;m_cameraOrigin.reset();unsetCursor();update();emit notice(tr("Camera placement canceled."));}
        else if (!m_curveTool.isEmpty()) { drawRoom(false); emit notice("Exact drafting canceled."); }
        else if (m_placingCad) { cancelCadPlacement(); emit notice("CAD placement canceled."); }
        else if (m_drawing || m_openingTool>=0) { drawRoom(false); emit sketchCanceled(); }
        else { m_document.select({}); m_wall=-1; m_preview={}; m_doorCheck={}; m_passage={}; update(); }
    } else if (e->key()==Qt::Key_Return || e->key()==Qt::Key_Enter) {
        if (m_drawing && !m_partition) finishSketch();
        else if (m_wall>=0) editDimension(m_wall);
    } else QWidget::keyPressEvent(e);
}
void Plan::editDimension(int wall) {
    const auto mark=m_labels.value(wall);
    if (mark.isNull()) return;
    if (m_editor) { m_editor->hide(); m_editor->deleteLater(); }
    const bool profile=wall<=-3, driving=wall<=-100;
    const auto item=m_document.selectedObject();
    const auto cad=item.value("cad").toObject();
    const auto constraints=cad.value("sketch").toObject().value("constraints").toArray();
    const int constraint=-100-wall;
    const QString axis=wall==-3?"width":"depth";
    if (profile && !cad.contains(axis)) return;
    if (driving && (constraint>=constraints.size() || constraints[constraint].toObject().value("type")!="length")) return;
    if (!profile) {
        if (!m_document.selectPartitionWall(wall)) m_document.select({});
        m_wall=wall;
    }
    auto *entry=new WallEditor(this);
    m_editor=entry;
    entry->setObjectName("inline-dimension");
    entry->setAccessibleName(driving?"Driving length":profile?QString("Profile ")+axis:"Finished wall length");
    entry->setRange(driving?.02:profile?.5:200,profile && !driving?30000:60000);
    entry->setDecimals(driving?6:profile?2:1);
    entry->setValue(driving?constraints[constraint].toObject().value("x").toDouble():
                    profile?cad.value(axis).toDouble():insideEdge(m_document.room(),wall).length()*1000);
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
    entry->apply=[this,entry,wall,profile,driving,constraint,axis,id=item.value("id").toString()] {
        QString error;
        bool applied=false;
        if (profile) {
            auto next=m_document.selectedObject().value("cad").toObject();
            if (m_document.selection()!=id) { emit notice("Select the sketch before editing its dimension."); return; }
            if (driving) {
                auto list=next.value("sketch").toObject().value("constraints").toArray();
                if (constraint>=list.size()) { emit notice("Reopen the driving dimension."); return; }
                auto length=list[constraint].toObject();
                length.insert("x",entry->value());
                list.replace(constraint,length);
                applied=m_document.editSketch(id,list,&error);
            } else {
                next.insert(axis,entry->value());
                applied=m_document.editCad(id,next,"Set profile dimension",&error);
            }
        } else applied=m_document.resizeWall(wall,entry->value()/1000,&error);
        if (!applied) { emit notice(error); return; }
        m_editor=nullptr;
        entry->hide(); entry->deleteLater(); setFocus();
        emit notice(profile?"Profile dimension applied.":"Wall length applied.");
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
    if (m_profileTool) {
        QString error;
        if (!m_document.addProfile(m_sketch,&error)) { emit notice(error); return; }
        drawRoom(false);
        emit sketchCanceled();
        emit notice("Profile closed. Edit its dimensions or use Extrude.");
        return;
    }
    emit sketchReady(m_sketch);
}
void Plan::dragPreview(const QMimeData *data,QPointF position,bool precision) {
    cancelCadPlacement();
    m_dragCatalog=true;
    m_preview=catalogPreview(m_document,*data,toWorld(position),precision);
    QString error;
    if (!m_document.canPlace(m_preview,&error)) emit notice(error);
    else emit notice("Release to place "+m_preview.value("name").toString()+".");
    update();
}
void Plan::dragEnterEvent(QDragEnterEvent *e) {
    if (m_drawing || !e->mimeData()->hasFormat(FurnitureMime)) return;
    dragPreview(e->mimeData(),e->position(),e->modifiers().testFlag(Qt::ControlModifier));
    e->acceptProposedAction();
}
void Plan::dragMoveEvent(QDragMoveEvent *e) {
    if (m_dragCatalog && e->mimeData()->hasFormat(FurnitureMime)) {
        dragPreview(e->mimeData(),e->position(),e->modifiers().testFlag(Qt::ControlModifier)); e->acceptProposedAction();
    }
}
void Plan::dragLeaveEvent(QDragLeaveEvent *) { m_dragCatalog=false; m_preview={}; update(); }
void Plan::dropEvent(QDropEvent *e) {
    if (m_dragCatalog && e->mimeData()->hasFormat(FurnitureMime)) {
        dragPreview(e->mimeData(),e->position(),e->modifiers().testFlag(Qt::ControlModifier));
        QString error;
        if (dropCatalog(m_document,*e->mimeData(),m_preview,&error)) {
            e->acceptProposedAction();
            setFocus(Qt::MouseFocusReason);
            emit notice("Placed "+m_preview.value("name").toString()+".");
        } else emit notice(error);
    }
    m_dragCatalog=false; m_preview={}; update();
}
}
