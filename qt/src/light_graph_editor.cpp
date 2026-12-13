#include "light_graph_editor.hpp"
#include "graph_canvas.hpp"
#include "graph_header.hpp"
#include <QTabBar>
#include "object_graph_editor.hpp"
#include <QTabWidget>
#include "document.hpp"
#include "light_graph.hpp"
#include "light_graph_visual.hpp"
#include <QtNodes/AbstractGraphModel>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/GraphicsView>
#include <QtNodes/NodeData>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QtNodes/NodeStyle>
#include <QtNodes/ConnectionStyle>
#include <QtNodes/GraphicsViewStyle>
#include <QtNodes/internal/StyleCollection.hpp>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QPointer>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QStyle>
#include <QResizeEvent>
#include <QWheelEvent>
#include <QVBoxLayout>
#include <functional>
#include <cmath>

namespace kriv {
namespace {
using namespace QtNodes;
using Connections=std::unordered_set<ConnectionId>;
class LightModel final : public AbstractGraphModel {
public:
    QJsonObject graph;
    QHash<NodeId,QString> names;
    QHash<NodeId,QSize> sizes;
    mutable QHash<NodeId,QPointer<QWidget>> controls;
    std::function<void()> parameterEdited;
    QWidget *widget(NodeId n) const {
        if (item(n)["kind"]=="output") return nullptr;
        if (!controls.value(n)) {
            auto *self=const_cast<LightModel *>(this);
            controls[n]=makeLightNodeControls(item(n),self,[self,n](const QString &key,QJsonValue value) {
                self->parameter(n,key,value);if (self->parameterEdited) self->parameterEdited();
            });
        }
        return controls.value(n);
    }
    NodeId counter=0;
    void load(const QJsonObject &next) {
        if (graph==next) return;
        graph=next;names.clear();sizes.clear();counter=0;
        for (const auto &v:graph["nodes"].toArray()) names.insert(counter++,v.toObject()["id"].toString());
        Q_EMIT modelReset();
    }
    NodeId id(const QString &name) const { return names.key(name,InvalidNodeId); }
    QJsonObject item(NodeId id) const {
        for (const auto &v:graph["nodes"].toArray()) if (v.toObject()["id"].toString()==names.value(id)) return v.toObject();
        return {};
    }
    void put(NodeId id,QJsonObject n) {
        auto list=graph["nodes"].toArray();
        for (qsizetype i=0;i<list.size();++i) if (list[i].toObject()["id"].toString()==names.value(id)) {list[i]=n;break;}
        graph["nodes"]=list;
    }
    void parameter(NodeId id,const QString &key,const QJsonValue &value) {
        auto n=item(id);if (n.isEmpty()) return;n[key]=value;put(id,n);updateLightNodeControls(controls.value(id),n);Q_EMIT nodeUpdated(id);
    }
    NodeId newNodeId() override { return counter++; }
    std::unordered_set<NodeId> allNodeIds() const override {
        std::unordered_set<NodeId> result;for (auto it=names.cbegin();it!=names.cend();++it) result.insert(it.key());return result;
    }
    Connections allConnectionIds(NodeId nodeId) const override {
        Connections result;const auto links=graph["links"].toObject();
        for (auto it=links.begin();it!=links.end();++it) {
            ConnectionId c{id(it.value().toString()),0,id(it.key()=="color"?"output":it.key()),it.key()=="color"?1u:0u};
            if (c.inNodeId==nodeId || c.outNodeId==nodeId) result.insert(c);
        }
        return result;
    }
    Connections connections(NodeId n,PortType type,PortIndex p) const override {
        Connections result;for (auto c:allConnectionIds(n))
            if ((type==PortType::In && c.inNodeId==n && c.inPortIndex==p) ||
                (type==PortType::Out && c.outNodeId==n && c.outPortIndex==p)) result.insert(c);
        return result;
    }
    bool connectionExists(ConnectionId c) const override { return allConnectionIds(c.inNodeId).contains(c); }
    QString target(ConnectionId c) const {return c.inNodeId==id("output") && c.inPortIndex==1?"color":names.value(c.inNodeId);}
    bool connectionPossible(ConnectionId c) const override {
        if (!nodeExists(c.inNodeId) || !nodeExists(c.outNodeId) || c.outPortIndex!=0 || c.inPortIndex>=nodeData(c.inNodeId,NodeRole::InPortCount).toUInt()) return false;
        const auto source=item(c.outNodeId)["kind"].toString();
        if ((c.inNodeId==id("output") && c.inPortIndex==1)?source!="temperature":(source!="source" && source!="gain")) return false;
        auto next=graph;auto links=next["links"].toObject();links[target(c)]=names[c.outNodeId];next["links"]=links;
        return validLightGraph(next);
    }
    void addConnection(ConnectionId c) override {
        if (!connectionPossible(c) || connectionExists(c)) return;
        for (auto old:connections(c.inNodeId,PortType::In,c.inPortIndex)) deleteConnection(old);
        auto links=graph["links"].toObject();links[target(c)]=names[c.outNodeId];graph["links"]=links;Q_EMIT connectionCreated(c);
    }
    bool deleteConnection(ConnectionId c) override {
        if (!connectionExists(c)) return false;
        auto links=graph["links"].toObject();links.remove(target(c));graph["links"]=links;Q_EMIT connectionDeleted(c);return true;
    }
    bool nodeExists(NodeId n) const override {return names.contains(n);}
    NodeId addNode(QString kind=QString()) override {
        if (names.size()>=24 || (kind!="source" && kind!="gain" && kind!="temperature")) return InvalidNodeId;
        const auto n=newNodeId();QString key=kind+QString::number(n);while (names.values().contains(key)) key+="_";
        names[n]=key;auto list=graph["nodes"].toArray();list.append(QJsonObject{{"id",key},{"kind",kind},{"gain",1},{"kelvin",4700},{"x",100+int(n%4)*170},{"y",260+int(n/4)*110}});graph["nodes"]=list;Q_EMIT nodeCreated(n);return n;
    }
    bool deleteNode(NodeId n) override {
        if (!nodeExists(n) || names[n]=="output") return false;
        for (auto c:allConnectionIds(n)) deleteConnection(c);
        QJsonArray list;for (const auto &v:graph["nodes"].toArray()) if (v.toObject()["id"].toString()!=names[n]) list.append(v);
        graph["nodes"]=list;names.remove(n);sizes.remove(n);Q_EMIT nodeDeleted(n);return true;
    }
    QVariant nodeData(NodeId n,NodeRole role) const override {
        const auto v=item(n);const auto kind=v["kind"].toString();
        switch (role) {
        case NodeRole::Type:return kind;
        case NodeRole::Position:return QPointF(v["x"].toDouble(),v["y"].toDouble());
        case NodeRole::Size:return sizes.value(n,QSize(150,90));
        case NodeRole::CaptionVisible:return true;
        case NodeRole::InternalData:return QVariant::fromValue(v);
        case NodeRole::Style:return StyleCollection::nodeStyle().toJson().toVariantMap();
        case NodeRole::Caption:
            if (kind=="temperature") return LightGraphEditor::tr("Temperature");
            if (kind=="source") return LightGraphEditor::tr("Source");
            if (kind=="gain") return LightGraphEditor::tr("Multiply");
            return LightGraphEditor::tr("Light output");
        case NodeRole::InPortCount:return uint(kind=="output"?2:kind=="gain"?1:0);
        case NodeRole::OutPortCount:return uint(kind=="output"?0:1);
        case NodeRole::Widget:return QVariant::fromValue(widget(n));
        case NodeRole::LabelVisible:case NodeRole::LabelEditable:return false;
        default:return {};
        }
    }
    bool setNodeData(NodeId n,NodeRole role,QVariant value) override {
        if (!nodeExists(n)) return false;
        if (role==NodeRole::Size) {sizes[n]=value.toSize();return true;}
        if (role!=NodeRole::Position) return false;
        const auto p=value.toPointF();if (!qIsFinite(p.x()) || !qIsFinite(p.y()) || qAbs(p.x())>30000 || qAbs(p.y())>30000) return false;
        auto v=item(n);v["x"]=p.x();v["y"]=p.y();put(n,v);Q_EMIT nodePositionUpdated(n);return true;
    }
    QVariant portData(NodeId n,PortType type,PortIndex index,PortRole role) const override {
        const bool colour=item(n)["kind"]=="temperature" || (names.value(n)=="output" && type==PortType::In && index==1);
        switch (role) {
        case PortRole::DataType:return QVariant::fromValue(NodeDataType{colour?"temperature":"energy",colour?LightGraphEditor::tr("Colour"):LightGraphEditor::tr("Intensity")});
        case PortRole::ConnectionPolicyRole:return QVariant::fromValue(type==PortType::In?ConnectionPolicy::One:ConnectionPolicy::Many);
        case PortRole::CaptionVisible:return true;
        case PortRole::Caption:return colour?LightGraphEditor::tr("Colour"):LightGraphEditor::tr("Intensity");
        default:return {};
        }
    }
    bool setPortData(NodeId,PortType,PortIndex,const QVariant &,PortRole) override {return false;}
    bool loopsEnabled() const override {return false;}
};
void neutralStyle() {
    const QString style=QStringLiteral(R"({"NodeStyle":{"NormalBoundaryColor":"#787878","SelectedBoundaryColor":"#b8c1c5","GradientColor0":"#444444","GradientColor1":"#444444","GradientColor2":"#444444","GradientColor3":"#444444","ShadowEnabled":false,"PaintedShadowEnabled":false,"FontColor":"#eeeeee","FontColorFaded":"#aaaaaa","ConnectionPointColor":"#9b9b9b","FilledConnectionPointColor":"#ccd2d5","Opacity":1.0},"ConnectionStyle":{"ConstructionColor":"#8c8c8c","NormalColor":"#b2b8ba","SelectedColor":"#e0e3e4","SelectedHaloColor":"#828c91","HoveredColor":"#ffffff","LineWidth":2.0,"UseDataDefinedColors":false},"GraphicsViewStyle":{"BackgroundColor":"#2c2c2c","FineGridColor":"#303030","CoarseGridColor":"#383838"}})");
    NodeStyle defaults;
    auto complete=defaults.toJson();
    auto settings=complete["NodeStyle"].toObject();
    const auto overrides=QJsonDocument::fromJson(style.toUtf8()).object()["NodeStyle"].toObject();
    for (auto it=overrides.begin();it!=overrides.end();++it) settings[it.key()]=it.value();
    complete["NodeStyle"]=settings;
    StyleCollection::setNodeStyle(NodeStyle(complete));
    ConnectionStyle::setConnectionStyle(style);GraphicsViewStyle::setStyle(style);
}
}
struct LightGraphEditor::Impl {
    Document &document;
    LightModel model;
    BasicGraphicsScene *scene;
    GraphCanvas *view;
    QComboBox *selected;
    QDoubleSpinBox *gain,*kelvin;
    QTabWidget *domains=nullptr;
    QCheckBox *clamp;
    QLabel *summary;
    bool busy=false;
    Impl(Document &d,LightGraphEditor *owner):document(d) {
        neutralStyle();scene=new BasicGraphicsScene(model,owner);scene->setGroupingEnabled(false);installLightGraphVisuals(*scene);view=new GraphCanvas(scene,d,owner);
        auto *body=new QWidget(owner);auto *layout=new QVBoxLayout(body);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
        auto *toolbar=new QToolBar(body);toolbar->setObjectName("light-graph-toolbar");configureGraphHeader(toolbar);graphContext(toolbar,"lighting",[owner](const QString &key){owner->showDomain(key);});
        auto *undo=d.undo.createUndoAction(toolbar,LightGraphEditor::tr("Undo"));undo->setObjectName("light-graph-undo");toolbar->addAction(undo);
        auto *redo=d.undo.createRedoAction(toolbar,LightGraphEditor::tr("Redo"));redo->setObjectName("light-graph-redo");toolbar->addAction(redo);
        undo->setIcon(outlineIcon("arrow-back-up"));
        redo->setIcon(outlineIcon("arrow-forward-up"));
        for (auto *a:{undo,redo}) qobject_cast<QToolButton *>(toolbar->widgetForAction(a))->setToolButtonStyle(Qt::ToolButtonIconOnly);
        toolbar->addSeparator();
        auto *addMenu=new QMenu(LightGraphEditor::tr("Add"),toolbar);auto *addButton=new QToolButton(toolbar);addButton->setObjectName("light-graph-add-menu");addButton->setText(LightGraphEditor::tr("Add"));addButton->setIcon(outlineIcon("cube-plus"));addButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);addButton->setMenu(addMenu);addButton->setPopupMode(QToolButton::InstantPopup);toolbar->addWidget(addButton);
        for (const QString &kind:{QString("source"),QString("gain"),QString("temperature")}) {
            auto *a=addMenu->addAction(kind=="source"?LightGraphEditor::tr("Add source"):kind=="gain"?LightGraphEditor::tr("Add gain"):LightGraphEditor::tr("Add temperature"));
            a->setObjectName("light-graph-add-"+kind);
            QObject::connect(a,&QAction::triggered,owner,[this,kind] {
                const auto id=model.addNode(kind);
                if (id==InvalidNodeId) return;
                const auto key=model.names.value(id);
                model.setNodeData(id,NodeRole::Position,view->mapToScene(view->viewport()->rect().center())-QPointF(80,30));
                commit();selected->setCurrentIndex(selected->findData(key));
            });
        }
        auto *del=toolbar->addAction(LightGraphEditor::tr("Delete node"));del->setObjectName("light-graph-delete");QObject::connect(del,&QAction::triggered,owner,[this]{remove();});
        auto *frame=toolbar->addAction(LightGraphEditor::tr("Frame graph"));frame->setObjectName("light-graph-frame");graphIconAction(toolbar,del,QStyle::SP_TrashIcon);graphIconAction(toolbar,frame,QStyle::SP_TitleBarMaxButton);QObject::connect(frame,&QAction::triggered,owner,&LightGraphEditor::frameGraph);
        view->addGridControl(toolbar);
        layout->addWidget(toolbar);auto *row=new QHBoxLayout;row->addWidget(view,1);
        auto *inspector=new QWidget(body);inspector->setMinimumWidth(270);inspector->setMaximumWidth(285);auto *form=new QFormLayout(inspector);
        selected=new QComboBox(inspector);selected->setObjectName("light-graph-node");form->addRow(LightGraphEditor::tr("Node"),selected);
        gain=new QDoubleSpinBox(inspector);gain->setObjectName("light-graph-gain");gain->setRange(0,8);gain->setDecimals(3);gain->setSingleStep(.1);gain->setKeyboardTracking(false);form->addRow(LightGraphEditor::tr("Intensity"),gain);
        kelvin=new QDoubleSpinBox(inspector);kelvin->setObjectName("light-graph-kelvin");kelvin->setRange(1800,10000);kelvin->setDecimals(0);kelvin->setSingleStep(100);kelvin->setSuffix(" K");kelvin->setKeyboardTracking(false);form->addRow(LightGraphEditor::tr("Temperature"),kelvin);
        clamp=new QCheckBox(LightGraphEditor::tr("Clamp to 1"),inspector);clamp->setObjectName("light-graph-clamp");form->addRow(clamp);
        summary=new QLabel(inspector);summary->setWordWrap(true);summary->setObjectName("light-graph-result");form->addRow(summary);
        auto *help=new QLabel(LightGraphEditor::tr("Drag titles or matching sockets.\nChanges use document Undo."),inspector);help->setWordWrap(true);form->addRow(help);
        row->addWidget(inspector);inspector->hide();
        auto *inspect=toolbar->addAction(LightGraphEditor::tr("Inspector"));inspect->setObjectName("light-graph-inspector");inspect->setCheckable(true);
        QObject::connect(inspect,&QAction::toggled,inspector,&QWidget::setVisible);
        layout->addLayout(row,1);
        domains=new QTabWidget(owner);domains->setObjectName("node-domains");domains->tabBar()->hide();domains->setDocumentMode(true);domains->setStyleSheet("QTabWidget::pane {border:0;}");domains->addTab(body,LightGraphEditor::tr("Lighting"));
        auto *materialPane=new ObjectGraphPane(d,"material",domains);domains->addTab(materialPane,LightGraphEditor::tr("Material"));
        QObject::connect(materialPane,&ObjectGraphPane::domainRequested,owner,&LightGraphEditor::showDomain);
        auto *geometryPane=new ObjectGraphPane(d,"geometry",domains);domains->addTab(geometryPane,LightGraphEditor::tr("Geometry"));
        QObject::connect(geometryPane,&ObjectGraphPane::domainRequested,owner,&LightGraphEditor::showDomain);
        QObject::connect(geometryPane,&ObjectGraphPane::frameObjectRequested,owner,&LightGraphEditor::frameObjectRequested);
        owner->setWidget(domains);
        QObject::connect(domains,&QTabWidget::currentChanged,owner,[owner](int index){for(auto *context:owner->findChildren<QComboBox *>("graph-context")){const QSignalBlocker block(context);context->setCurrentIndex(index);}QTimer::singleShot(0,owner,&LightGraphEditor::frameGraph);});
        QObject::connect(selected,&QComboBox::currentIndexChanged,owner,[this] {
            properties();
            if (auto *node=scene->nodeGraphicsObject(chosen());node && !node->isSelected()) {
                const QSignalBlocker block(scene);scene->clearSelection();node->setSelected(true);
            }
        });
        QObject::connect(gain,&QDoubleSpinBox::valueChanged,owner,[this](double v){parameter("gain",v);});
        QObject::connect(kelvin,&QDoubleSpinBox::valueChanged,owner,[this](double v){parameter("kelvin",v);});
        QObject::connect(clamp,&QCheckBox::toggled,owner,[this](bool v){parameter("clamp",v);});
        QObject::connect(scene,&QGraphicsScene::selectionChanged,owner,[this] {
            const auto nodes=scene->selectedNodes();if (nodes.empty()) return;
            selected->setCurrentIndex(selected->findData(model.names.value(nodes.front()->nodeId())));
        });
        QObject::connect(&d,&Document::changed,owner,[this]{sync();});
        model.parameterEdited=[this]{commit();};
        view->contextRequested=[this,addMenu,frame,del](QPoint point){QMenu popup(view);popup.addMenu(addMenu);popup.addSeparator();popup.addAction(frame);popup.addAction(del);popup.exec(point);};
        view->fold=[this](NodeId id){model.parameter(id,"collapsed",!model.item(id)["collapsed"].toBool());};
        view->commit=[this]{commit();};view->remove=[this]{remove();};sync();
    }
    ~Impl() {delete view;delete scene;}
    NodeId chosen() const {return model.id(selected->currentData().toString());}
    void properties() {
        const auto n=model.item(chosen());const auto kind=n["kind"].toString();
        const QSignalBlocker a(gain),b(kelvin),c(clamp);
        gain->setValue(n["gain"].toDouble(1));gain->setEnabled(kind=="source" || kind=="gain" || (kind=="output" && !model.graph["links"].toObject().contains("output")));
        kelvin->setValue(n["kelvin"].toDouble(4700));kelvin->setEnabled(kind=="temperature");clamp->setChecked(n["clamp"].toBool());clamp->setEnabled(kind=="gain");
        const auto light=evaluateLightGraph({{"lightGraph",model.graph}});
        summary->setText(LightGraphEditor::tr("Output intensity: %1\nTemperature: %2 K").arg(light.gain,0,'f',3).arg(light.kelvin,0,'f',0));
    }
    void sync() {
        if (busy) return;
        auto graph=document.room()["lightGraph"].toObject();if (!validLightGraph(graph)) graph=defaultLightGraph();
        const QString current=selected->currentData().toString();model.load(graph);const QSignalBlocker blocker(selected);selected->clear();
        for (const auto &v:graph["nodes"].toArray()) {const auto n=v.toObject();selected->addItem(n["id"].toString(),n["id"].toString());}
        selected->setCurrentIndex(qMax(0,selected->findData(current)));properties();
    }
    void commit() {
        if (busy || !validLightGraph(model.graph)) return;
        auto previous=document.room()["lightGraph"].toObject();
        if (!validLightGraph(previous)) previous=defaultLightGraph();
        busy=true;if (previous!=model.graph) document.setLightGraph(model.graph);busy=false;
        scene->undoStack().clear();sync();
    }
    void parameter(const QString &key,QJsonValue value) {model.parameter(chosen(),key,value);commit();}
    void remove() {
        const auto nodes=scene->selectedNodes();QVector<NodeId> ids;for (auto *n:nodes) ids.append(n->nodeId());
        QVector<ConnectionId> cables;
        for (auto *item:scene->selectedItems()) if (auto *c=qgraphicsitem_cast<ConnectionGraphicsObject *>(item)) cables.append(c->connectionId());
        for (auto c:cables) model.deleteConnection(c);
        if (ids.isEmpty() && cables.isEmpty()) return;
        for (auto n:ids) model.deleteNode(n);
        commit();
    }
};
LightGraphEditor::LightGraphEditor(Document &document,QWidget *parent):QDockWidget(tr("Node editor"),parent),m(std::make_unique<Impl>(document,this)) {
    auto *hiddenTitle=new QWidget(this);hiddenTitle->setFixedHeight(0);setTitleBarWidget(hiddenTitle);
    setObjectName("native-light-graph");setAllowedAreas(Qt::BottomDockWidgetArea|Qt::RightDockWidgetArea);setMinimumHeight(260);
    QTimer::singleShot(0,this,&LightGraphEditor::frameGraph);
}
LightGraphEditor::~LightGraphEditor()=default;
void LightGraphEditor::showDomain(const QString &domain){m->domains->setCurrentIndex(domain=="material"?1:domain=="geometry"?2:0);frameGraph();}
void LightGraphEditor::frameGraph() {if(m->domains->currentIndex()==0){m->view->autoFrame=true;m->view->frame();}else if(auto *pane=qobject_cast<ObjectGraphPane *>(m->domains->currentWidget()))pane->frameGraph();}
}
