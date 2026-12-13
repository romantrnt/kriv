#include "window.hpp"
#include "plan.hpp"
#include "cadcraft.hpp"
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QMenu>
#include <QPainter>
#include <QStatusBar>
#include <QSet>
#include <cmath>
#include <numbers>

namespace kriv {
void Window::addDraftingActions(QMenu *insert) {
    auto *menu=insert->addMenu("Exact drafting");
    const QString types[]={"circle","arc","spline","dimension"};
    const QString labels[]={"Circle from centre and radius","Arc from centre and endpoints",
                            "Cubic spline from four control points","Aligned dimension from two points and an offset"};
    for (int i=0;i<4;++i) {
        const auto type=types[i];
        auto *action=menu->addAction(labels[i],this,[this,type] {
            setViewMode(ViewMode::Plan);
            m_selectAction->setChecked(true);
            m_plan->drawCurve(type);
        });
        action->setObjectName("draw-cadcraft-"+type);
        action->setStatusTip("Draw exact CADCraft geometry in Plan. Esc cancels; Alt disables snapping.");
    }
    auto *edit=menu->addAction("Edit exact parameters…",this,&Window::editDraftingEntity);
    edit->setObjectName("edit-cadcraft-entity");
    edit->setEnabled(!m_document.selectedDrafting().isEmpty());
    connect(&m_document,&Document::selectionChanged,edit,[this,edit] {
        edit->setEnabled(!m_document.selectedDrafting().isEmpty());
    });
}
void Window::editDraftingEntity() {
    auto entity=m_document.selectedDrafting();
    if (entity.isEmpty()) return;
    const auto type=entity.value("type").toString();
    QDialog dialog(this);
    dialog.setWindowTitle("Exact "+type);
    auto *form=new QFormLayout(&dialog);
    QHash<QString,QDoubleSpinBox *> fields;
    QSet<QString> modified;
    auto number=[&](const QString &key,double value,bool angle=false) {
        auto *spin=new QDoubleSpinBox(&dialog);
        spin->setObjectName("cadcraft-"+key);
        const double limit=angle?1000000*180/std::numbers::pi:1000000000;
        spin->setRange(-limit,limit);
        spin->setDecimals(angle?8:6);
        spin->setSuffix(angle?"°":" mm");
        spin->setValue(angle?value*180/std::numbers::pi:value*1000);
        form->addRow(key,spin);
        fields.insert(key,spin);
        connect(spin,&QDoubleSpinBox::valueChanged,&dialog,[&,key] { modified.insert(key); });
    };
    QStringList pointKeys;
    if (type=="circle" || type=="arc") {
        pointKeys={"center"};
        number("radius",entity.value("radius").toDouble());
        fields["radius"]->setMinimum(.001);
        if (type=="arc") {
            number("start",entity.value("start").toDouble(),true);
            number("end",entity.value("end").toDouble(),true);
        }
    } else if (type=="dimension") pointKeys={"a","b","at"};
    else if (type=="spline") {
        const auto control=entity.value("control").toArray();
        // Native authoring creates four controls. Imported larger splines remain intact.
        if (control.size()>16) { statusBar()->showMessage("Parameter editing supports up to 16 spline controls.",6000);return; }
        for (qsizetype i=0;i<control.size();++i) {
            const auto p=point(control[i]);
            number(QString("control-%1-x").arg(i),p.x());
            number(QString("control-%1-y").arg(i),p.y());
        }
    }
    for (const auto &key : pointKeys) {
        const auto p=point(entity.value(key));
        number(key+"-x",p.x());
        number(key+"-y",p.y());
    }
    auto *error=new QLabel(&dialog);
    error->setWordWrap(true);
    form->addRow(error);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
        auto next=entity;
        auto value=[&](const QString &key,double original) {
            return modified.contains(key)?fields[key]->value()/1000:original;
        };
        for (const auto &key : pointKeys) {
            const auto p=point(entity.value(key));
            next.insert(key,jsonPoint({value(key+"-x",p.x()),value(key+"-y",p.y())}));
        }
        if (type=="circle" || type=="arc") next.insert("radius",value("radius",entity.value("radius").toDouble()));
        if (type=="arc") for (const auto &key : {QString("start"),QString("end")})
            if (modified.contains(key)) next.insert(key,fields[key]->value()*std::numbers::pi/180);
        if (type=="spline") {
            auto control=entity.value("control").toArray();
            for (qsizetype i=0;i<control.size();++i)
                control.replace(i,jsonPoint({value(QString("control-%1-x").arg(i),point(control[i]).x()),
                                             value(QString("control-%1-y").arg(i),point(control[i]).y())}));
            next.insert("control",control);
        }
        QString reason;
        if (m_document.editDrafting(next,&reason)) dialog.accept();
        else error->setText(reason);
    });
    dialog.exec();
}
void Plan::drawCurve(const QString &type) {
    drawRoom(false);
    if (type!="circle" && type!="arc" && type!="spline" && type!="dimension") return;
    m_curveTool=type;
    m_curvePoints.clear();
    m_curveSnap.reset();
    m_document.select({});
    m_wall=-1;
    m_fit=false;
    setCursor(Qt::CrossCursor);
    setFocus();
    curvePrompt();
    update();
}
void Plan::curvePrompt() {
    QString step;
    const auto n=m_curvePoints.size();
    if (m_curveTool=="circle") step=n==0?"Click the centre.":"Click a point on the circumference.";
    else if (m_curveTool=="arc") step=n==0?"Click the centre.":n==1?"Click the start point (sets the radius).":"Click the end direction. The arc follows increasing plan angles.";
    else if (m_curveTool=="spline") step=QString("Click control point %1 of 4.").arg(n+1);
    else step=n==0?"Click the first measured point.":n==1?"Click the second measured point.":"Click the dimension line position.";
    emit notice(m_curveTool+": "+step+" Esc cancels. Alt disables snapping.");
}
QJsonObject Plan::curveCandidate(QPointF pointer) const {
    auto points=m_curvePoints;
    points.append(pointer);
    QJsonObject entity{{"id","draft-preview"},{"type",m_curveTool}};
    if (m_curveTool=="circle" || m_curveTool=="arc") {
        if (points.size()<2) return {};
        entity.insert("center",jsonPoint(points[0]));
        entity.insert("radius",QLineF(points[0],points[1]).length());
        if (m_curveTool=="arc") {
            if (points.size()<3) return {};
            const auto start=points[1]-points[0],end=points[2]-points[0];
            if (QLineF(points[0],points[2]).length()<1e-6) return {};
            entity.insert("start",std::atan2(start.y(),start.x()));
            entity.insert("end",std::atan2(end.y(),end.x()));
        }
    } else if (m_curveTool=="spline") {
        if (points.size()<2) return {};
        QJsonArray control;
        for (const auto &p : points) control.append(jsonPoint(p));
        entity.insert("control",control);
        entity.insert("degree",std::min(3,int(points.size())-1));
    } else if (m_curveTool=="dimension") {
        if (points.size()<3) return {};
        entity.insert("a",jsonPoint(points[0]));
        entity.insert("b",jsonPoint(points[1]));
        entity.insert("at",jsonPoint(points[2]));
    } else return {};
    return entity;
}
QPointF Plan::snapCurve(QPointF position,Qt::KeyboardModifiers modifiers) {
    m_curveSnap.reset();
    m_curveSnapName.clear();
    if (modifiers.testFlag(Qt::AltModifier)) return position;
    const auto result=cadcraft::evaluate(m_document.drafting(),position,11.0/m_scale,true);
    const auto hit=result.value("snap").toObject();
    if (!hit.isEmpty()) {
        const auto at=point(hit.value("point"));
        m_curveSnap=at;
        m_curveSnapName=hit.value("name").toString();
        return at;
    }
    return drafting::gridSnap(position,.001);
}
void Plan::curveClick(QPointF position,Qt::KeyboardModifiers modifiers) {
    const auto at=snapCurve(position,modifiers);
    const auto count=m_curveTool=="circle"?2:m_curveTool=="spline"?4:3;
    if (m_curveTool=="arc" && m_curvePoints.size()==2 && QLineF(m_curvePoints[0],at).length()<1e-6) {
        emit notice("The centre has no end direction. Choose a point away from it, or press Esc.");
        return;
    }
    if (m_curvePoints.size()+1==count) {
        const auto candidate=curveCandidate(at);
        QString error;
        if (!m_document.addDrafting(candidate,&error)) {
            emit notice(error+" Choose another point, or press Esc.");
            return;
        }
        const auto name=m_curveTool;
        drawRoom(false);
        emit notice(name+" added. Click its line to select; Delete removes it. Undo is available.");
    } else {
        // Reject a zero-radius circle or arc before asking for its next point.
        if (m_curveTool=="arc" && m_curvePoints.size()==1 && QLineF(m_curvePoints[0],at).length()<1e-6) {
            emit notice("Choose a start point away from the centre.");
            return;
        }
        m_curvePoints.append(at);
        m_pointer=at;
        curvePrompt();
    }
    update();
}
void Plan::paintCurves(QPainter &painter) {
    auto draw=[&](const QJsonArray &primitives,bool preview) {
        for (const auto &entry : primitives) {
            const auto primitive=entry.toObject();
            const auto id=primitive.value("id").toString();
            const QColor colour=preview?QColor("#1b6a61"):id==m_document.selection()?QColor("#8c452f"):QColor("#343732");
            QPolygonF points;
            for (const auto &p : primitive.value("points").toArray()) points.append(fromWorld(point(p)));
            painter.setPen(QPen(colour,id==m_document.selection()?2.2:1.4,preview?Qt::DashLine:Qt::SolidLine));
            painter.setBrush(Qt::NoBrush);
            if (primitive.value("kind").toString()=="triangles") {
                painter.setPen(Qt::NoPen);
                painter.setBrush(colour);
                for (qsizetype i=0;i+2<points.size();i+=3)
                    painter.drawPolygon(QPolygonF{points[i],points[i+1],points[i+2]});
            } else painter.drawPolyline(points);
        }
    };
    draw(m_curveRender,false);
    if (!m_curveError.isEmpty()) {
        painter.setPen(QColor("#8c452f"));
        painter.drawText(rect().adjusted(36,36,-36,-36),Qt::TextWordWrap|Qt::AlignTop,
                         "Exact drafting could not be displayed: "+m_curveError);
    }
    if (m_curveTool.isEmpty()) return;
    const auto candidate=curveCandidate(m_pointer);
    if (!candidate.isEmpty()) {
        const auto result=cadcraft::evaluate({candidate},{},.001,false);
        draw(result.value("primitives").toArray(),true);
    }
    painter.setPen(QPen(QColor("#1b6a61"),1.3));
    painter.setBrush(Qt::NoBrush);
    for (const auto &p : m_curvePoints) painter.drawEllipse(fromWorld(p),3,3);
    if (!m_curvePoints.isEmpty()) {
        painter.setPen(QPen(QColor("#1b6a61"),1,Qt::DotLine));
        painter.drawLine(fromWorld(m_curvePoints.last()),fromWorld(m_pointer));
    }
    if (m_curveSnap) {
        const auto at=fromWorld(*m_curveSnap);
        painter.setPen(QPen(QColor("#1b6a61"),1.5));
        painter.drawRect(QRectF(at-QPointF(5,5),QSizeF(10,10)));
        painter.drawText(at+QPointF(9,-9),m_curveSnapName);
    }
}
void Plan::refreshCurves() {
    const auto result=cadcraft::evaluate(m_document.drafting(),{},.001,false);
    m_curveError=result.value("error").toString();
    if (!m_curveError.isEmpty()) emit notice("Exact drafting: "+m_curveError);
    m_curveRender=result.value("primitives").toArray();
    m_curveBounds={};
    bool first=true;
    for (const auto &entry : m_curveRender)
        for (const auto &value : entry.toObject().value("points").toArray()) {
            const auto at=point(value);
            if (first) { m_curveBounds=QRectF(at,QSizeF(0,0));first=false; }
            else m_curveBounds=QRectF(QPointF(std::min(m_curveBounds.left(),at.x()),std::min(m_curveBounds.top(),at.y())),
                                     QPointF(std::max(m_curveBounds.right(),at.x()),std::max(m_curveBounds.bottom(),at.y())));
        }
}
}
