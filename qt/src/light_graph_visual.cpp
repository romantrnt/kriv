#include "light_graph_visual.hpp"
#include "light_graph_editor.hpp"
#include "object_graph.hpp"
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>
#include <QImageReader>
#include <QtNodes/NodeData>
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
QColor socketColour(const QString &type) {
    if(type=="colour" || type=="temperature")return QColor("#e5ce57");
    if(type=="texture")return QColor("#d89452");
    if(type=="geometry")return QColor("#47ae9a");
    if(type=="surface")return QColor("#83c075");
    if(type=="vector")return QColor("#9893d4");
    return QColor("#b9b9b9");
}
QString portType(const AbstractGraphModel &m,NodeId id,PortType type,PortIndex index) {return m.portData(id,type,index,PortRole::DataType).value<NodeDataType>().id;}
int widgetTop(const AbstractGraphModel &m,NodeId id) {const auto spec=objectNodeSpec(item(m,id)["kind"].toString());return header+24*std::max(spec.inputs.size(),spec.outputs.size())+8;}
QColor headerColour(const QString &kind) {
    if(kind=="scene" || kind=="surface")return QColor("#512c34");
    if(kind=="cube" || kind=="transform")return QColor("#285e53");
    if(kind=="pbr")return QColor("#315844");
    if(kind=="vector")return QColor("#53527a");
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
        const auto spec=objectNodeSpec(kind);
        if(!spec.title.isEmpty()) {const int rows=spec.fields.size();const int extra=kind=="rgb"?30:kind=="image"?36:0;storeSize(id,collapsed?QSize(190,28):QSize(kind=="transform" || kind=="pbr" || kind=="image"?260:220,widgetTop(_graphModel,id)+std::max(0,rows)*28+extra+10));return;}
        storeSize(id,collapsed?QSize(190,kind=="output"?40:28):QSize(width,kind=="gain"?150:kind=="output"?88:98));
    }
    QPointF portPosition(NodeId id,PortType type,PortIndex index) const override {
        const auto n=item(_graphModel,id);const auto s=size(id);double y=header+16;
        if (n["collapsed"].toBool()) {
            const auto count=_graphModel.nodeData(id,type==PortType::In?NodeRole::InPortCount:NodeRole::OutPortCount).toUInt();
            y=s.height()*double(index+1)/double(count+1);
        } else if(!objectNodeSpec(n["kind"].toString()).title.isEmpty())y+=24*index;
        else if (type==PortType::In) y+=n["kind"]=="gain"?28:24*index;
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
    QPointF widgetPosition(NodeId id) const override {if(!objectNodeSpec(item(_graphModel,id)["kind"].toString()).title.isEmpty())return {10,double(widgetTop(_graphModel,id))};return {10,item(_graphModel,id)["kind"]=="gain"?86.0:58.0};}
    QRect resizeHandleRect(NodeId) const override {return {};}
    int getPortSpacing() override {return 24;}
};
class LightPainter final : public AbstractNodePainter {
public:
    void paint(QPainter *p,NodeGraphicsObject &node) const override {
        auto &model=node.graphModel();const auto id=node.nodeId();const auto n=item(model,id);
        const bool collapsed=n["collapsed"].toBool();const auto s=node.nodeScene()->nodeGeometry().size(id);
        const QRectF rect(0,0,s.width(),s.height());QPainterPath shape;shape.addRoundedRect(rect,4,4);
        p->setRenderHint(QPainter::Antialiasing);p->fillPath(shape,QColor("#303030"));
        p->save();p->setClipPath(shape);p->fillRect(QRectF(0,0,s.width(),collapsed?s.height():header),headerColour(n["kind"].toString()));p->restore();
        p->setBrush(Qt::NoBrush);p->setPen(QPen(node.isSelected()?QColor("#ffb15a"):QColor("#1b1b1b"),node.isSelected()?2.2:1.0));p->drawPath(shape);
        const double middle=collapsed?s.height()/2.0:header/2.0;
        QPolygonF arrow=collapsed?QPolygonF{{10,middle-4},{16,middle},{10,middle+4}}:QPolygonF{{8,middle-3},{16,middle-3},{12,middle+3}};
        p->setBrush(QColor("#e7e7e7"));p->setPen(Qt::NoPen);p->drawPolygon(arrow);
        auto title=p->font();title.setWeight(QFont::DemiBold);p->setFont(title);p->setPen(QColor("#eeeeee"));
        p->drawText(QRectF(25,0,s.width()-35,collapsed?s.height():header),Qt::AlignVCenter|Qt::AlignLeft,model.nodeData(id,NodeRole::Caption).toString());
        title.setWeight(QFont::Normal);p->setFont(title);
        for (auto type:{PortType::In,PortType::Out}) {
            const auto count=model.nodeData(id,type==PortType::In?NodeRole::InPortCount:NodeRole::OutPortCount).toUInt();
            for (PortIndex i=0;i<count;++i) {
                const auto pos=node.nodeScene()->nodeGeometry().portPosition(id,type,i);const auto colour=portType(model,id,type,i);
                p->setPen(QPen(QColor("#161616"),1.2));p->setBrush(socketColour(colour));p->drawEllipse(pos,4.9,4.9);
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
        const auto colour=m.nodeExists(id.outNodeId)?portType(m,id.outNodeId,PortType::Out,id.outPortIndex):m.nodeExists(id.inNodeId)?portType(m,id.inNodeId,PortType::In,id.inPortIndex):QString("scalar");
        p->setRenderHint(QPainter::Antialiasing);p->setBrush(Qt::NoBrush);
        if (c.isSelected()) {p->setPen(QPen(QColor("#e3e3e3"),4.5,Qt::SolidLine,Qt::RoundCap));p->drawPath(curve(c));}
        p->setPen(QPen(socketColour(colour),2.2,Qt::SolidLine,Qt::RoundCap));p->drawPath(curve(c));
    }
    QPainterPath getPainterStroke(const ConnectionGraphicsObject &c) const override {QPainterPathStroker stroke;stroke.setWidth(10);return stroke.createStroke(curve(c));}
};
}
QWidget *makeLightNodeControls(const QJsonObject &node,QObject *context,std::function<void(const QString &,QJsonValue)> changed) {
    auto *widget=new QWidget;widget->setObjectName("light-node-values");
    widget->setStyleSheet("QWidget {background:transparent;color:#dddddd;font-size:12px;} QDoubleSpinBox {background:#535353;border:1px solid #292929;border-radius:4px;padding:1px 5px;} QDoubleSpinBox:focus {border-color:#b7b7b7;} QLabel {border:0;} QCheckBox {spacing:5px;} QCheckBox::indicator {width:12px;height:12px;border:1px solid #777777;border-radius:2px;background:#3e3e3e;} QCheckBox::indicator:checked {background:#535353;border-color:#777777;image:url(:/assets/check-small.svg);} QCheckBox::indicator:hover {border-color:#b7b7b7;}");
    const auto kind=node["kind"].toString();const auto spec=objectNodeSpec(kind);
    if(!spec.title.isEmpty()) {
        widget->setFixedSize(kind=="transform" || kind=="pbr" || kind=="image"?240:200,spec.fields.size()*28+(kind=="rgb"?30:kind=="image"?36:0));
        auto *form=new QFormLayout(widget);form->setContentsMargins(0,0,0,0);form->setSpacing(4);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for(const auto &field:spec.fields) {
            auto *spin=new QDoubleSpinBox(widget);spin->setObjectName("node-field-"+field.key);spin->setRange(field.minimum,field.maximum);spin->setDecimals(3);spin->setSingleStep(.1);spin->setKeyboardTracking(false);spin->setButtonSymbols(QAbstractSpinBox::NoButtons);spin->setFixedHeight(24);spin->setValue(node[field.key].toDouble(field.value));
            form->addRow(field.label,spin);QObject::connect(spin,&QDoubleSpinBox::valueChanged,context,[changed,key=field.key](double v){changed(key,v);});
        }
        if(kind=="rgb") {auto *colour=new QLineEdit(node["colour"].toString(),widget);colour->setObjectName("node-field-colour");form->addRow("sRGB",colour);QObject::connect(colour,&QLineEdit::editingFinished,context,[changed,colour]{changed("colour",colour->text());});}
        if(kind=="image") {
            auto *button=new QPushButton(node["filename"].toString(QCoreApplication::translate("kriv::ObjectNodes","Open image…")),widget);button->setObjectName("node-field-image");form->addRow(button);
            QObject::connect(button,&QPushButton::clicked,context,[widget,changed] {
                QFileDialog dialog(widget,QCoreApplication::translate("kriv::ObjectNodes","Open base-colour image"));dialog.setOption(QFileDialog::DontUseNativeDialog);dialog.setFileMode(QFileDialog::ExistingFile);dialog.setNameFilter("PNG / JPEG (*.png *.jpg *.jpeg)");
                if(dialog.exec()!=QDialog::Accepted)return;
                QFile file(dialog.selectedFiles().first());if(!file.open(QIODevice::ReadOnly) || file.size()>6*1024*1024){QMessageBox::warning(widget,"Image","Use a PNG/JPEG up to 6 MiB.");return;}
                const auto bytes=file.readAll();const auto format=QImageReader::imageFormat(file.fileName());
                changed("imageData",QJsonObject{{"image",QString::fromLatin1(bytes.toBase64())},{"mime",format=="png"?"image/png":"image/jpeg"},{"filename",QFileInfo(file).fileName()}});
            });
        }
        QTimer::singleShot(0,widget,[widget,collapsed=node["collapsed"].toBool()]{widget->setVisible(!collapsed);});return widget;
    }
    widget->setFixedSize(200,kind=="gain"?56:28);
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
    const auto spec=objectNodeSpec(node["kind"].toString());
    for(const auto &f:spec.fields)if(auto *spin=widget->findChild<QDoubleSpinBox *>("node-field-"+f.key)){const QSignalBlocker block(spin);spin->setValue(node[f.key].toDouble(f.value));}
    if(auto *edit=widget->findChild<QLineEdit *>("node-field-colour")){const QSignalBlocker block(edit);edit->setText(node["colour"].toString());}
    if(auto *button=widget->findChild<QPushButton *>("node-field-image"))button->setText(node["filename"].toString(QCoreApplication::translate("kriv::ObjectNodes","Open image…")));
    for (const auto &key:{QString("gain"),QString("kelvin")}) if (auto *spin=widget->findChild<QDoubleSpinBox *>(key=="kelvin"?"node-inline-kelvin":"node-inline-gain")) {const QSignalBlocker block(spin);spin->setValue(node[key].toDouble(key=="kelvin"?4700:1));}
    if (auto *clamp=widget->findChild<QCheckBox *>("node-inline-clamp")) {const QSignalBlocker block(clamp);clamp->setChecked(node["clamp"].toBool());}
    if (widget->graphicsProxyWidget()) widget->setVisible(!node["collapsed"].toBool());
}
void installLightGraphVisuals(QtNodes::BasicGraphicsScene &scene) {
    scene.setNodeGeometry(std::make_unique<LightGeometry>(scene.graphModel()));
    scene.setNodePainter(std::make_unique<LightPainter>());scene.setConnectionPainter(std::make_unique<LightConnections>());
}
}
