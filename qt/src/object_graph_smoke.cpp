#include <QMouseEvent>
#include <functional>
#include "window.hpp"
#include "ui_preferences.hpp"
#include "viewport.hpp"
#include "light_graph_editor.hpp"
#include "object_graph_editor.hpp"
#include "object_graph.hpp"
#include "final_render.hpp"
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/GraphicsView>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QTabBar>
#include <QContextMenuEvent>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolBar>
#include <QToolButton>
#include <cmath>
#include <stdexcept>
namespace kriv {
namespace {
void need(bool ok,const char *m){if(!ok)throw std::runtime_error(m);}
bool wait(const std::function<bool()> &condition,int limit=120000){QElapsedTimer timer;timer.start();while(!condition()&&timer.elapsed()<limit)QTest::qWait(10);return condition();}
double delta(const QImage &a,const QImage &b){need(!a.isNull()&&a.size()==b.size(),"Image size mismatch");double sum=0;for(int y=0;y<a.height();++y)for(int x=0;x<a.width();++x){auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);sum+=std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue());}return sum/(a.width()*a.height()*3.0);}
void drag(QWidget *target,QPoint from,QPoint to){QTest::mousePress(target,Qt::LeftButton,{},from);for(int k=1;k<=8;++k){QPointF p=from+(to-from)*k/8;QMouseEvent e(QEvent::MouseMove,p,target->mapToGlobal(p.toPoint()),Qt::NoButton,Qt::LeftButton,{});QApplication::sendEvent(target,&e);QTest::qWait(15);}QTest::mouseRelease(target,Qt::LeftButton,{},to);QTest::qWait(100);}
}
int runObjectGraphSmoke(Window &window,const QString &destination) {
 try {
  using namespace QtNodes;QDir out(destination);need(QDir().mkpath(destination),"Evidence directory failed");
  auto &doc=window.document();doc.newModel();window.resize(1500,1080);window.setViewMode(ViewMode::Rendered);window.raise();window.activateWindow();QApplication::setActiveWindow(&window);QTest::qWait(120);
  auto open=[&](const QString &domain){
   auto *shading=window.findChild<QToolButton *>("viewport-shading-settings");need(shading&&shading->isVisible(),"Current shading header missing");auto *action=window.findChild<QAction *>("open-"+domain+"-graph");need(action,"Graph action missing");bool clicked=false;
   QTimer::singleShot(80,shading,[&]{auto *menu=shading->menu();if(menu&&menu->isVisible()){clicked=true;QTest::mouseClick(menu,Qt::LeftButton,{},menu->actionGeometry(action).center());}if(menu&&menu->isVisible())menu->close();});QTest::mouseClick(shading,Qt::LeftButton);QTest::qWait(180);need(clicked,"Graph menu unreachable");
   auto *pane=window.findChild<ObjectGraphPane *>("object-graph-"+domain);need(pane&&pane->isVisible(),"Native graph pane missing");return pane;
  };
  auto *geometry=open("geometry");auto *create=geometry->findChild<QPushButton *>("create-node-object");need(create&&create->isVisible(),"Create node object missing");QTest::mouseClick(create,Qt::LeftButton);QTest::qWait(180);need(doc.objects().size()==1&&doc.selectedObject()["kind"]=="procedural","Native Create did not add real geometry");const auto id=doc.selection();
  auto scene=[&](ObjectGraphPane *p){return p->findChild<BasicGraphicsScene *>();};auto view=[&](ObjectGraphPane *p){return p->findChild<GraphicsView *>("object-graph-view");};
  auto node=[&](ObjectGraphPane *p,const QString &name){auto &m=scene(p)->graphModel();for(auto n:m.allNodeIds())if(m.nodeData(n,NodeRole::InternalData).value<QJsonObject>()["id"]==name)return n;return InvalidNodeId;};
  auto field=[&](ObjectGraphPane *p,const QString &name,const QString &key){auto &m=scene(p)->graphModel();auto *widget=m.nodeData(node(p,name),NodeRole::Widget).value<QWidget *>();need(widget,"Embedded node controls missing");auto *spin=widget->findChild<QDoubleSpinBox *>("node-field-"+key);need(spin&&spin->isVisible(),"Inline numeric field missing");return spin;};
  auto number=[&](ObjectGraphPane *p,const QString &name,const QString &key,double v){auto *spin=field(p,name,key);spin->setFocus();QTest::keyClick(spin,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(spin,spin->locale().toString(v,'f',3));QTest::keyClick(spin,Qt::Key_Return);QTest::qWait(100);};
  auto layoutCheck=[&](ObjectGraphPane *pane,const QString &prefix){for(int width:{1500,960}){window.resize(width,1080);pane->frameGraph();QTest::qWait(120);auto *canvas=view(pane);auto *s=scene(pane);for(auto n:s->graphModel().allNodeIds()){auto *graphics=s->nodeGraphicsObject(n);need(canvas->viewport()->rect().contains(canvas->mapFromScene(graphics->mapToScene(graphics->boundingRect())).boundingRect()),"Object graph clipped after layout");}if(prefix=="geometry-layout")for(const auto &v:evaluateGeometryGraph(doc.selectedObject()["geometryGraph"].toObject()))need(window.viewport()->rect().adjusted(3,3,-3,-3).contains(window.viewport()->project({v.x,v.y,v.z}).toPoint()),"Created object is cropped in the real viewport");auto *bar=pane->findChild<QToolBar *>("object-graph-toolbar");auto *dock=window.findChild<LightGraphEditor *>("native-light-graph");auto *outline=window.findChild<QDockWidget *>("outliner");auto *properties=window.propertiesDock();need(dock&&outline&&outline->isVisible()&&properties->isVisible(),"Shading right docks unavailable");need(window.dockWidgetArea(outline)==Qt::RightDockWidgetArea&&window.dockWidgetArea(properties)==Qt::RightDockWidgetArea&&outline->geometry().left()>=dock->geometry().right()-4&&properties->geometry().left()>=dock->geometry().right()-4,"Right docks overlap the graph region");need(!dock->findChild<QTabWidget *>("node-domains")->tabBar()->isVisible()&&bar->height()<=32&&bar->mapTo(dock,QPoint(0,0)).y()<=4&&canvas->mapTo(dock,QPoint(0,0)).y()<=36,"Graph has multiple loose header strips");need(canvas->height()>=280&&canvas->width()>=window.width()*.55,"Right docks consume graph workspace");for(auto *button:bar->findChildren<QToolButton *>(QString(),Qt::FindDirectChildrenOnly)){if(button->objectName()=="qt_toolbar_ext_button")continue;
    if(!button->isVisible()||!button->visibleRegion().contains(button->rect())||button->width()<button->sizeHint().width())
        throw std::runtime_error(QString("Object graph toolbar clipped: %1 %2px, toolbar %3px, %4 %5, visible %6, button %7px, hint %8px")
            .arg(prefix).arg(width).arg(bar->width()).arg(button->objectName(),button->text())
            .arg(button->isVisible()).arg(button->width()).arg(button->sizeHint().width()).toStdString());
    }window.grab().save(out.filePath(prefix+"-"+QString::number(width)+".png"));}window.resize(1500,1080);pane->frameGraph();QTest::qWait(100);};
  auto *context=geometry->findChild<QComboBox *>("graph-context");need(context&&context->isVisible(),"Compact context selector missing");context->setFocus();QTest::keyClick(context,Qt::Key_Up);QTest::qWait(100);need(window.findChild<ObjectGraphPane *>("object-graph-material")->isVisible(),"Context selector did not open Material");auto *materialContext=window.findChild<ObjectGraphPane *>("object-graph-material")->findChild<QComboBox *>("graph-context");materialContext->setFocus();QTest::keyClick(materialContext,Qt::Key_Down);QTest::qWait(100);need(geometry->isVisible()&&context->currentData()=="geometry","Context selector did not restore Geometry");
  layoutCheck(geometry,"geometry-layout");
  window.viewport()->frameSelection();QTest::qWait(180);const auto originalMesh=evaluateGeometryGraph(doc.selectedObject()["geometryGraph"].toObject());need(originalMesh.size()==36,"Cube does not produce 12 triangles");
  number(geometry,"primitive","width",2);number(geometry,"primitive","height",1.4);number(geometry,"transform","ry",28);number(geometry,"transform","sx",1.2);number(geometry,"transform","tx",.25);
  auto changed=doc.selectedObject()["geometryGraph"].toObject();need(evaluateGeometryGraph(changed)[0].x!=originalMesh[0].x,"Geometry did not change");
  const auto beforeDrag=changed;auto *gv=view(geometry);auto *gs=scene(geometry);auto *gn=gs->nodeGraphicsObject(node(geometry,"primitive"));const auto title=gv->mapFromScene(gn->pos()+QPointF(40,14));const auto undoIndex=doc.undo.index();drag(gv->viewport(),title,title+QPoint(35,15));need(doc.undo.index()==undoIndex+1,"Node drag is not one undo step");gv->setFocus();QTest::keyClick(gv,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(60);need(doc.selectedObject()["geometryGraph"]==beforeDrag,"Geometry keyboard Undo failed");QTest::keyClick(gv,Qt::Key_Z,Qt::ControlModifier|Qt::ShiftModifier);QTest::qWait(60);need(doc.undo.index()==undoIndex+1,"Geometry Redo failed");
  // Disconnect and reconnect real geometry sockets. A scalar socket cannot feed geometry.
  auto port=[&](ObjectGraphPane *p,QString name,PortType type,unsigned index){auto *s=scene(p);const auto n=node(p,name);return view(p)->mapFromScene(s->nodeGeometry().portScenePosition(n,type,index,s->nodeGraphicsObject(n)->sceneTransform()));};
  const auto beforeCable=doc.selectedObject().value("geometryGraph");
  drag(gv->viewport(),port(geometry,"output",PortType::In,0),QPoint(50,gv->viewport()->height()-25));need(evaluateGeometryGraph(doc.selectedObject()["geometryGraph"].toObject()).isEmpty(),"Disconnected scene output still emits hidden geometry");
  drag(gv->viewport(),port(geometry,"primitive",PortType::Out,0),port(geometry,"output",PortType::In,0));need(evaluateGeometryGraph(doc.selectedObject()["geometryGraph"].toObject()).size()==36,"Geometry bypass did not rebuild mesh");
  gv->setFocus();QTest::keyClick(gv,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(60);QTest::keyClick(gv,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(80);need(doc.selectedObject()["geometryGraph"]==beforeCable,"Socket Undo failed");
  // Delete must affect graph selection, not the selected scene object.
  gs->clearSelection();gv->setFocus();QTest::keyClick(gv,Qt::Key_Delete);need(doc.objects().size()==1,"Graph Delete removed the scene object");
  window.viewport()->frameSelection();QTest::qWait(100);need(window.grab().save(out.filePath("geometry-editor.png")),"Geometry frame capture failed");
  auto *material=open("material");auto *ms=scene(material);auto *mv=view(material);auto &mm=ms->graphModel();auto *rgb=mm.nodeData(node(material,"colour"),NodeRole::Widget).value<QWidget *>()->findChild<QLineEdit *>("node-field-colour");need(rgb,"Colour control missing");rgb->setFocus();QTest::keyClick(rgb,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(rgb,"#d47e38");QTest::keyClick(rgb,Qt::Key_Return);QTest::qWait(100);
  number(material,"bsdf","roughness",.22);number(material,"bsdf","metallic",.65);const auto look=evaluateMaterialGraph(doc.selectedObject()["materialGraph"].toObject());need(std::abs(look.roughness-.22)<1e-5&&std::abs(look.metallic-.65)<1e-5,"Material graph not evaluated");
  const auto beforeTexture=window.viewport()->grabFramebuffer();
  QImage checker(64,64,QImage::Format_RGB32);for(int y=0;y<64;++y)for(int x=0;x<64;++x)checker.setPixelColor(x,y,((x/8+y/8)%2)?QColor("#f3eddd"):QColor("#203b67"));const auto texturePath=out.absoluteFilePath("checker.png");need(checker.save(texturePath),"Texture fixture failed");
  auto *image=mm.nodeData(node(material,"image"),NodeRole::Widget).value<QWidget *>()->findChild<QPushButton *>("node-field-image");bool dialogUsed=false;
  QTimer::singleShot(120,image,[&]{for(auto *w:QApplication::topLevelWidgets())if(auto *dialog=qobject_cast<QFileDialog *>(w);dialog&&dialog->isVisible()){auto *edit=dialog->findChild<QLineEdit *>("fileNameEdit");if(edit){dialogUsed=true;edit->setText(texturePath);QTest::keyClick(edit,Qt::Key_Return);}}});
  QTest::mouseClick(image,Qt::LeftButton);QTest::qWait(200);need(dialogUsed&&!evaluateMaterialGraph(doc.selectedObject()["materialGraph"].toObject()).texture.pixels.isNull(),"Real file dialog texture import failed");const auto textured=window.viewport()->grabFramebuffer();need(delta(beforeTexture,textured)>.5,"Texture has no real viewport effect");
  auto *addButton=material->findChild<QToolButton *>("object-graph-add");need(addButton,"Material Add missing");bool added=false;
  QTimer::singleShot(80,addButton,[&]{auto *menu=addButton->menu();auto *action=menu->findChild<QAction *>("object-graph-add-number");if(menu->isVisible()&&action){added=true;QTest::mouseClick(menu,Qt::LeftButton,{},menu->actionGeometry(action).center());}if(menu->isVisible())menu->close();});QTest::mouseClick(addButton,Qt::LeftButton);QTest::qWait(120);need(added,"Real Add Value menu failed");
  QString scalar;NodeId scalarId=InvalidNodeId;for(auto n:mm.allNodeIds()){auto obj=mm.nodeData(n,NodeRole::InternalData).value<QJsonObject>();if(obj["kind"]=="number"){scalar=obj["id"].toString();scalarId=n;}}
  need(!scalar.isEmpty(),"Value node not added");number(material,scalar,"value",.22);const auto objectCount=doc.objects().size();ms->clearSelection();ms->nodeGraphicsObject(scalarId)->setSelected(true);mv->setFocus();QTest::keyClick(mv,Qt::Key_Delete);QTest::qWait(80);need(doc.objects().size()==objectCount&&!mm.nodeExists(scalarId),"Selected-node Delete damaged the scene");QTest::keyClick(mv,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(80);need(node(material,scalar)!=InvalidNodeId,"Delete Undo failed");
  drag(mv->viewport(),port(material,scalar,PortType::Out,0),port(material,"bsdf",PortType::In,1));need(std::abs(evaluateMaterialGraph(doc.selectedObject()["materialGraph"].toObject()).roughness-.22)<1e-5,"Scalar-to-roughness connection failed");
  // Verify type rejection through an actual drag as well as the schema.
  const auto materialBeforeBad=doc.selectedObject().value("materialGraph");drag(mv->viewport(),port(material,"colour",PortType::Out,0),port(material,"bsdf",PortType::In,1));need(doc.selectedObject()["materialGraph"]==materialBeforeBad,"Colour-to-scalar link accepted");
  const auto snapshot=doc.data();const auto file=out.filePath("node-object.kriv");need(window.savePath(file)&&window.openPath(file),"Node document save/reopen failed");QTest::qWait(100);need(doc.data()==snapshot,"Roundtrip changed graphs or embedded image");doc.select(id);window.viewport()->frameSelection();QTest::qWait(100);
  layoutCheck(material,"material-layout");
  need(window.grab().save(out.filePath("material-editor.png")),"Material frame capture failed");
  QString error;const auto glbPath=out.filePath("node-object.glb");need(window.viewport()->exportBlender(glbPath,&error),qPrintable(error));QFile glb(glbPath);need(glb.open(QIODevice::ReadOnly),"GLB read failed");const auto roots=readGlb(glb.readAll(),&error);bool found=false;
  for(const auto &r:roots)if(!r.mesh.isEmpty())for(const auto &m:r.materials)if(std::abs(m.metallic-.65)<1e-4 && std::abs(m.roughness-.22)<1e-4 && !m.texture.bytes.isEmpty()){need(r.mesh.size()==36,"GLB geometry is not the emitted cube");const auto expected=evaluateGeometryGraph(doc.selectedObject()["geometryGraph"].toObject());for(int i=0;i<36;++i){need(std::abs(expected[i].x-r.mesh[i].x)<1e-4&&std::abs(expected[i].y-r.mesh[i].y)<1e-4&&std::abs(expected[i].z-r.mesh[i].z)<1e-4,"GLB mesh does not match graph output");}found=true;}
  need(found,"GLB lost the node material or texture");
  auto render=[&](QString name){auto *a=window.findChild<QAction *>("final-render");a->trigger();QTest::qWait(80);auto *dialog=window.findChild<FinalRenderDialog *>("final-render-dialog");need(dialog&&dialog->isVisible(),"Final render dialog missing");dialog->findChild<QLineEdit *>("render-output")->setText(out.absoluteFilePath(name+".png"));for(auto pair:{qMakePair("render-width",384),qMakePair("render-height",256),qMakePair("render-samples",24),qMakePair("render-threads",2)})dialog->findChild<QSpinBox *>(pair.first)->setValue(pair.second);QSignalSpy done(dialog,&FinalRenderDialog::completed);QTest::mouseClick(dialog->findChild<QPushButton *>("render-start"),Qt::LeftButton);need(wait([&]{return !done.isEmpty();})&&done[0][0].toBool(),"Actual CPU final render failed");dialog->grab().save(out.filePath(name+"-dialog.png"));dialog->reject();QTest::qWait(80);return QImage(out.filePath(name+".png"));};
  const auto base=render("final-textured-metal");need(material->isVisible()&&window.findChild<QAction *>("open-material-graph")->isChecked(),"Render lost material context");number(material,"bsdf","metallic",0);number(material,scalar,"value",.9);const auto matteView=window.viewport()->grabFramebuffer();const auto matte=render("final-matte");need(delta(textured,matteView)>.2&&delta(base,matte)>.2,"Roughness/metallic have no viewport/final effect");
  geometry=open("geometry");number(geometry,"primitive","width",.8);QTest::qWait(100);const auto smallerView=window.viewport()->grabFramebuffer();const auto small=render("final-smaller");need(delta(matte,small)>.2,"Geometry node has no final effect");need(!smallerView.isNull(),"Viewport not running");
  // A catalogue object retains its source geometry; assigning and restoring are real UI actions.
  doc.setPlannerPlacement(false);need(doc.place(doc.candidate("chair",{-3,0})),"Public chair fixture failed");const auto originalChair=doc.selectedObject();material=open("material");
  auto clickMaterialAction=[&](const char *name){auto *button=material->findChild<QToolButton *>("object-material-menu");auto *action=material->findChild<QAction *>(name);need(button&&button->isVisible()&&action&&action->isEnabled(),"Material assignment menu unreachable");bool clicked=false;QTimer::singleShot(80,button,[&]{auto *menu=button->menu();if(menu&&menu->isVisible()){clicked=true;QTest::mouseClick(menu,Qt::LeftButton,{},menu->actionGeometry(action).center());}if(menu&&menu->isVisible())menu->close();});QTest::mouseClick(button,Qt::LeftButton);QTest::qWait(100);need(clicked,"Material assignment menu did not open");};
  clickMaterialAction("assign-node-material");need(doc.selectedObject().contains("materialGraph"),"Assign did not bind an existing chair");window.viewport()->frameSelection();QTest::qWait(120);window.grab().save(out.filePath("catalogue-material-editor.png"));clickMaterialAction("reset-node-material");need(doc.selectedObject()==originalChair,"Restore source changed chair geometry or metadata");auto *materialView=view(material);materialView->setFocus();QTest::keyClick(materialView,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(80);need(doc.selectedObject().contains("materialGraph"),"Material restore Undo failed");QTest::keyClick(materialView,Qt::Key_Z,Qt::ControlModifier|Qt::ShiftModifier);QTest::qWait(80);need(doc.selectedObject()==originalChair,"Material restore Redo failed");doc.select(id);
  auto *tree=window.findChild<QTreeWidget *>("scene-tree");need(tree&&tree->isVisible(),"Scene tree unavailable in Shading");
  auto selectObject=[&](const QString &objectId){QTreeWidgetItem *row=nullptr;for(QTreeWidgetItemIterator it(tree);*it;++it)if((*it)->data(0,Qt::UserRole).toString()==objectId){row=*it;break;}need(row,"Object missing from scene tree");for(auto *parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);tree->scrollToItem(row);QTest::qWait(60);QTest::mouseClick(tree->viewport(),Qt::LeftButton,{},tree->visualItemRect(row).center());QTest::qWait(120);need(doc.selection()==objectId,"Scene click did not switch the graph target");};
  const auto chairId=originalChair["id"].toString();selectObject(chairId);selectObject(id);window.viewport()->frameSelection();QTest::qWait(100);need(material->isVisible(),"Selection lost material context");auto *materialCanvas=view(material);auto *materialScene=scene(material);const auto bsdfId=node(material,"bsdf");need(bsdfId!=InvalidNodeId,"Node lookup stale after object change");auto *bsdfGraphic=materialScene->nodeGraphicsObject(bsdfId);const auto bsdfTitle=materialCanvas->mapFromScene(bsdfGraphic->scenePos()+QPointF(40,12));QTest::mouseClick(materialCanvas->viewport(),Qt::LeftButton,{},bsdfTitle);QTest::qWait(60);need(bsdfGraphic->isSelected(),"Node picking failed after object change");const auto beforeSwitchEdit=doc.selectedObject();number(material,"bsdf","metallic",.35);need(std::abs(evaluateMaterialGraph(doc.selectedObject()["materialGraph"].toObject()).metallic-.35)<1e-5,"Switched node control targets the wrong object");for(auto raw:doc.objects())if(raw.toObject()["id"]==chairId)need(raw.toObject()==originalChair,"Node edit leaked to another object");materialCanvas->setFocus();QTest::keyClick(materialCanvas,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(80);need(doc.selectedObject()==beforeSwitchEdit,"Switched-object Undo failed");
  // Open the real local context menu and invoke the shared Frame action.
  bool contextUsed=false;QTimer::singleShot(80,materialCanvas,[&]{for(auto *w:QApplication::topLevelWidgets())if(auto *menu=qobject_cast<QMenu *>(w);menu&&menu->isVisible()&&menu->objectName()=="graph-context-menu"){auto *frame=material->findChild<QAction *>("object-graph-frame");contextUsed=true;QTest::mouseClick(menu,Qt::LeftButton,{},menu->actionGeometry(frame).center());}});QContextMenuEvent contextEvent(QContextMenuEvent::Mouse,QPoint(30,30),materialCanvas->viewport()->mapToGlobal(QPoint(30,30)));QApplication::sendEvent(materialCanvas->viewport(),&contextEvent);QTest::qWait(100);need(contextUsed,"Canvas context menu unavailable");
  auto *grid=material->findChild<QAction *>("graph-grid");
  auto *bar=material->findChild<QToolBar *>("object-graph-toolbar");
  auto *toggle=bar && grid?bar->widgetForAction(grid):nullptr;
  need(toggle && toggle->isVisible() && grid->isChecked(),"Node grid control missing");
  const auto stateBeforeGrid=doc.data();
  const int historyBeforeGrid=doc.undo.index();
  auto frameCanvas=[&]{QTest::qWait(100);return materialCanvas->viewport()->grab().toImage();};
  const auto gridOn=frameCanvas();
  QTest::mouseClick(toggle,Qt::LeftButton);
  const auto gridOff=frameCanvas();
  need(!grid->isChecked() && delta(gridOn,gridOff)>.08,"Node grid toggle did not change the canvas");
  QTest::mouseClick(toggle,Qt::LeftButton);
  const auto restored=frameCanvas();
  need(grid->isChecked() && delta(restored,gridOff)>.08 && doc.data()==stateBeforeGrid && doc.undo.index()==historyBeforeGrid,
       "Node grid must be visible without editing the project");
  window.grab().save(out.filePath("shading-workspace.png"));
  auto &prefs=UiPreferences::instance();
  const auto previousTheme=prefs.theme();
  prefs.applyTheme("graphite");
  material->frameGraph();
  QTest::qWait(250);
  auto *surfaceNode=scene(material)->nodeGraphicsObject(node(material,"bsdf"));
  need(surfaceNode,"Active surface missing after theme switch");
  const auto titleHit=materialCanvas->mapFromScene(surfaceNode->scenePos()+QPointF(40,12));
  QTest::mouseClick(materialCanvas->viewport(),Qt::LeftButton,{},titleHit);
  QTest::qWait(80);
  need(surfaceNode->isSelected(),"Picking an active node in Graphite failed");
  need(window.grab().save(out.filePath("shading-graphite.png")),"Graphite Shading capture failed");
  need(doc.data()==stateBeforeGrid && doc.undo.index()==historyBeforeGrid,"Theme changed the graph");
  prefs.applyTheme(previousTheme);
  need(window.savePath(out.filePath("final-node-scene.kriv")),"Final node scene save failed");
  QFile report(out.filePath("object-node-acceptance.json"));need(report.open(QIODevice::WriteOnly),"Receipt failed");report.write(QJsonDocument(QJsonObject{{"revision",KRIV_REVISION},{"qt_platform",QGuiApplication::platformName()},{"display",qEnvironmentVariable("DISPLAY")},{"dpr",window.devicePixelRatioF()},{"native_ui_menu",true},{"wide_narrow_layout",true},{"compact_context_header",true},{"scene_properties_right",true},{"object_switch_node_pick_undo",true},{"local_context_menu",true},{"created_object_projection_in_view",true},{"create_real_mesh",true},{"geometry_drag_undo_redo",true},{"typed_sockets_and_reconnect",true},{"delete_preserves_scene",true},{"texture_dialog_and_embedding",true},{"roundtrip_exact",true},{"catalogue_assign_restore_undo",true},{"value_add_delete_undo_reconnect",true},{"glb_mesh_material_texture",true},{"texture_viewport_delta",delta(beforeTexture,textured)},{"material_viewport_delta",delta(textured,matteView)},{"material_final_delta",delta(base,matte)},{"geometry_final_delta",delta(matte,small)}}).toJson());
  qInfo("PASS native object nodes: actual UI, cube/transform, material/texture, socket typing, Undo/Redo, save/reopen, GLB and CPU final renders.");return 0;
 }catch(const std::exception &e){QFile f(QDir(destination).filePath("failure.txt"));if(f.open(QIODevice::WriteOnly))f.write(e.what());window.grab().save(QDir(destination).filePath("failed-window.png"));qCritical(qEnvironmentVariableIsSet("GITHUB_ACTIONS")?"::error::Object nodes: %s":"Object nodes: %s",e.what());return 1;}
}
}
