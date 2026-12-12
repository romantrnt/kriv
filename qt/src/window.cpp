#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"

#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDrag>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace kriv {
namespace {
class CatalogList final : public QListWidget {
public:
    explicit CatalogList(QWidget *parent) : QListWidget(parent) {
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::CopyAction);
        setIconSize(QSize(28,23));
        setUniformItemSizes(true);
        for (const auto &entry : catalog()) {
            auto *item=new QListWidgetItem(QIcon(":/assets/icons/"+QString(entry.kind)+".svg"),entry.label,this);
            item->setData(Qt::UserRole,entry.kind);
            item->setToolTip(QString("%1 × %2 m").arg(entry.width,0,'f',2).arg(entry.depth,0,'f',2));
        }
    }
protected:
    void startDrag(Qt::DropActions) override {
        auto *item=currentItem();
        if (!item) return;
        auto *drag=new QDrag(this);
        auto *data=new QMimeData;
        data->setData(FurnitureMime,item->data(Qt::UserRole).toString().toUtf8());
        drag->setMimeData(data);
        drag->setPixmap(item->icon().pixmap(34,27));
        drag->setHotSpot(QPoint(17,13));
        drag->exec(Qt::CopyAction);
    }
};

enum class Glyph { Pointer, Outline, Partition, Fit, Library, Properties, Plan, Cube, Wireframe, Solid, Material, Rendered, Section };
QIcon toolIcon(Glyph glyph) {
    QIcon icon;
    for (const auto mode : {QIcon::Normal,QIcon::Disabled}) {
        for (const int scale : {1,2}) {
            QPixmap pixmap(24*scale,24*scale);
            pixmap.setDevicePixelRatio(scale);
            pixmap.fill(Qt::transparent);
            QPainter p(&pixmap);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QApplication::palette().color(mode==QIcon::Normal?QPalette::Active:QPalette::Disabled,
                                                        QPalette::ButtonText),1.45,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            auto poly=[&](std::initializer_list<QPointF> points) { p.drawPolyline(QPolygonF(points)); };
            switch (glyph) {
            case Glyph::Pointer:
                poly({{7,4},{7,18},{11,14},{15,19},{17,17},{13,12},{19,11},{7,4}});
                break;
            case Glyph::Outline:
                poly({{5,18},{5,6},{18,6},{18,13},{13,13},{13,18},{5,18}});
                for (const QPointF pt : {QPointF(5,6),QPointF(18,6),QPointF(13,18)})
                    p.drawRect(QRectF(pt-QPointF(1,1),QSizeF(2,2)));
                break;
            case Glyph::Partition:
                p.drawRect(QRectF(5,5,14,14)); p.drawLine(5,12,19,12); break;
            case Glyph::Fit:
                poly({{5,9},{5,5},{9,5}}); poly({{19,9},{19,5},{15,5}});
                poly({{5,15},{5,19},{9,19}}); poly({{19,15},{19,19},{15,19}});
                p.drawEllipse(QPointF(12,12),2.1,2.1);
                break;
            case Glyph::Library:
                p.drawRect(QRectF(4,7,16,12)); p.drawLine(4,11,20,11); p.drawLine(10,14,14,14); break;
            case Glyph::Properties:
                p.drawLine(5,7,19,7); p.drawLine(5,12,19,12); p.drawLine(5,17,19,17);
                p.setBrush(QApplication::palette().window());
                p.drawEllipse(QPointF(9,7),1.9,1.9); p.drawEllipse(QPointF(15,12),1.9,1.9);
                p.drawEllipse(QPointF(10,17),1.9,1.9);
                break;
            case Glyph::Plan:
                poly({{5,5},{19,5},{19,19},{5,19},{5,5}}); poly({{13,5},{13,12},{19,12}}); break;
            case Glyph::Cube:
                poly({{12,4},{20,8.5},{20,16},{12,20.5},{4,16},{4,8.5},{12,4}});
                poly({{4,8.5},{12,13},{20,8.5}}); p.drawLine(12,13,12,20);
                break;
            case Glyph::Wireframe:
                p.drawEllipse(QRectF(4,4,16,16));
                p.drawEllipse(QRectF(8.5,4,7,16));
                p.drawEllipse(QRectF(4,9,16,6));
                break;
            case Glyph::Solid:
                p.setBrush(p.pen().color());
                p.drawEllipse(QRectF(4,4,16,16));
                break;
            case Glyph::Material: {
                QPainterPath disc;
                disc.addEllipse(QRectF(4,4,16,16));
                p.save();
                p.setClipPath(disc);
                p.setPen(Qt::NoPen);
                const auto foreground=QApplication::palette().color(QPalette::ButtonText);
                for (int y=4;y<20;y+=4) for (int x=4;x<20;x+=4)
                    if ((x/4+y/4)%2==0) p.fillRect(x,y,4,4,foreground);
                p.restore();
                p.drawPath(disc);
                break;
            }
            case Glyph::Rendered: {
                const auto rim=p.pen().color();
                QRadialGradient sphere(QPointF(8.5,8),13.0);
                sphere.setColorAt(0,rim);
                sphere.setColorAt(.4,rim);
                auto edge=rim;
                edge.setAlphaF(.25);
                sphere.setColorAt(1,edge);
                p.setBrush(sphere);
                p.drawEllipse(QRectF(4,4,16,16));
                p.setBrush(Qt::NoBrush);
                p.drawArc(QRectF(7,7,10,10),35*16,85*16);
                break;
            }
            case Glyph::Section:
                p.drawRect(QRectF(5,5,14,14));
                p.drawLine(3,18,21,6);
                break;
            }
            p.end();
            icon.addPixmap(pixmap,mode);
        }
    }
    return icon;
}
}

Window::Window(QWidget *parent) : QMainWindow(parent),m_document(this) {
    setObjectName("kriv");
    setWindowIcon(QIcon(":/assets/branding/kriv-mark.svg"));
    setDockOptions(AnimatedDocks|AllowTabbedDocks);
    resize(1260,820);
    setMinimumSize(620,420);
    m_plan=new Plan(m_document,this);
    m_viewportPage=new QWidget(this);
    m_viewport=new Viewport(m_document,m_viewportPage);
    auto *viewportLayout=new QGridLayout(m_viewportPage);
    viewportLayout->setContentsMargins(0,0,0,0);
    viewportLayout->addWidget(m_viewport,0,0);
    m_stack=new QStackedWidget(this);
    m_stack->addWidget(m_plan);
    m_stack->addWidget(m_viewportPage);
    setCentralWidget(m_stack);
    buildLibrary();
    buildProperties();
    buildOutliner();
    actions();
    m_summary=new QLabel(this);
    m_coordinate=new QLabel(this);
    m_coordinate->setMinimumWidth(122);
    m_coordinate->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    statusBar()->addPermanentWidget(m_summary);
    statusBar()->addPermanentWidget(m_coordinate);
    auto display=[this](const QString &message){statusBar()->showMessage(message,4500);};
    connect(m_plan,&Plan::notice,this,display);
    connect(m_viewport,&Viewport::notice,this,display);
    connect(m_plan,&Plan::coordinate,this,[this](QPointF point){
        m_coordinate->setText(QString("%1, %2 m").arg(point.x(),0,'f',2).arg(point.y(),0,'f',2));
    });
    connect(m_plan,&Plan::sketchReady,this,[this](const QPolygonF &polygon){
        QString error;
        if (m_document.newRoom(polygon,&error)) {
            m_plan->drawRoom(false);
            m_selectAction->setChecked(true);
            statusBar()->showMessage("Outline closed.",2400);
        } else statusBar()->showMessage(error,4500);
    });
    connect(m_plan,&Plan::openingEdit,this,&Window::editOpening);
    connect(m_plan,&Plan::sketchCanceled,this,[this]{m_selectAction->setChecked(true);});
    connect(&m_document,&Document::changed,this,&Window::setSummary);
    connect(&m_document,&Document::replaced,this,[this] {m_graphWatching=false;});
    connect(&m_document,&Document::selectionChanged,this,[this] {updateProperties(); syncOutliner();});
    connect(&m_document.undo,&QUndoStack::cleanChanged,this,[this]{setWindowModified(m_document.dirty());});
}
void Window::actions() {
    auto *file=menuBar()->addMenu("&File");
    auto *edit=menuBar()->addMenu("&Edit");
    auto *view=menuBar()->addMenu("&View");
    auto *insert=menuBar()->addMenu("&Insert");
    auto *checks=menuBar()->addMenu("&Check");
    auto *help=menuBar()->addMenu("&Help");
    m_toolbar=addToolBar("Tools");
    m_toolbar->setObjectName("tools");
    m_toolbar->setMovable(false);
    m_toolbar->setFloatable(false);
    m_toolbar->setIconSize(QSize(21,21));
    auto *newRoom=file->addAction("&New room",QKeySequence::New,this,[this]{startSketch(false);});
    newRoom->setStatusTip("Create a plan from wall corners");
    file->addAction("&Open…",QKeySequence::Open,this,&Window::openDialog);
    file->addAction("&Save",QKeySequence::Save,this,[this]{save();});
    file->addAction("Save &As…",QKeySequence::SaveAs,this,[this]{save(true);});
    file->addSeparator();
    file->addAction("Import furniture GLB…",this,&Window::importFurniture);
    file->addAction("Export Blender scene…",this,&Window::exportBlender);
    file->addSeparator();
    auto *example=file->addAction("Open &example",this,[this]{openPath(":/assets/demo.kriv");});
    example->setObjectName("open-example");
    file->addSeparator();
    file->addAction("&Quit",QKeySequence::Quit,this,&Window::close);
    auto *undo=m_document.undo.createUndoAction(this,"&Undo");
    auto *redo=m_document.undo.createRedoAction(this,"&Redo");
    undo->setShortcuts(QKeySequence::Undo); redo->setShortcuts(QKeySequence::Redo);
    undo->setObjectName("edit-undo"); redo->setObjectName("edit-redo");
    edit->addAction(undo); edit->addAction(redo);
    edit->addSeparator();
    auto *transformAction=edit->addAction("Exact transform…",QKeySequence("T"),this,&Window::transformFurniture);
    transformAction->setObjectName("exact-transform");
    transformAction->setIcon(toolIcon(Glyph::Cube));
    edit->addAction("Delete selection",QKeySequence::Delete,&m_document,&Document::removeSelection);

    auto *group=new QActionGroup(this);
    group->setExclusive(true);
    m_selectAction=m_toolbar->addAction(toolIcon(Glyph::Pointer),"Select");
    m_drawAction=m_toolbar->addAction(toolIcon(Glyph::Outline),"Draw room");
    m_partitionAction=m_toolbar->addAction(toolIcon(Glyph::Partition),"Draw partition");
    for (auto *action : {m_selectAction,m_drawAction,m_partitionAction}) {
        action->setCheckable(true); group->addAction(action); insert->addAction(action);
    }
    m_selectAction->setChecked(true);
    m_selectAction->setShortcut(QKeySequence("V"));
    m_drawAction->setShortcut(QKeySequence("D"));
    m_partitionAction->setShortcut(QKeySequence("P"));
    connect(m_selectAction,&QAction::triggered,this,[this]{m_plan->drawRoom(false);});
    connect(m_drawAction,&QAction::triggered,this,[this]{startSketch(false);});
    connect(m_partitionAction,&QAction::triggered,this,[this]{startSketch(true);});

    insert->addSeparator();
    auto *door=insert->addAction("Door opening",QKeySequence("O"),this,[this]{setViewMode(ViewMode::Plan);m_plan->armOpening(false);});
    door->setObjectName("insert-door");
    insert->addAction("Window opening",QKeySequence("Shift+O"),this,[this]{setViewMode(ViewMode::Plan);m_plan->armOpening(true);});
    auto *measure=insert->addAction("Assign measurement…",QKeySequence("M"),this,&Window::assignMeasurement);
    measure->setObjectName("assign-measurement");
    auto *sweep=checks->addAction("Door sweep",QKeySequence("Shift+D"),this,&Window::showDoorSweep);
    sweep->setObjectName("check-door-sweep");
    auto *passage=checks->addAction("Passage width…",QKeySequence("Shift+P"),this,&Window::showWalkable);
    passage->setObjectName("check-passage");

    m_toolbar->addSeparator();
    auto *fit=m_toolbar->addAction(toolIcon(Glyph::Fit),"Fit room",this,[this]{m_plan->fit();m_viewport->fit();});
    fit->setShortcut(QKeySequence("F"));
    view->addAction(fit);
    view->addAction("Frame selection",QKeySequence("."),this,[this] {
        if (m_mode==ViewMode::Plan) m_plan->frameSelection();
        else m_viewport->frameSelection();
    });
    m_toolbar->addSeparator();

    m_swapView=m_toolbar->addAction(toolIcon(Glyph::Cube),"Return to 3D");
    m_swapView->setObjectName("swap-plan-3d");
    connect(m_swapView,&QAction::triggered,this,[this]{
        setViewMode(m_mode==ViewMode::Plan?m_last3D:ViewMode::Plan);
    });
    auto *planAction=view->addAction("Plan",QKeySequence("1"),this,[this]{setViewMode(ViewMode::Plan);});
    planAction->setObjectName("view-plan");
    view->addAction("Return to 3D",QKeySequence("Ctrl+1"),this,[this]{setViewMode(m_last3D);});
    auto *shading=view->addMenu("Viewport shading");
    auto *group3D=new QActionGroup(this);
    m_shadingControls=new QWidget(m_viewportPage);
    m_shadingControls->setObjectName("viewport-shading");
    auto *row=new QHBoxLayout(m_shadingControls);
    row->setSpacing(2);
    row->setContentsMargins(4,4,4,4);
    const auto addShading=[&](ViewMode mode,const QString &label,const char *name,Glyph glyph,const char *shortcut){
        auto *action=shading->addAction(toolIcon(glyph),label);
        action->setCheckable(true);
        action->setObjectName(name);
        if (*shortcut) action->setShortcut(QKeySequence(shortcut));
        m_modes.append(action);
        group3D->addAction(action);
        connect(action,&QAction::triggered,this,[this,mode]{setViewMode(mode);});
        auto *button=new QToolButton(m_shadingControls);
        button->setDefaultAction(action);
        button->setAccessibleName(label);
        button->setIconSize({20,20});
        button->setFixedSize(28,28);
        row->addWidget(button);
    };
    addShading(ViewMode::Wireframe,"Wireframe","view-wireframe",Glyph::Wireframe,"4");
    addShading(ViewMode::Solid,"Solid","view-solid",Glyph::Solid,"2");
    addShading(ViewMode::MaterialPreview,"Material Preview","view-material",Glyph::Material,"5");
    addShading(ViewMode::Rendered,"Rendered","view-rendered",Glyph::Rendered,"3");
    m_modes[1]->setChecked(true);
    auto *shadingOptions=new QMenu(m_shadingControls);
    auto *optionsButton=new QToolButton(m_shadingControls);
    optionsButton->setObjectName("viewport-shading-settings");
    optionsButton->setAccessibleName("Viewport shading settings");
    optionsButton->setToolTip("Viewport shading settings");
    optionsButton->setArrowType(Qt::DownArrow);
    optionsButton->setPopupMode(QToolButton::InstantPopup);
    optionsButton->setMenu(shadingOptions);
    optionsButton->setFixedSize(22,28);
    optionsButton->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    row->addWidget(optionsButton);
    auto *viewportLayout=static_cast<QGridLayout *>(m_viewportPage->layout());
    viewportLayout->addWidget(m_shadingControls,0,0,Qt::AlignRight|Qt::AlignTop);
    m_shadingControls->raise();
    view->addSeparator();
    auto *grid=view->addAction("Grid");
    grid->setCheckable(true);
    grid->setChecked(true);
    connect(grid,&QAction::toggled,m_plan,&Plan::showGrid);
    m_toolbar->addSeparator();
    auto *library=m_library->toggleViewAction();
    library->setText("Furniture library"); library->setIcon(toolIcon(Glyph::Library)); library->setShortcut(QKeySequence("L"));
    auto *properties=m_properties->toggleViewAction();
    properties->setText("Properties"); properties->setIcon(toolIcon(Glyph::Properties)); properties->setShortcuts({QKeySequence("N"),QKeySequence("I")});
    m_toolbar->addAction(library); m_toolbar->addAction(properties);
    view->addAction(library); view->addAction(properties);
    auto *section=view->addAction("Section plane…",QKeySequence("Shift+C"),this,&Window::editSection);
    section->setObjectName("section-plane");
    auto *lightGraph=view->addAction("Lighting graph in Blender…",QKeySequence("Shift+L"),this,&Window::openLightGraph);
    shadingOptions->addAction(fit);
    shadingOptions->addAction(section);
    shadingOptions->addAction(lightGraph);
    auto *outliner=m_outliner->toggleViewAction();
    outliner->setShortcut(QKeySequence("Alt+O"));
    view->addAction(outliner);
    auto *strip=new QWidget(m_viewportPage);
    strip->setObjectName("viewport-toolbar");
    auto *left=new QVBoxLayout(strip);
    left->setContentsMargins(4,4,4,4);
    left->setSpacing(2);
    auto *transform=findChild<QAction *>("exact-transform");
    section->setIcon(toolIcon(Glyph::Section));
    for (auto *action : {fit,transform,section,properties}) {
        auto *button=new QToolButton(strip);
        button->setDefaultAction(action);
        button->setIconSize({19,19});
        button->setFixedSize(29,28);
        left->addWidget(button);
    }
    viewportLayout->addWidget(strip,0,0,Qt::AlignLeft|Qt::AlignTop);
    strip->raise();
    auto *tools=view->addAction("Toolbar",QKeySequence("Shift+T"),this,[strip](bool enabled){strip->setVisible(enabled);});
    tools->setCheckable(true);
    tools->setChecked(true);
    addCadActions(file,insert);
    help->addAction("Controls",this,[this] {
        QMessageBox::information(this,"kriv controls",
            "1 opens Plan, Ctrl+1 returns to 3D. Choose viewport shading at the top right. F fits the room.\n"
            "Plan: scroll to zoom, right or middle drag to pan. Click a dimension to edit in millimetres.\n"
            "D draws a room. P draws a partition. Shift holds the sketch square. Enter closes a room.\n"
            "L opens furniture. Drag furniture directly onto either canvas. N opens properties. Alt+O opens the Outliner.\n"
            "3D: click to select, left drag moves furniture, right drag orbits, middle drag pans.");
    });
}
void Window::buildLibrary() {
    m_library=new QDockWidget("Furniture library",this);
    m_library->setObjectName("library");
    m_library->setAllowedAreas(Qt::LeftDockWidgetArea|Qt::RightDockWidgetArea);
    auto *content=new QWidget(m_library);
    auto *layout=new QVBoxLayout(content);
    layout->setContentsMargins(7,7,7,7);
    auto *search=new QLineEdit(content);
    search->setPlaceholderText("Find furniture");
    search->setClearButtonEnabled(true);
    layout->addWidget(search);
    m_catalog=new CatalogList(content);
    m_catalog->setObjectName("catalog-list");
    layout->addWidget(m_catalog);
    connect(search,&QLineEdit::textChanged,this,[this](const QString &filter){
        for (int i=0;i<m_catalog->count();++i) {
            auto *item=m_catalog->item(i); item->setHidden(!item->text().contains(filter,Qt::CaseInsensitive));
        }
    });
    m_library->setWidget(content);
    addDockWidget(Qt::LeftDockWidgetArea,m_library);
    content->setMinimumWidth(172);
    m_library->hide();
}
bool Window::openPath(const QString &path) {
    if (!canReplace()) return false;
    QString error;
    QElapsedTimer timer; timer.start();
    if (!m_document.load(path,&error)) {
        QMessageBox::warning(this,"Open document",error);
        return false;
    }
    removeRecovery();
    m_lastOpenMs=timer.elapsed();
    m_plan->drawRoom(false);
    m_selectAction->setChecked(true);
    m_plan->fit(); m_viewport->fit();
    return true;
}
void Window::openDialog() {
    const auto path=QFileDialog::getOpenFileName(this,"Open document",{},"kriv documents (*.kriv);;All files (*)");
    if (!path.isEmpty()) openPath(path);
}
bool Window::savePath(const QString &path) {
    QString error;
    QElapsedTimer timer; timer.start();
    if (!m_document.save(path,&error)) {
        QMessageBox::warning(this,"Save room",error);
        return false;
    }
    removeRecovery();
    m_lastSaveMs=timer.elapsed();
    statusBar()->showMessage("Saved "+QFileInfo(path).fileName(),3200);
    return true;
}
bool Window::save(bool choosePath) {
    auto path=m_document.path();
    if (path.isEmpty() || choosePath)
        path=QFileDialog::getSaveFileName(this,"Save room",m_document.name()+".kriv","kriv rooms (*.kriv)");
    if (path.isEmpty()) return false;
    if (!path.endsWith(".kriv",Qt::CaseInsensitive)) path+=".kriv";
    return savePath(path);
}
bool Window::canReplace() {
    if (!m_document.dirty()) return true;
    const auto choice=QMessageBox::warning(this,"Unsaved room","Save changes to “"+m_document.name()+"”?",
        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
    return choice==QMessageBox::Discard || (choice==QMessageBox::Save && save());
}
void Window::closeEvent(QCloseEvent *event) {
    if (canReplace()) { removeRecovery(); event->accept(); } else event->ignore();
}
void Window::setViewMode(ViewMode mode) {
    m_mode=mode;
    const auto isPlan=mode==ViewMode::Plan;
    m_swapView->setText(isPlan?"Return to 3D":"Plan");
    m_swapView->setIcon(toolIcon(isPlan?Glyph::Cube:Glyph::Plan));
    if (isPlan) {
        m_stack->setCurrentWidget(m_plan);
        m_plan->setFocus();
    } else {
        m_last3D=mode;
        const int index=mode==ViewMode::Wireframe?0:mode==ViewMode::Solid?1:mode==ViewMode::MaterialPreview?2:3;
        m_modes[index]->setChecked(true);
        m_viewport->setShading(mode);
        m_stack->setCurrentWidget(m_viewportPage);
        m_viewport->setFocus();
    }
}
void Window::startSketch(bool partition) {
    const bool emptyModel=m_document.data().value("version").toInt()==2 && outline(m_document.room()).isEmpty();
    if (!partition && !emptyModel && !canReplace()) { m_selectAction->setChecked(true); return; }
    setViewMode(ViewMode::Plan);
    if (partition) {
        m_partitionAction->setChecked(true);
        m_plan->drawPartition();
    } else {
        m_drawAction->setChecked(true);
        m_plan->drawRoom(true);
    }
}
void Window::setSummary() {
    const auto filled=finishedArea(m_document.room());
    setWindowTitle(m_document.name()+"[*] — kriv");
    setWindowModified(m_document.dirty());
    if (outline(m_document.room()).isEmpty()) {
        const auto count=m_document.objects().size();
        m_summary->setText(count==1?"1 object":QString("%1 objects").arg(count));
        return;
    }
    const auto count=m_document.objects().size();
    m_summary->setText(QString("%1 m² finished   ·   %2")
                       .arg(filled,0,'f',2).arg(count==1?"1 object":QString("%1 objects").arg(count)));
    updateProperties();
    rebuildOutliner();
}
}
