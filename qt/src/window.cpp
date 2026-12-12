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
#include <QGroupBox>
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

enum class Glyph { Pointer, Outline, Partition, Fit, Library, Properties, Plan, Solid, Rendered };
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
            case Glyph::Solid:
            case Glyph::Rendered:
                poly({{12,4},{20,8.5},{20,16},{12,20.5},{4,16},{4,8.5},{12,4}});
                poly({{4,8.5},{12,13},{20,8.5}}); p.drawLine(12,13,12,20);
                if (glyph==Glyph::Rendered) {
                    p.drawLine(16,14,18,13); p.drawLine(16,17,18,16);
                }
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
    m_viewport=new Viewport(m_document,this);
    m_stack=new QStackedWidget(this);
    m_stack->addWidget(m_plan);
    m_stack->addWidget(m_viewport);
    setCentralWidget(m_stack);
    buildLibrary();
    buildProperties();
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
    connect(&m_document,&Document::selectionChanged,this,&Window::updateProperties);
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
    edit->addAction("Exact transform…",QKeySequence("T"),this,&Window::transformFurniture);
    edit->addAction("Delete furniture",QKeySequence::Delete,&m_document,&Document::removeSelection);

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
    m_toolbar->addSeparator();

    m_viewSwitch=new QComboBox(m_toolbar);
    m_viewSwitch->setObjectName("view-switch");
    m_viewSwitch->setAccessibleName("Drawing or 3D presentation");
    m_viewSwitch->setMinimumContentsLength(10);
    m_viewSwitch->addItem(toolIcon(Glyph::Plan),"Plan");
    m_viewSwitch->addItem(toolIcon(Glyph::Solid),"Solid");
    m_viewSwitch->addItem(toolIcon(Glyph::Rendered),"Rendered");
    m_toolbar->addWidget(m_viewSwitch);
    connect(m_viewSwitch,&QComboBox::currentIndexChanged,this,[this](int index){setViewMode(ViewMode(index));});
    for (int i=0;i<3;++i) {
        auto *action=view->addAction(m_viewSwitch->itemText(i),this,[this,i]{setViewMode(ViewMode(i));});
        action->setShortcut(QKeySequence(QString::number(i+1)));
    }
    view->addSeparator();
    auto *grid=view->addAction("Grid");
    grid->setCheckable(true);
    grid->setChecked(true);
    connect(grid,&QAction::toggled,m_plan,&Plan::showGrid);
    m_toolbar->addSeparator();
    auto *library=m_library->toggleViewAction();
    library->setText("Furniture library"); library->setIcon(toolIcon(Glyph::Library)); library->setShortcut(QKeySequence("L"));
    auto *properties=m_properties->toggleViewAction();
    properties->setText("Properties"); properties->setIcon(toolIcon(Glyph::Properties)); properties->setShortcut(QKeySequence("I"));
    m_toolbar->addAction(library); m_toolbar->addAction(properties);
    view->addAction(library); view->addAction(properties);
    auto *section=view->addAction("Section plane…",QKeySequence("Shift+C"),this,&Window::editSection);
    section->setObjectName("section-plane");
    view->addAction("Lighting graph in Blender…",QKeySequence("Shift+L"),this,&Window::openLightGraph);
    help->addAction("Controls",this,[this] {
        QMessageBox::information(this,"kriv controls",
            "1 / 2 / 3 change view. F fits the room among all three views.\n"
            "Plan: scroll to zoom, right or middle drag to pan. Click a dimension to edit in millimetres.\n"
            "D draws a room. P draws a partition. Shift holds the sketch square. Enter closes a room.\n"
            "L opens furniture. Drag furniture directly onto either canvas. I opens properties.\n"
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
void Window::buildProperties() {
    m_properties=new QDockWidget("Properties",this);
    m_properties->setObjectName("properties");
    m_properties->setAllowedAreas(Qt::LeftDockWidgetArea|Qt::RightDockWidgetArea);
    auto *content=new QWidget(m_properties);
    auto *layout=new QVBoxLayout(content);
    auto *context=new QGroupBox("Selection",content);
    auto *selected=new QVBoxLayout(context);
    m_inspectorName=new QLabel(context);
    m_inspectorDetails=new QLabel(context);
    m_inspectorDetails->setWordWrap(true);
    selected->addWidget(m_inspectorName); selected->addWidget(m_inspectorDetails);
    layout->addWidget(context);
    auto *room=new QGroupBox("Room",content);
    auto *form=new QFormLayout(room);
    m_thickness=new QDoubleSpinBox(room);
    m_thickness->setObjectName("wall-thickness");
    m_thickness->setRange(60,500);
    m_thickness->setSuffix(" mm");
    m_thickness->setDecimals(0);
    m_thickness->setSingleStep(10);
    m_thickness->setKeyboardTracking(false);
    form->addRow("Wall thickness",m_thickness);
    m_lighting=new QComboBox(room);
    m_lighting->setObjectName("light-preset");
    m_lighting->addItems({"Afternoon","Overcast","After dark"});
    form->addRow("Lighting",m_lighting);
    layout->addWidget(room);
    layout->addStretch();
    connect(m_thickness,&QDoubleSpinBox::valueChanged,this,[this](double value){
        QString error;
        if (!m_document.setThickness(value/1000.0,&error)) {
            statusBar()->showMessage(error,5000);
            updateProperties();
        }
    });
    connect(m_lighting,&QComboBox::currentIndexChanged,&m_document,&Document::setLighting);
    m_properties->setWidget(content);
    addDockWidget(Qt::RightDockWidgetArea,m_properties);
    content->setMinimumWidth(210);
    m_properties->hide();
}
bool Window::openPath(const QString &path) {
    if (!canReplace()) return false;
    QString error;
    QElapsedTimer timer; timer.start();
    if (!m_document.load(path,&error)) {
        QMessageBox::warning(this,"Open room",error);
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
    const auto path=QFileDialog::getOpenFileName(this,"Open room",{},"kriv rooms (*.kriv);;All files (*)");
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
    const QSignalBlocker guard(m_viewSwitch);
    m_viewSwitch->setCurrentIndex(int(mode));
    if (mode==ViewMode::Plan) {
        m_stack->setCurrentWidget(m_plan);
        m_plan->setFocus();
    } else {
        m_viewport->setRendered(mode==ViewMode::Rendered);
        m_stack->setCurrentWidget(m_viewport);
        m_viewport->setFocus();
    }
}
void Window::startSketch(bool partition) {
    if (!partition && !canReplace()) { m_selectAction->setChecked(true); return; }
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
    m_summary->setText(QString("%1 m² finished   ·   %2 objects")
                       .arg(filled,0,'f',2).arg(m_document.objects().size()));
    updateProperties();
}
void Window::updateProperties() {
    const auto selected=m_document.selectedObject();
    m_inspectorName->setText(selected.isEmpty()?"Room":selected.value("name").toString());
    if (selected.isEmpty()) {
        m_inspectorDetails->setText(QString("Ceiling %1 m").arg(m_document.room().value("height").toDouble(),0,'f',2));
    } else {
        m_inspectorDetails->setText(QString("%1 × %2 m\nPosition %3, %4 m")
            .arg(selected.value("w").toDouble(),0,'f',2).arg(selected.value("d").toDouble(),0,'f',2)
            .arg(selected.value("x").toDouble(),0,'f',2).arg(selected.value("z").toDouble(),0,'f',2));
    }
    const QSignalBlocker thickness(m_thickness), lighting(m_lighting);
    m_thickness->setValue(m_document.room().value("thickness").toDouble() * 1000.0);
    m_lighting->setCurrentIndex(m_document.room().value("lighting").toInt());
}
}
