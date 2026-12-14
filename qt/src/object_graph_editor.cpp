#include <QSet>
#include "object_graph_editor.hpp"
#include "object_graph.hpp"
#include "document.hpp"
#include "graph_canvas.hpp"
#include "graph_header.hpp"
#include "light_graph_visual.hpp"
#include <QtNodes/AbstractGraphModel>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/NodeData>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/StyleCollection.hpp>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
namespace kriv {
namespace {
using namespace QtNodes;
using Connections=std::unordered_set<ConnectionId>;
class ObjectModel final:public AbstractGraphModel {
public:
 QJsonObject graph;QString domain;QHash<NodeId,QString> names;QHash<NodeId,QSize> sizes;mutable QHash<NodeId,QPointer<QWidget>> controls;NodeId counter=0;std::function<void()> edited;
 explicit ObjectModel(QString d):domain(d){}
 NodeId id(QString name) const{return names.key(name,InvalidNodeId);}
 QJsonObject item(NodeId id) const {for(auto v:graph["nodes"].toArray())if(v.toObject()["id"]==names.value(id))return v.toObject();return {};}
 void load(const QJsonObject &next){if(graph==next)return;graph=next;names.clear();sizes.clear();counter=0;for(auto v:graph["nodes"].toArray())names[counter++]=v.toObject()["id"].toString();Q_EMIT modelReset();}
 void put(NodeId id,QJsonObject n){auto ns=graph["nodes"].toArray();for(qsizetype i=0;i<ns.size();++i)if(ns[i].toObject()["id"]==names[id]){ns[i]=n;break;}graph["nodes"]=ns;}
 void parameter(NodeId id,QString key,QJsonValue value){auto n=item(id);if(n.isEmpty())return;if(key=="imageData"){auto image=value.toObject();for(auto it=image.begin();it!=image.end();++it)n[it.key()]=it.value();}else n[key]=value;put(id,n);updateLightNodeControls(controls.value(id),n);Q_EMIT nodeUpdated(id);}
 NodeId newNodeId() override{return counter++;}
 std::unordered_set<NodeId> allNodeIds() const override{std::unordered_set<NodeId> r;for(auto it=names.begin();it!=names.end();++it)r.insert(it.key());return r;}
 ConnectionId connection(QJsonObject l) const{return {id(l["out"].toString()),unsigned(l["outPort"].toInt()),id(l["in"].toString()),unsigned(l["inPort"].toInt())};}
 Connections allConnectionIds(NodeId n) const override{Connections r;for(auto v:graph["links"].toArray()){auto c=connection(v.toObject());if(c.inNodeId==n || c.outNodeId==n)r.insert(c);}return r;}
 Connections connections(NodeId n,PortType type,PortIndex p) const override {Connections r;for(auto c:allConnectionIds(n))if((type==PortType::In && c.inNodeId==n && c.inPortIndex==p)||(type==PortType::Out && c.outNodeId==n && c.outPortIndex==p))r.insert(c);return r;}
 bool connectionExists(ConnectionId c) const override{return allConnectionIds(c.inNodeId).contains(c);}
 QJsonObject withConnection(ConnectionId c) const {auto next=graph;QJsonArray links;for(auto v:graph["links"].toArray()){auto old=connection(v.toObject());if(old.inNodeId!=c.inNodeId || old.inPortIndex!=c.inPortIndex)links.append(v);}links.append(QJsonObject{{"out",names.value(c.outNodeId)},{"outPort",int(c.outPortIndex)},{"in",names.value(c.inNodeId)},{"inPort",int(c.inPortIndex)}});next["links"]=links;return next;}
 bool connectionPossible(ConnectionId c) const override {return nodeExists(c.outNodeId) && nodeExists(c.inNodeId) && validateObjectGraph(withConnection(c),domain);}
 void addConnection(ConnectionId c) override {if(connectionExists(c)||!connectionPossible(c))return;for(auto old:connections(c.inNodeId,PortType::In,c.inPortIndex))deleteConnection(old);graph=withConnection(c);Q_EMIT connectionCreated(c);}
 bool deleteConnection(ConnectionId c) override {if(!connectionExists(c))return false;QJsonArray links;for(auto v:graph["links"].toArray())if(connection(v.toObject())!=c)links.append(v);graph["links"]=links;Q_EMIT connectionDeleted(c);return true;}
 bool nodeExists(NodeId n) const override{return names.contains(n);}
 NodeId addNode(QString kind={}) override {if(graph.isEmpty() || names.size()>=24)return InvalidNodeId;const auto spec=objectNodeSpec(kind);if(spec.title.isEmpty() || kind=="scene" || kind=="surface")return InvalidNodeId;auto next=graph;auto ns=graph["nodes"].toArray();auto n=newNodeId();QString key=kind+QString::number(n);while(names.values().contains(key))key+="_";QJsonObject obj{{"id",key},{"kind",kind},{"x",120},{"y",240}};for(auto f:spec.fields)obj[f.key]=f.value;if(kind=="rgb")obj["colour"]="#ffffff";ns.append(obj);next["nodes"]=ns;if(!validateObjectGraph(next,domain))return InvalidNodeId;graph=next;names[n]=key;Q_EMIT nodeCreated(n);return n;}
 bool deleteNode(NodeId n) override {if(!nodeExists(n)||names[n]=="output")return false;for(auto c:allConnectionIds(n))deleteConnection(c);QJsonArray ns;for(auto v:graph["nodes"].toArray())if(v.toObject()["id"]!=names[n])ns.append(v);graph["nodes"]=ns;names.remove(n);sizes.remove(n);Q_EMIT nodeDeleted(n);return true;}
 QVariant nodeData(NodeId id,NodeRole role) const override {
  auto n=item(id);auto spec=objectNodeSpec(n["kind"].toString());
  switch(role){
   case NodeRole::Type:return n["kind"].toString();case NodeRole::Position:return QPointF(n["x"].toDouble(),n["y"].toDouble());case NodeRole::Size:return sizes.value(id,QSize(220,90));case NodeRole::CaptionVisible:return true;case NodeRole::Caption:return spec.title;
   case NodeRole::InternalData:return QVariant::fromValue(n);case NodeRole::Style:return StyleCollection::nodeStyle().toJson().toVariantMap();case NodeRole::InPortCount:return unsigned(spec.inputs.size());case NodeRole::OutPortCount:return unsigned(spec.outputs.size());
   case NodeRole::Widget:{if(spec.fields.isEmpty() && n["kind"]!="rgb" && n["kind"]!="image")return {};if(!controls.value(id)){auto *self=const_cast<ObjectModel *>(this);controls[id]=makeLightNodeControls(n,self,[self,id](const QString &key,QJsonValue v){self->parameter(id,key,v);if(self->edited)self->edited();});}return QVariant::fromValue(controls.value(id).data());}
   case NodeRole::LabelVisible:case NodeRole::LabelEditable:return false;default:return {};
  }
 }
 bool setNodeData(NodeId n,NodeRole role,QVariant v) override {if(role==NodeRole::Size){sizes[n]=v.toSize();return true;}if(role!=NodeRole::Position||!nodeExists(n))return false;const auto p=v.toPointF();if(!std::isfinite(p.x())||!std::isfinite(p.y())||std::abs(p.x())>30000||std::abs(p.y())>30000)return false;auto obj=item(n);obj["x"]=p.x();obj["y"]=p.y();put(n,obj);Q_EMIT nodePositionUpdated(n);return true;}
 QVariant portData(NodeId n,PortType type,PortIndex i,PortRole role) const override {auto spec=objectNodeSpec(item(n)["kind"].toString());auto ports=type==PortType::In?spec.inputs:spec.outputs;if(i>=ports.size())return {};const auto p=ports[i];if(role==PortRole::DataType)return QVariant::fromValue(NodeDataType{p.type,p.type});if(role==PortRole::Caption)return p.label;if(role==PortRole::CaptionVisible)return true;if(role==PortRole::ConnectionPolicyRole)return QVariant::fromValue(type==PortType::In?ConnectionPolicy::One:ConnectionPolicy::Many);return {};}
 bool setPortData(NodeId,PortType,PortIndex,const QVariant &,PortRole) override{return false;}
 bool loopsEnabled() const override{return false;}
};
}
struct ObjectGraphPane::Impl {
 Document &document;QString domain,target;ObjectModel model;BasicGraphicsScene *scene;GraphCanvas *view;QComboBox *objects;QLabel *status;QAction *assign=nullptr,*reset=nullptr;QToolButton *materialButton=nullptr;bool busy=false;
 Impl(Document &d,QString mode,ObjectGraphPane *owner):document(d),domain(mode),model(mode) {
  owner->setObjectName("object-graph-"+domain);auto *layout=new QVBoxLayout(owner);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
  auto *bar=new ObjectGraphHeader(owner);bar->setObjectName("object-graph-toolbar");configureGraphHeader(bar);graphContext(bar,domain,[owner](const QString &key){Q_EMIT owner->domainRequested(key);});objects=new QComboBox(bar);objects->setObjectName("graph-object");objects->setMinimumContentsLength(7);objects->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);objects->setMinimumWidth(82);objects->setMaximumWidth(140);bar->addWidget(objects);
  if(domain=="geometry"){auto *create=new QPushButton(outlineIcon("cube-plus"),QString(),bar);create->setObjectName("create-node-object");create->setFixedWidth(24);create->setToolTip(ObjectGraphPane::tr("Create node object"));create->setAccessibleName(ObjectGraphPane::tr("Create node object"));bar->addWidget(create);QObject::connect(create,&QPushButton::clicked,owner,[this,owner]{QString error;if(!document.addNodeObject(&error)){status->setText(error);return;}Q_EMIT owner->frameObjectRequested();view->autoFrame=true;view->frame();});}
  auto *undo=d.undo.createUndoAction(bar,ObjectGraphPane::tr("Undo"));undo->setObjectName("object-graph-undo");auto *redo=d.undo.createRedoAction(bar,ObjectGraphPane::tr("Redo"));redo->setObjectName("object-graph-redo");
  for(auto *a:{undo,redo}){a->setIcon(outlineIcon(a==undo?"arrow-back-up":"arrow-forward-up"));bar->addAction(a);qobject_cast<QToolButton *>(bar->widgetForAction(a))->setToolButtonStyle(Qt::ToolButtonIconOnly);}
  auto *menu=new QMenu(ObjectGraphPane::tr("Add"),bar);auto *add=new QToolButton(bar);add->setObjectName("object-graph-add");add->setText(ObjectGraphPane::tr("Add"));add->setAccessibleName(add->text());add->setToolTip(add->text());add->setIcon(outlineIcon("cube-plus"));add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);add->setMenu(menu);add->setPopupMode(QToolButton::InstantPopup);bar->addWidget(add);
  const QStringList kinds=domain=="material"?QStringList{"rgb","number","image","pbr"}:QStringList{"number","vector","cube","transform"};
  for(const auto &kind:kinds){auto *a=menu->addAction(objectNodeSpec(kind).title);a->setObjectName("object-graph-add-"+kind);QObject::connect(a,&QAction::triggered,owner,[this,kind]{auto id=model.addNode(kind);if(id==InvalidNodeId)return;model.setNodeData(id,NodeRole::Position,QPointF(0,scene->itemsBoundingRect().bottom()+50));commit();scene->clearSelection();if(auto *n=scene->nodeGraphicsObject(id))n->setSelected(true);view->autoFrame=true;view->frame();});}
  if(domain=="material") {
   auto *materialMenu=new QMenu(bar);materialButton=new QToolButton(bar);materialButton->setObjectName("object-material-menu");materialButton->setText(ObjectGraphPane::tr("Material"));materialButton->setMenu(materialMenu);materialButton->setPopupMode(QToolButton::InstantPopup);bar->addWidget(materialButton);
   assign=materialMenu->addAction(ObjectGraphPane::tr("Assign"));assign->setObjectName("assign-node-material");QObject::connect(assign,&QAction::triggered,owner,[this]{commit();});
   reset=materialMenu->addAction(ObjectGraphPane::tr("Restore source"));reset->setObjectName("reset-node-material");QObject::connect(reset,&QAction::triggered,owner,[this]{QString error;if(!document.setObjectGraph(target,"material",{},&error))status->setText(error);});
  }
  auto *remove=bar->addAction(ObjectGraphPane::tr("Delete node"));remove->setObjectName("object-graph-delete");auto *frame=bar->addAction(ObjectGraphPane::tr("Frame graph"));frame->setObjectName("object-graph-frame");graphIconAction(bar,remove,QStyle::SP_TrashIcon);graphIconAction(bar,frame,QStyle::SP_TitleBarMaxButton);layout->addWidget(bar);
  scene=new BasicGraphicsScene(model,owner);scene->setGroupingEnabled(false);installLightGraphVisuals(*scene);view=new GraphCanvas(scene,d,owner);view->addGridControl(bar);view->setObjectName("object-graph-view");layout->addWidget(view,1);
  status=new QLabel(owner);status->setObjectName("object-graph-status");status->setWordWrap(true);status->setContentsMargins(5,1,5,1);status->setStyleSheet("font-size:11px;");layout->addWidget(status);
  QObject::connect(frame,&QAction::triggered,owner,[this]{view->autoFrame=true;view->frame();});QObject::connect(remove,&QAction::triggered,owner,[this]{removeSelected();});
  view->contextRequested=[this,menu,frame,remove](QPoint point){QMenu popup(view);popup.setObjectName("graph-context-menu");popup.addMenu(menu);popup.addSeparator();popup.addAction(frame);popup.addAction(remove);popup.exec(point);};
  view->fold=[this](NodeId n){model.parameter(n,"collapsed",!model.item(n)["collapsed"].toBool());};view->commit=[this]{commit();};view->remove=[this]{removeSelected();};model.edited=[this]{commit();};
  QObject::connect(objects,&QComboBox::activated,owner,[this](int index){document.select(objects->itemData(index).toString());sync();view->autoFrame=true;view->frame();});
  QObject::connect(&d,&Document::changed,owner,[this]{sync();});QObject::connect(&d,&Document::selectionChanged,owner,[this]{sync();});sync();
 }
 ~Impl(){delete view;delete scene;}
 bool supports(QJsonObject item) const{return domain=="material"?hasFurnitureMaterial(item):item["kind"]=="procedural";}
 QJsonObject current() const {for(auto v:document.objects())if(v.toObject()["id"]==target)return v.toObject();return {};}
 void sync(){if(busy)return;const QSignalBlocker block(objects);objects->clear();QString chosen=document.selection();QSet<QString> supported;for(auto v:document.objects()){auto item=v.toObject();if(supports(item)){auto id=item["id"].toString();objects->addItem(item["name"].toString(),id);supported.insert(id);}}
  if(!supported.contains(chosen))chosen=supported.contains(target)?target:QString();
  const bool changedTarget=chosen!=target;if(changedTarget)scene->clearSelection();target=chosen;objects->setCurrentIndex(objects->findData(target));objects->setToolTip(objects->currentText());view->setEnabled(!target.isEmpty());
  if(materialButton){materialButton->setText(current().contains("materialGraph")?ObjectGraphPane::tr("Surface"):ObjectGraphPane::tr("Source"));materialButton->setToolTip(current().contains("materialGraph")?ObjectGraphPane::tr("Node surface"):ObjectGraphPane::tr("Source surface"));}
  if(assign)assign->setEnabled(!target.isEmpty()&&!current().contains("materialGraph"));
  if(reset)reset->setEnabled(!target.isEmpty()&&current().contains("materialGraph"));
  if(target.isEmpty()){model.load({});status->setText(ObjectGraphPane::tr("Choose an object. Geometry graphs require a node object."));return;}
  auto graph=current()[domain+"Graph"].toObject();if(graph.isEmpty())graph=defaultObjectGraph(domain);model.load(graph);status->setText(domain=="material" && !current().contains("materialGraph")?ObjectGraphPane::tr("Not assigned. Assign or edit to replace this object’s whole surface."):domain=="geometry" && evaluateGeometryGraph(graph).isEmpty()?ObjectGraphPane::tr("No geometry connected to the scene output."):ObjectGraphPane::tr("Edits apply to this object, export and final rendering."));if(changedTarget)QTimer::singleShot(0,view,[this]{view->autoFrame=true;view->frame();});
 }
 void commit(){if(busy||target.isEmpty())return;QString error;busy=true;const bool ok=document.setObjectGraph(target,domain,model.graph,&error);busy=false;scene->undoStack().clear();sync();if(!ok)status->setText(error);}
 void removeSelected(){QVector<NodeId> ids;for(auto *n:scene->selectedNodes())ids.append(n->nodeId());QVector<ConnectionId> cables;for(auto *v:scene->selectedItems())if(auto *c=qgraphicsitem_cast<ConnectionGraphicsObject *>(v))cables.append(c->connectionId());if(ids.isEmpty()&&cables.isEmpty())return;for(auto c:cables)model.deleteConnection(c);for(auto n:ids)model.deleteNode(n);commit();}
};
ObjectGraphPane::ObjectGraphPane(Document &d,QString domain,QWidget *parent):QWidget(parent),m(std::make_unique<Impl>(d,domain,this)){}
ObjectGraphPane::~ObjectGraphPane()=default;
void ObjectGraphPane::frameGraph(){m->view->autoFrame=true;m->view->frame();}
}
