#include "light_graph_visual.hpp"
#include "light_graph_editor.hpp"
#include <QtNodes/AbstractGraphModel>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/internal/AbstractNodeGeometry.hpp>
#include <QtNodes/internal/AbstractNodePainter.hpp>
#include <QtNodes/internal/AbstractConnectionPainter.hpp>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QSignalBlocker>
#include <QTimer>
#include <QWidget>
#include <cmath>

namespace kriv {
namespace {
using namespace QtNodes;
constexpr int width=220,header=28;
QJsonObject item(const AbstractGraphModel &model,NodeId id) {
    return model.nodeData(id,NodeRole::InternalData).value<QJsonObject>();
}
QColor socketColour(bool colour) {return colour?QColor("#e5ce57"):QColor("#b9b9b9");}
bool colourPort(const AbstractGraphModel &model,NodeId id,PortType type,PortIndex index) {
    return item(model,id)["kind"]=="temperature" || (item(model,id)["kind"]=="output" && type==PortType::In && index==1);
}
QColor headerColour(const QString &kind) {
    if (kind=="output") return QColor("#512c34");
    if (kind=="gain" || kind=="temperature") return QColor("#285f78");
    return QColor("#793247");
}
class LightGeometry final : public AbstractNodeGeometry {
public:
    explicit LightGeometry(AbstractGraphModel &model):AbstractNodeGeometry(model) {}
    QSize size(NodeId id) const override {return _graphModel.nodeData(id,NodeRole::Size).toSize();}
    QRectF boundingRect(NodeId id) const override {return QRectF(QPointF(0,0),size(id)).adjusted(-5,-2,5,2);}
    void recomputeSize(NodeId id) const override {
        const auto n=item(_graphModel,id);const auto kind=n["kind"].toString();
        const bool collapsed=n["collapsed"].toBool();
        storeSize(id,collapsed?QSize(190,kind=="output"?40:28):QSize(width,kind=="gain"?150:kind=="output"?88:98));
    }
    QPointF portPosition(NodeId id,PortType type,PortIndex index) const override {
        const auto n=item(_graphModel,id);const auto s=size(id);double y=header+16;
        if (n["collapsed"].toBool()) {
            const auto count=_graphModel.nodeData(id,type==PortType::In?NodeRole::InPortCount:NodeRole::OutPortCount).toUInt();
            y=s.height()*double(index+1)/double(count+1);
        } else if (type==PortType::In) y+=n["kind"]=="gain"?28:24*index;
        return {type==PortType::In?0.0:double(s.width()),y};
    }
    PortIndex checkPortHit(NodeId id,PortType type,QPointF point) const override {
        const auto count=_graphModel.nodeData(id,type==PortType::In?NodeRole::InPortCount:NodeRole::OutPortCount).toUInt();
        double nearest=11;PortIndex result=InvalidPortIndex;
        for (PortIndex i=0;i<count;++i) {const auto d=QLineF(point,portPosition(id,type,i)).length();if (d<nearest) {nearest=d;result=i;}}
        return result;
    }
    QPointF portTextPosition(NodeId id,PortType type,PortIndex index) const override {
        const auto p=portPosition(id,type,index);return {type==PortType::In?12.0:double(size(id).width()-12),p.y()+4};
    }
    QPointF captionPosition(NodeId) const override {return {27,19};}
    QRectF captionRect(NodeId id) const override {return QFontMetrics(QApplication::font()).boundingRect(_graphModel.nodeData(id,NodeRole::Caption).toString());}
    QPointF labelPosition(NodeId) const override {return {};}
    QRectF labelRect(NodeId) const override {return {};}
    QPointF widgetPosition(NodeId id) const override {return {10,item(_graphModel,id)["kind"]=="gain"?86.0:58.0};}
    QRect resizeHandleRect(NodeId) const override {return {};}
    int getPortSpacing() override {return 24;}
};
class LightPainter final : public AbstractNodePainter {
public:
    void paint(QPainter *p,NodeGraphicsObject &node) const override {
        auto &model=node.graphModel();const auto id=node.nodeId();const auto n=item(model,id);
        const bool collapsed=n["collapsed"].toBool();const auto s=node.nodeScene()->nodeGeometry().size(id);
        const QRectF rect(0,0,s.width(),s.height());QPainterPath shape;shape.addRoundedRect(rect,5,5);
        p->setRenderHint(QPainter::Antialiasing);p->fillPath(shape,QColor("#303030"));
        p->save();p->setClipPath(shape);p->fillRect(QRectF(0,0,s.width(),collapsed?s.height():header),headerColour(n["kind"].toString()));p->restore();
        p->setBrush(Qt::NoBrush);p->setPen(QPen(node.isSelected()?QColor("#e2e2e2"):QColor("#1b1b1b"),node.isSelected()?1.6:1.0));p->drawPath(shape);
        const double middle=collapsed?s.height()/2.0:header/2.0;
        QPolygonF arrow=collapsed?QPolygonF{{10,middle-4},{16,middle},{10,middle+4}}:QPolygonF{{8,middle-3},{16,middle-3},{12,middle+3}};
        p->setBrush(QColor("#e7e7e7"));p->setPen(Qt::NoPen);p->drawPolygon(arrow);
        auto title=p->font();title.setWeight(QFont::DemiBold);p->setFont(title);p->setPen(QColor("#eeeeee"));
        p->drawText(QRectF(25,0,s.width()-35,collapsed?s.height():header),Qt::AlignVCenter|Qt::AlignLeft,model.nodeData(id,NodeRole::Caption).toString());
        title.setWeight(QFont::Normal);p->setFont(title);
        for (auto type:{PortType::In,PortType::Out}) {
            const auto count=model.nodeData(id,type==PortType::In?NodeRole::InPortCount:NodeRole::OutPortCount).toUInt();
            for (PortIndex i=0;i<count;++i) {
                const auto pos=node.nodeScene()->nodeGeometry().portPosition(id,type,i);const bool colour=colourPort(model,id,type,i);
                p->setPen(QPen(QColor("#161616"),1.2));p->setBrush(socketColour(colour));p->drawEllipse(pos,4.7,4.7);
                if (!collapsed) {
                    p->setPen(QColor("#dedede"));const auto text=model.portData(id,type,i,PortRole::Caption).toString();
                    p->drawText(QRectF(12,pos.y()-10,s.width()-24,20),Qt::AlignVCenter|(type==PortType::In?Qt::AlignLeft:Qt::AlignRight),text);
                }
            }
        }
    }
};
class LightConnections final : public AbstractConnectionPainter {
    QPainterPath curve(const ConnectionGraphicsObject &c) const {
        const auto controls=c.pointsC1C2();QPainterPath path(c.out());path.cubicTo(controls.first,controls.second,c.in());return path;
    }
public:
    void paint(QPainter *p,const ConnectionGraphicsObject &c) const override {
        const auto id=c.connectionId();const auto &m=c.graphModel();
        const bool colour=(m.nodeExists(id.outNodeId) && item(m,id.outNodeId)["kind"]=="temperature") ||
                          (m.nodeExists(id.inNodeId) && item(m,id.inNodeId)["kind"]=="output" && id.inPortIndex==1);
        p->setRenderHint(QPainter::Antialiasing);p->setBrush(Qt::NoBrush);
        if (c.isSelected()) {p->setPen(QPen(QColor("#e3e3e3"),4.5,Qt::SolidLine,Qt::RoundCap));p->drawPath(curve(c));}
        p->setPen(QPen(socketColour(colour),2.2,Qt::SolidLine,Qt::RoundCap));p->drawPath(curve(c));
    }
    QPainterPath getPainterStroke(const ConnectionGraphicsObject &c) const override {QPainterPathStroker stroke;stroke.setWidth(10);return stroke.createStroke(curve(c));}
};
}
QWidget *makeLightNodeControls(const QJsonObject &node,QObject *context,std::function<void(const QString &,QJsonValue)> changed) {
    auto *widget=new QWidget;widget->setObjectName("light-node-values");
    widget->setStyleSheet("QWidget {background:transparent;color:#dddddd;font-size:12px;} QDoubleSpinBox {background:#535353;border:1px solid #292929;border-radius:3px;padding:1px 5px;} QDoubleSpinBox:focus {border-color:#b7b7b7;} QLabel {border:0;} QCheckBox {spacing:5px;} QCheckBox::indicator {width:12px;height:12px;border:1px solid #777777;border-radius:2px;background:#3e3e3e;} QCheckBox::indicator:checked {background:#cccccc;border-color:#eeeeee;}");
    const auto kind=node["kind"].toString();widget->setFixedSize(200,kind=="gain"?56:28);
    auto *form=new QFormLayout(widget);form->setContentsMargins(0,0,0,0);form->setHorizontalSpacing(6);form->setVerticalSpacing(4);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto *spin=new QDoubleSpinBox(widget);const bool temperature=kind=="temperature";const QString key=temperature?"kelvin":"gain";
    spin->setObjectName(temperature?"node-inline-kelvin":"node-inline-gain");spin->setRange(temperature?1800:0,temperature?10000:8);spin->setDecimals(temperature?0:3);spin->setSingleStep(temperature?100:.1);spin->setKeyboardTracking(false);spin->setButtonSymbols(QAbstractSpinBox::NoButtons);spin->setFixedHeight(24);if (temperature) spin->setSuffix(" K");
    spin->setValue(node[key].toDouble(temperature?4700:1));form->addRow(temperature?LightGraphEditor::tr("Kelvin"):kind=="gain"?LightGraphEditor::tr("Factor"):LightGraphEditor::tr("Value"),spin);
    QObject::connect(spin,&QDoubleSpinBox::valueChanged,context,[changed,key](double value){changed(key,value);});
    if (kind=="gain") {auto *clamp=new QCheckBox(LightGraphEditor::tr("Clamp"),widget);clamp->setObjectName("node-inline-clamp");clamp->setChecked(node["clamp"].toBool());form->addRow(clamp);QObject::connect(clamp,&QCheckBox::toggled,context,[changed](bool value){changed("clamp",value);});}
    QTimer::singleShot(0,widget,[widget,collapsed=node["collapsed"].toBool()]{widget->setVisible(!collapsed);});return widget;
}
void updateLightNodeControls(QWidget *widget,const QJsonObject &node) {
    if (!widget) return;
    for (const auto &key:{QString("gain"),QString("kelvin")}) if (auto *spin=widget->findChild<QDoubleSpinBox *>(key=="kelvin"?"node-inline-kelvin":"node-inline-gain")) {const QSignalBlocker block(spin);spin->setValue(node[key].toDouble(key=="kelvin"?4700:1));}
    if (auto *clamp=widget->findChild<QCheckBox *>("node-inline-clamp")) {const QSignalBlocker block(clamp);clamp->setChecked(node["clamp"].toBool());}
    if (widget->graphicsProxyWidget()) widget->setVisible(!node["collapsed"].toBool());
}
void installLightGraphVisuals(QtNodes::BasicGraphicsScene &scene) {
    scene.setNodeGeometry(std::make_unique<LightGeometry>(scene.graphModel()));
    scene.setNodePainter(std::make_unique<LightPainter>());scene.setConnectionPainter(std::make_unique<LightConnections>());
}
}
