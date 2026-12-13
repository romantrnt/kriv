#include "window.hpp"
#include "light_graph_editor.hpp"
#include "light_graph.hpp"
#include "viewport.hpp"
#include "final_render.hpp"
#include "ui_preferences.hpp"
#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QTimer>
#include <QtNodes/BasicGraphicsScene>
#include <QtNodes/GraphicsView>
#include <QtNodes/internal/NodeGraphicsObject.hpp>
#include <QAction>
#include <QLabel>
#include <QStatusBar>
#include <QApplication>
#include <QComboBox>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>
#include <QTabWidget>
#include <cmath>
#include <functional>
#include <stdexcept>

namespace kriv {
namespace {
void need(bool ok,const char *message) {if (!ok) throw std::runtime_error(message);}
bool until(const std::function<bool()> &test,int ms=120000) {QElapsedTimer t;t.start();while (!test() && t.elapsed()<ms) QTest::qWait(10);return test();}
QJsonObject graphOf(Document &d) {auto g=d.room()["lightGraph"].toObject();return validLightGraph(g)?g:defaultLightGraph();}
double difference(const QImage &a,const QImage &b) {
    need(!a.isNull() && a.size()==b.size(),"Image comparison size mismatch.");double d=0;
    for (int y=0;y<a.height();++y) for (int x=0;x<a.width();++x) {
        const auto p=a.pixelColor(x,y),q=b.pixelColor(x,y);d+=std::abs(p.red()-q.red())+std::abs(p.green()-q.green())+std::abs(p.blue()-q.blue());
    }
    return d/(a.width()*a.height()*3.0);
}
void drag(QWidget *target,QPoint from,QPoint to) {
    QTest::mousePress(target,Qt::LeftButton,Qt::NoModifier,from);QTest::qWait(20);
    for (int k=1;k<=6;++k) {
        QPointF p=from+(to-from)*k/6;
        QMouseEvent move(QEvent::MouseMove,p,QPointF(target->mapToGlobal(p.toPoint())),Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(target,&move);QTest::qWait(10);
    }
    QTest::mouseRelease(target,Qt::LeftButton,Qt::NoModifier,to);QTest::qWait(40);
}
}
int runLightGraphSmoke(Window &window,const QString &destination) {
    try {
        using namespace QtNodes;
        need(QDir().mkpath(destination),"Could not create light graph evidence directory.");QDir out(destination);
        need(window.openPath(":/assets/demo.kriv"),"Could not open public synthetic room.");window.resize(1400,1000);window.setViewMode(ViewMode::Rendered);
        window.raise();window.activateWindow();QApplication::setActiveWindow(&window);window.setFocus();QTest::qWait(150);
        auto &doc=window.document();auto *entry=window.findChild<QAction *>("open-light-graph");need(entry,"Lighting graph menu entry missing.");
        QTest::keyClick(&window,Qt::Key_L,Qt::ShiftModifier);QTest::qWait(150);
        auto *editor=window.findChild<LightGraphEditor *>("native-light-graph");need(editor && editor->isVisible(),"Shift+L did not open native lighting editor.");
        editor->hide();
        if (!window.propertiesDock()->isVisible()) {QTest::keyClick(&window,Qt::Key_N);QTest::qWait(80);}
        auto *propertyButton=window.findChild<QPushButton *>("open-light-graph-properties");need(propertyButton,"Lighting properties entry missing.");for (auto *tabs:window.propertiesDock()->findChildren<QTabWidget *>()) for (int i=0;i<tabs->count();++i) if (tabs->widget(i)->isAncestorOf(propertyButton)) tabs->setCurrentIndex(i);QTest::qWait(30);need(propertyButton->isVisible(),"Lighting properties button is unreachable.");QTest::mouseClick(propertyButton,Qt::LeftButton);QTest::qWait(80);need(editor->isVisible(),"Properties did not reopen the same native editor.");
        auto *view=editor->findChild<GraphicsView *>("light-graph-view");auto *scene=editor->findChild<BasicGraphicsScene *>();need(view && scene,"QtNodes native graph not attached.");
        auto &model=scene->graphModel();auto node=[&](QString kind) {for (auto id:model.allNodeIds()) if (model.nodeData(id,NodeRole::Type).toString()==kind) return id;return InvalidNodeId;};
        auto *combo=editor->findChild<QComboBox *>("light-graph-node");auto *gain=editor->findChild<QDoubleSpinBox *>("light-graph-gain");auto *kelvin=editor->findChild<QDoubleSpinBox *>("light-graph-kelvin");auto *undo=editor->findChild<QAction *>("light-graph-undo");need(combo && gain && kelvin && undo,"Native property/Undo controls missing.");
        // Exercise the visible current workspace entry, not only the shortcut.
        QJsonArray layouts;
        for (int width:{1400,960}) {
            editor->hide();window.resize(width,width==1400?1000:900);QTest::qWait(100);
            auto *shading=window.findChild<QToolButton *>("viewport-shading-settings");
            need(shading && shading->isVisible() && shading->visibleRegion().contains(shading->rect().center()),"Current workspace shading entry is unreachable.");
            bool clicked=false;
            QTimer::singleShot(80,shading,[&]{
                auto *menu=shading->menu();
                if (menu && menu->isVisible() && menu->actions().contains(entry)) {
                    const auto rect=menu->actionGeometry(entry);
                    if (!rect.isEmpty()) {clicked=true;QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,rect.center());}
                }
                if (menu && menu->isVisible()) menu->close();
            });
            QTest::mouseClick(shading,Qt::LeftButton);QTest::qWait(180);
            need(clicked && editor->isVisible(),"Actual shading popover click did not open lighting nodes.");
            const auto visible=view->viewport()->rect();
            for (auto id:model.allNodeIds()) {
                auto *n=scene->nodeGraphicsObject(id);
                need(visible.contains(view->mapFromScene(n->mapToScene(n->boundingRect())).boundingRect()),"Initial opening clips a graph node.");
            }
            auto *toolbar=editor->findChild<QToolBar *>("light-graph-toolbar");need(toolbar,"Graph toolbar missing.");
            int checked=0;
            for (auto *button:toolbar->findChildren<QToolButton *>(QString(),Qt::FindDirectChildrenOnly)) {
                if (button->objectName()=="qt_toolbar_ext_button") continue;
                need(button->isVisible() && button->visibleRegion().contains(button->rect()) && button->width()>=button->sizeHint().width(),"Graph toolbar button is hidden or clipped.");++checked;
            }
            need(checked>=6,"Graph toolbar did not expose its native controls.");
            auto *bar=window.statusBar();
            const auto message=QCoreApplication::translate("kriv::Window","Lighting graph active.");
            need(bar->currentMessage()==message,"Lighting graph status is missing its short localized message.");
            auto *summary=window.findChild<QLabel *>("finished-area-summary");
            auto *count=window.findChild<QLabel *>("workspace-object-count");
            need(summary && count && summary->isVisible() && count->isVisible() && !summary->text().isEmpty() && !count->text().isEmpty(),"Permanent numeric statistics are missing.");
            for(auto *label:{summary,count}) {
                const QRect bounds(label->mapTo(bar,QPoint()),label->size());
                need(bar->rect().contains(bounds) && label->contentsRect().width()>=label->fontMetrics().horizontalAdvance(label->text()),"Permanent numeric statistics are clipped.");
            }
            need(summary->contentsMargins().left()>=12 && count->contentsMargins().left()>=12 && bar->fontMetrics().horizontalAdvance(message)+12<summary->mapTo(bar,QPoint()).x(),"Status message collides with finished area statistics.");
            need(window.grab().save(out.filePath(QString("first-open-%1.png").arg(width))),"First-open window capture failed.");
            need(editor->grab().save(out.filePath(QString("first-open-dock-%1.png").arg(width))),"First-open dock capture failed.");
            layouts.append(QJsonObject{{"window_width",window.width()},{"window_height",window.height()},{"device_pixel_ratio",window.devicePixelRatioF()},{"whole_graph_visible",true},{"unclipped_buttons",checked},{"visible_popover_entry",true},{"graph_scale",view->transform().m11()}});
        }
        const bool russian=UiPreferences::instance().effectiveLanguage()=="ru";
        need(UiPreferences::instance().translationsLoaded(),"Native language resource was not loaded.");
        need(editor->windowTitle()==(russian?QString::fromUtf8("Ноды освещения"):QString("Lighting nodes")),"Lighting editor locale was not applied.");
        need(model.nodeData(node("gain"),NodeRole::Caption).toString()==(russian?QString::fromUtf8("Умножение"):QString("Multiply")),"Node caption locale was not applied.");
        QFile layoutReceipt(out.filePath("layout-acceptance.json"));need(layoutReceipt.open(QIODevice::WriteOnly),"Layout receipt failed.");
        layoutReceipt.write(QJsonDocument(QJsonObject{{"revision",KRIV_REVISION},{"locale",UiPreferences::instance().effectiveLanguage()},{"display",qEnvironmentVariable("DISPLAY")},{"qt_platform",QGuiApplication::platformName()},{"layouts",layouts}}).toJson());layoutReceipt.close();
        window.resize(1400,1000);QTest::qWait(100);
        editor->frameGraph();QTest::qWait(50);
        for (auto id:model.allNodeIds()) {auto *n=scene->nodeGraphicsObject(id);need(view->viewport()->rect().contains(view->mapFromScene(n->mapToScene(n->boundingRect())).boundingRect()),"Narrow-to-wide framing clips a graph node.");}
        need(window.grab().save(out.filePath("narrow-to-wide.png")),"Narrow-to-wide capture failed.");
        if (qEnvironmentVariableIsSet("KRIV_LIGHT_LAYOUT_ONLY")) return 0;
        const auto initial=graphOf(doc);const auto index=doc.undo.index();
        const auto gid=node("gain");auto *graphic=scene->nodeGraphicsObject(gid);need(graphic->opacity()>.9 && graphic->boundingRect().width()>50,"Native node body is not visible.");const auto title=view->mapFromScene(graphic->scenePos()+QPointF(35,12));
        need(view->viewport()->rect().contains(title),"Gain node is outside native graph view.");
        QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,title);QTest::qWait(20);
        need(doc.undo.index()==index && graphOf(doc)==initial,"Selecting a node must not create an edit.");
        drag(view->viewport(),title,title+QPoint(55,24));
        need(graphOf(doc)!=initial && doc.undo.index()==index+1,"A real node drag must make exactly one document undo step.");const auto moved=graphOf(doc);
        QTest::mouseClick(qobject_cast<QToolButton *>(editor->findChild<QToolBar *>("light-graph-toolbar")->widgetForAction(undo)),Qt::LeftButton);QTest::qWait(40);need(graphOf(doc)==initial,"Global undo did not restore node position.");doc.undo.redo();QTest::qWait(40);need(graphOf(doc)==moved,"Redo did not restore node position.");
        auto *addGain=editor->findChild<QAction *>("light-graph-add-gain");
        auto *deleteNode=editor->findChild<QAction *>("light-graph-delete");
        need(addGain && deleteNode,"Node creation controls missing.");
        const auto beforeAdd=graphOf(doc);auto *addButton=editor->findChild<QToolButton *>("light-graph-add-menu");need(addButton,"Add menu missing.");
        bool addedByMenu=false;QTimer::singleShot(70,addButton,[&]{auto *menu=addButton->menu();if(menu && menu->isVisible()){addedByMenu=true;QTest::mouseClick(menu,Qt::LeftButton,Qt::NoModifier,menu->actionGeometry(addGain).center());}if(menu && menu->isVisible())menu->close();});
        QTest::mouseClick(addButton,Qt::LeftButton);QTest::qWait(40);need(addedByMenu,"Actual Add menu did not open.");
        need(graphOf(doc)["nodes"].toArray().size()==beforeAdd["nodes"].toArray().size()+1,"Add gain did not create a node.");
        const auto furniture=doc.objects();
        if (!furniture.isEmpty()) doc.select(furniture[0].toObject()["id"].toString());
        view->setFocus();QTest::keyClick(view,Qt::Key_Delete);QTest::qWait(30);
        need(doc.objects()==furniture,"Delete in the node canvas deleted scene furniture.");
        need(graphOf(doc)==beforeAdd,"Delete selected new node changed unrelated graph data.");
        undo->trigger();QTest::qWait(20);need(graphOf(doc)["nodes"].toArray().size()==beforeAdd["nodes"].toArray().size()+1,"Undo did not restore deleted node.");
        undo->trigger();QTest::qWait(20);need(graphOf(doc)==beforeAdd,"Undo did not restore graph before add.");
        scene->clearSelection();view->setFocus();QTest::keyClick(view,Qt::Key_Delete);QTest::qWait(20);
        need(graphOf(doc)==beforeAdd && doc.objects()==furniture,"Delete without a node selection changed the scene or graph.");doc.select({});
        auto set=[&](const QString &id,QDoubleSpinBox *spin,double value) {
            combo->setCurrentIndex(combo->findData(id));
            auto *embedded=model.nodeData(node(id),NodeRole::Widget).value<QWidget *>();
            need(embedded,"The selected node has no live embedded widget.");
            spin=embedded->findChild<QDoubleSpinBox *>(id=="temperature"?"node-inline-kelvin":"node-inline-gain");
            need(spin && spin->isVisible() && spin->isEnabled(),"Live embedded value is missing or hidden.");spin->setFocus();QTest::keyClick(spin,Qt::Key_A,Qt::ControlModifier);QTest::keyClicks(spin,spin->locale().toString(value,'f',spin->decimals()));QTest::keyClick(spin,Qt::Key_Return);QTest::qWait(60);
        };
        set("gain",gain,.25);set("temperature",kelvin,3150);need(std::abs(evaluateLightGraph(doc.room()).gain-.25)<1e-6 && evaluateLightGraph(doc.room()).kelvin==3150,"Native parameters do not drive the shared evaluator.");
        combo->setCurrentIndex(combo->findData("gain"));
        auto *clamp=model.nodeData(gid,NodeRole::Widget).value<QWidget *>()->findChild<QCheckBox *>("node-inline-clamp");need(clamp && clamp->isEnabled(),"Gain Clamp control missing.");
        QTest::mouseClick(clamp,Qt::LeftButton,Qt::NoModifier,QPoint(7,clamp->height()/2));
        need(clamp->isChecked(),"Native Clamp indicator did not toggle.");set("gain",gain,2);
        need(evaluateLightGraph(doc.room()).gain==1,"Clamp did not cap gain at one.");
        undo->trigger();undo->trigger();QTest::qWait(30);need(evaluateLightGraph(doc.room()).gain==.25,"Undo did not restore pre-Clamp parameters.");
        auto port=[&](NodeId n,PortType type,PortIndex p) {return view->mapFromScene(scene->nodeGeometry().portScenePosition(n,type,p,scene->nodeGraphicsObject(n)->sceneTransform()));};
        editor->frameGraph();QTest::qWait(40);const auto oid=node("output"),sid=node("source"),tid=node("temperature");
        // Detach the power input, then connect a different compatible source.
        auto outputPort=port(oid,PortType::In,0);
        const auto beforeCable=graphOf(doc);window.grab().save(out.filePath("before-cable-debug.png"));
        drag(view->viewport(),outputPort,outputPort+QPoint(-170,0));
        QFile cableTrace(out.filePath("cable-trace.json"));if (cableTrace.open(QIODevice::WriteOnly)) cableTrace.write(QJsonDocument(QJsonObject{{"output_id",int(oid)},{"gain_id",int(gid)},{"port_x",outputPort.x()},{"port_y",outputPort.y()},{"viewport_width",view->viewport()->width()},{"viewport_height",view->viewport()->height()},{"before",beforeCable},{"after",graphOf(doc)}}).toJson());
        need(!graphOf(doc)["links"].toObject().contains("output"),"Dragging input cable away did not disconnect it.");const auto detached=graphOf(doc);const auto invalidIndex=doc.undo.index();
        need(!model.connectionPossible({tid,0,oid,0}) && !model.connectionPossible({gid,0,gid,0}),"Type mismatch or self-cycle accepted.");
        drag(view->viewport(),port(tid,PortType::Out,0),port(oid,PortType::In,0));need(graphOf(doc)==detached && doc.undo.index()==invalidIndex,"Invalid colour-to-power drag modified the document.");
        drag(view->viewport(),port(sid,PortType::Out,0),port(oid,PortType::In,0));need(graphOf(doc)["links"].toObject()["output"]=="source" && evaluateLightGraph(doc.room()).gain==1,"Compatible source bypass did not apply.");
        view->setFocus();QTest::keyClick(view,Qt::Key_Z,Qt::ControlModifier);QTest::qWait(40);need(graphOf(doc)==detached,"Keyboard Undo in graph did not use the document history.");undo->trigger();QTest::qWait(40);need(graphOf(doc)["links"].toObject()["output"]=="gain","Second Undo did not restore original connection.");
        const auto beforeFold=graphOf(doc);auto fold=[&] {
            const auto p=view->mapFromScene(scene->nodeGraphicsObject(gid)->scenePos()+QPointF(12,14));
            QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,p);QTest::qWait(60);
        };
        fold();need(model.nodeData(gid,NodeRole::InternalData).value<QJsonObject>()["collapsed"].toBool(),"Header arrow did not collapse the node.");
        need(!model.nodeData(gid,NodeRole::Widget).value<QWidget *>()->isVisible(),"Collapsed node still shows its embedded controls.");
        need(scene->nodeGeometry().size(gid).height()<=40 && evaluateLightGraph(doc.room()).gain==.25,"Collapse changed lighting or did not compact the card.");
        undo->trigger();QTest::qWait(60);need(graphOf(doc)==beforeFold,"Undo did not restore the expanded node.");doc.undo.redo();QTest::qWait(60);
        const auto folded=graphOf(doc);const auto foldedPath=out.filePath("collapsed-roundtrip.kriv");
        need(window.savePath(foldedPath) && window.openPath(foldedPath),"Collapsed graph save/reopen failed.");QTest::qWait(80);
        need(graphOf(doc)==folded && !model.nodeData(gid,NodeRole::Widget).value<QWidget *>()->isVisible(),"Reopen lost collapsed state.");
        need(editor->grab().save(out.filePath("native-light-collapsed.png")),"Could not capture collapsed node.");
        fold();need(!model.nodeData(gid,NodeRole::InternalData).value<QJsonObject>()["collapsed"].toBool(),"Header arrow did not expand the saved node.");

        const auto saved=graphOf(doc);const auto path=out.absoluteFilePath("native-light-roundtrip.kriv");need(window.savePath(path) && window.openPath(path),"Save/reopen failed.");QTest::qWait(60);need(graphOf(doc)==saved,"Save/reopen lost node positions, parameters or links.");
        const auto selectionIndex=doc.undo.index();
        const auto activeTitle=view->mapFromScene(scene->nodeGraphicsObject(gid)->scenePos()+QPointF(40,14));
        QTest::mouseClick(view->viewport(),Qt::LeftButton,Qt::NoModifier,activeTitle);QTest::qWait(40);
        need(scene->nodeGraphicsObject(gid)->isSelected() && doc.undo.index()==selectionIndex,"Active node selection must be visible without editing the document.");
        editor->frameGraph();QTest::qWait(40);need(window.grab().save(out.filePath("native-light-editor.png")),"Could not capture real Qt editor window.");
        need(editor->grab().save(out.filePath("native-light-dock.png")),"Could not capture actual native node dock.");
        auto render=[&](const QString &name) {
            auto *action=window.findChild<QAction *>("final-render");need(action,"Native final-render menu missing.");action->trigger();QTest::qWait(60);
            auto *dialog=window.findChild<FinalRenderDialog *>("final-render-dialog");need(dialog && dialog->isVisible(),"Native final renderer did not open.");
            dialog->findChild<QLineEdit *>("render-output")->setText(out.absoluteFilePath(name+".png"));
            dialog->findChild<QSpinBox *>("render-width")->setValue(384);dialog->findChild<QSpinBox *>("render-height")->setValue(256);
            dialog->findChild<QSpinBox *>("render-samples")->setValue(16);dialog->findChild<QSpinBox *>("render-threads")->setValue(2);
            QSignalSpy done(dialog,&FinalRenderDialog::completed);QTest::mouseClick(dialog->findChild<QPushButton *>("render-start"),Qt::LeftButton);
            need(until([&]{return !done.empty();}),"Standalone CPU final render timed out.");need(done[0][0].toBool(),qPrintable(dialog->findChild<QLabel *>("render-status")->text()));
            if (name=="final-warm") need(dialog->grab().save(out.filePath("native-final-render.png")),"Could not capture native render dialog.");
            const QImage image(out.filePath(name+".png"));need(!image.isNull(),"Final renderer did not write PNG.");dialog->reject();QTest::qWait(40);return image;
        };
        set("gain",gain,0);const auto darkView=window.viewport()->grabFramebuffer();need(darkView.save(out.filePath("viewport-key-off.png")),"Viewport key-off capture failed.");const auto darkFinal=render("final-key-off");
        set("gain",gain,1);const auto warmView=window.viewport()->grabFramebuffer();need(warmView.save(out.filePath("viewport-warm.png")),"Viewport warm capture failed.");const auto warmFinal=render("final-warm");
        set("temperature",kelvin,8500);const auto coolView=window.viewport()->grabFramebuffer();need(coolView.save(out.filePath("viewport-cool.png")),"Viewport cool capture failed.");const auto coolFinal=render("final-cool");
        const double vi=difference(darkView,warmView),vc=difference(warmView,coolView),fi=difference(darkFinal,warmFinal),fc=difference(warmFinal,coolFinal);
        need(vi>.3 && vc>.3 && fi>.3 && fc>.3,"Intensity or temperature has no visible effect in viewport/final rendering.");
        need(window.viewport()->exportCycles(out.filePath("same-lightgraph.xml"),{384,256},nullptr),"Could not export shared LightGraph Cycles scene.");
        need(window.grab().save(out.filePath("native-light-editor-cool.png")),"Could not capture final native editor window.");
        need(window.savePath(out.filePath("native-light-cool.kriv")),"Final graph save failed.");
        QFile receipt(out.filePath("light-node-acceptance.json"));need(receipt.open(QIODevice::WriteOnly),"Evidence receipt write failed.");
        receipt.write(QJsonDocument(QJsonObject{{"revision",KRIV_REVISION},{"locale",UiPreferences::instance().effectiveLanguage()},{"source","public synthetic assets/demo.kriv"},{"node_component","QtNodes a3f11b9bc41785cac65d7b1e4fdea7828a501199"},{"menu_shortcut",true},{"properties_entry",true},{"real_node_drag_one_undo_step",true},{"typed_reconnect_and_invalid_drop",true},{"document_keyboard_undo",true},{"save_reopen_exact_graph",true},{"shared_evaluator",true},{"embedded_live_values",true},{"graph_delete_preserves_furniture",true},{"collapse_undo_save_reopen",true},{"display",qEnvironmentVariable("DISPLAY")},{"qt_platform",QGuiApplication::platformName()},{"add_delete_undo",true},{"clamp_and_undo",true},{"selection_is_not_an_edit",true},{"node_bodies_visible",true},{"viewport_intensity_mean_pixel_delta",vi},{"viewport_temperature_mean_pixel_delta",vc},{"cycles_intensity_mean_pixel_delta",fi},{"cycles_temperature_mean_pixel_delta",fc},{"runtime","Native Qt/C++ and standalone Cycles CPU; no Blender/Python"}}).toJson());
        qInfo("PASS native light nodes: menu, properties, drag, typed sockets, document Undo, save/reopen, viewport and real CPU final-render changes.");return 0;
    } catch (const std::exception &error) {
        QFile failure(QDir(destination).filePath("failure.txt"));
        if (failure.open(QIODevice::WriteOnly)) failure.write(error.what());
        window.grab().save(QDir(destination).filePath("failed-native-window.png"));
        qCritical("Native light node acceptance: %s",error.what());return 1;
    }
}
}
