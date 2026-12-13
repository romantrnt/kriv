#include "ui_icons.hpp"
#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QResizeEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QSplitter>
#include <QSettings>
#include <QFormLayout>
#include <QTabBar>
#include <QTimer>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace kriv {
namespace {
QToolButton *actionButton(QAction *action,QWidget *parent,bool label=false) {
    auto *b=new QToolButton(parent);b->setDefaultAction(action);
    b->setToolButtonStyle(label?Qt::ToolButtonTextBesideIcon:Qt::ToolButtonIconOnly);
    b->setIconSize({18,18});b->setAutoRaise(true);b->setFocusPolicy(Qt::StrongFocus);
    return b;
}
QToolButton *popupButton(const QString &title,QMenu *menu,QWidget *parent) {
    auto *b=new QToolButton(parent);b->setText(title);b->setMenu(menu);
    b->setPopupMode(QToolButton::InstantPopup);b->setFocusPolicy(Qt::StrongFocus);return b;
}
}
void Window::buildWorkspaceShell() {
    static const char *extraLabels[]={QT_TRANSLATE_NOOP("Workspace","&Motion"),QT_TRANSLATE_NOOP("Workspace","&Paint"),QT_TRANSLATE_NOOP("Workspace","Paint wall side"),QT_TRANSLATE_NOOP("Workspace","Wall palette…"),QT_TRANSLATE_NOOP("Workspace","Construction axes and levels…"),QT_TRANSLATE_NOOP("Workspace","Construction axes"),QT_TRANSLATE_NOOP("Workspace","Render image…"),QT_TRANSLATE_NOOP("Workspace","Remove a furniture library…"),QT_TRANSLATE_NOOP("Workspace","Exact drafting"),QT_TRANSLATE_NOOP("Workspace","Circle from centre and radius"),QT_TRANSLATE_NOOP("Workspace","Arc from centre and endpoints"),QT_TRANSLATE_NOOP("Workspace","Cubic spline from four control points"),QT_TRANSLATE_NOOP("Workspace","Aligned dimension from two points and an offset"),QT_TRANSLATE_NOOP("Workspace","Edit exact parameters…")};
    for(auto *a:findChildren<QAction *>())for(const auto *source:extraLabels)if(a->text()==QString::fromUtf8(source)){a->setText(QCoreApplication::translate("Workspace",source));break;}
    // All actions remain shared with their existing menus and controllers.
    static const QPair<const char *,const char *> symbols[]={
        {"file-new","file-plus"},
        {"file-open","folder-open"},
        {"file-save","device-floppy"},
        {"file-save-as","file-pencil"},
        {"open-furniture-library","folders"},
        {"forget-furniture-library","trash"},
        {"final-render","camera"},
        {"edit-undo","arrow-back-up"},
        {"edit-redo","arrow-forward-up"},
        {"interface-preferences-action","settings"},
        {"exact-transform","transform"},
        {"edit-wall-layers","stack-2"},
        {"edit-datums","axis-x"},
        {"show-datums","axis-x"},
        {"insert-door","door-enter"},
        {"assign-measurement","ruler-measure"},
        {"check-door-sweep","door-exit"},
        {"check-passage","walk"},
        {"save-camera-view","camera-plus"},
        {"recall-camera-view","camera"},
        {"remove-camera-view","camera-off"},
        {"interior-lighting","bulb"},
        {"frame-selection","focus-2"},
        {"place-camera","camera"},
        {"eye-level","eye"},
        {"view-plan","layout-dashboard"},
        {"open-light-graph","bulb"},
        {"open-material-graph","palette"},
        {"open-geometry-graph","hierarchy-2"},
        {"draw-cadcraft-circle","circle"},
        {"draw-cadcraft-arc","circle-dotted"},
        {"draw-cadcraft-spline","vector-spline"},
        {"draw-cadcraft-dimension","dimensions"},
        {"edit-cadcraft-entity","pencil"},
        {"new-empty-model","file-3d"},
        {"import-step","file-import"},
        {"export-step","file-export"},
        {"edit-sketch-constraints","adjustments-horizontal"},
        {"place-cad-in-room","box-align-bottom"},
        {"open-example","layout-grid"},
        {"toggle-viewport-tools","layout-sidebar"}
    };
    for(const auto &[id,name]:symbols)if(auto *action=findChild<QAction *>(id))action->setIcon(outlineIcon(name));
    const auto top=m_toolbar->actions();
    QAction *open=nullptr,*save=nullptr;
    for(auto *menu:menuBar()->actions())if(menu->menu())for(auto *a:menu->menu()->actions()) {
        if(a->shortcut()==QKeySequence::Open)open=a;
        if(a->shortcut()==QKeySequence::Save)save=a;
    }
    for(auto *a:top) {
        // A shortcut on a hidden dock alone is inactive in Qt. Keep the
        // original canvas commands available even with both sidebars closed.
        if(!a->shortcuts().isEmpty())addAction(a);
        m_toolbar->removeAction(a);
    }
    auto *mark=new QLabel("kriv",m_toolbar);mark->setObjectName("wordmark");m_toolbar->addWidget(mark);
    auto compactCommand=[this](const char *id) {
        if(auto *a=findChild<QAction *>(id))m_toolbar->addWidget(actionButton(a,m_toolbar));
    };
    compactCommand("new-project");
    if(open)m_toolbar->addAction(open);
    if(save)m_toolbar->addAction(save);
    compactCommand("edit-undo");
    compactCommand("edit-redo");
    m_toolbar->addSeparator();
    m_workspaces=new QTabBar(m_toolbar);m_workspaces->setObjectName("workspace-tabs");
    m_workspaces->setExpanding(false);m_workspaces->setDrawBase(false);
    m_workspaces->addTab(tr("Planning"));m_workspaces->addTab(tr("Modeling"));m_workspaces->addTab(tr("Materials"));
    m_toolbar->addWidget(m_workspaces);
    auto *space=new QWidget(m_toolbar);space->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);m_toolbar->addWidget(space);
    if(auto *render=findChild<QAction *>("final-render"))m_toolbar->addAction(render);
    m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_workspaces,&QTabBar::currentChanged,this,[this](int i) {
        if(i!=2)if(auto *paint=findChild<QAction *>("paint-wall-side"))paint->setChecked(false);
        setViewMode(i==0?ViewMode::Plan:i==1?ViewMode::Solid:ViewMode::MaterialPreview);
    });

    // Blender's editor header lives with the editor rather than floating on the image.
    auto *canvas=new QWidget(this);canvas->setObjectName("workspace-canvas");
    auto *layout=new QVBoxLayout(canvas);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
    m_editorHeaderGroup=new QWidget(canvas);m_editorHeaderGroup->setObjectName("editor-header-group");
    auto *headerLayout=new QBoxLayout(QBoxLayout::LeftToRight,m_editorHeaderGroup);headerLayout->setContentsMargins(0,0,0,0);headerLayout->setSpacing(0);
    m_editorHeader=new QToolBar(m_editorHeaderGroup);m_editorHeader->setObjectName("editor-header");m_editorHeader->setMovable(false);
    m_editorMode=new QComboBox(m_editorHeader);m_editorMode->setObjectName("editor-kind");
    m_editorMode->addItem(tr("Plan"));m_editorMode->addItem(tr("3D View"));
    m_editorMode->setAccessibleName(tr("Editor"));m_editorHeader->addWidget(m_editorMode);
    connect(m_editorMode,&QComboBox::activated,this,[this](int i){setViewMode(i==0?ViewMode::Plan:m_last3D);});
    if(auto *fit=findChild<QAction *>("frame-room"))m_editorHeader->addWidget(actionButton(fit,m_editorHeader));
    auto *nav=new QMenu(m_editorHeader);
    for(auto *a:top)if(a->shortcut()==QKeySequence("F"))nav->addAction(a);
    if(auto *a=findChild<QAction *>("frame-selection"))nav->addAction(a);
    if(auto *a=findChild<QAction *>("place-camera"))nav->addAction(a);
    if(auto *a=findChild<QAction *>("eye-level"))nav->addAction(a);
    nav->addSeparator();
    for(auto *id:{"save-camera-view","recall-camera-view","remove-camera-view"})
        if(auto *a=findChild<QAction *>(id))nav->addAction(a);
    m_editorHeader->addWidget(popupButton(tr("View"),nav,m_editorHeader));
    auto *overlay=new QMenu(m_editorHeader);overlay->setObjectName("overlay-options");
    for(const auto *id:{"show-grid","show-datums","section-plane"})if(auto *a=findChild<QAction *>(id))overlay->addAction(a);
    m_editorHeader->addWidget(popupButton(tr("Overlays"),overlay,m_editorHeader));
    auto *placement=findChild<QAction *>("placement-policy");
    auto *policy=new QComboBox(m_editorHeader);
    policy->setObjectName("placement-mode");
    policy->setAccessibleName(tr("Placement"));
    policy->setToolTip(placement->toolTip());
    policy->addItem(tr("Free"));
    policy->addItem(tr("Planner"));
    policy->setCurrentIndex(placement->isChecked()?1:0);
    connect(policy,&QComboBox::activated,placement,[placement](int index) {
        placement->setChecked(index==1);
    });
    connect(placement,&QAction::toggled,policy,[policy](bool enabled) {
        policy->setCurrentIndex(enabled?1:0);
    });
    m_editorHeader->addWidget(policy);
    auto *stretch=new QWidget(m_editorHeader);stretch->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);m_editorHeader->addWidget(stretch);
    m_shadingControls->setParent(m_editorHeaderGroup);
    for(auto *b:m_shadingControls->findChildren<QToolButton *>()) {
        if(b->defaultAction())b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setMinimumHeight(24);b->setFocusPolicy(Qt::StrongFocus);
    }
    headerLayout->addWidget(m_editorHeader,1);headerLayout->addWidget(m_shadingControls,0,Qt::AlignRight);
    if(auto *options=m_shadingControls->findChild<QToolButton *>("viewport-shading-settings")) {
        auto *menu=options->menu();menu->addSeparator();
        if(auto *a=findChild<QAction *>("interior-lighting"))menu->addAction(a);
        auto *panel=new QWidget(menu);auto *form=new QVBoxLayout(panel);form->setContentsMargins(10,8,10,8);
        auto *title=new QLabel(tr("Scene lighting"),panel);title->setProperty("sectionHeading",true);form->addWidget(title);
        auto *preset=new QComboBox(panel);preset->setObjectName("shading-lighting");preset->addItems({tr("Daylight"),tr("Overcast"),tr("Evening")});
        preset->setAccessibleName(tr("Scene lighting"));form->addWidget(preset);
        connect(preset,&QComboBox::activated,&m_document,&Document::setLighting);
        connect(menu,&QMenu::aboutToShow,this,[this,preset]{const QSignalBlocker guard(preset);preset->setCurrentIndex(m_lighting->currentIndex());});
        auto *embedded=new QWidgetAction(menu);embedded->setDefaultWidget(panel);menu->addAction(embedded);
    }
    layout->addWidget(m_editorHeaderGroup);
    takeCentralWidget();
    m_stack->setParent(canvas);layout->addWidget(m_stack,1);setCentralWidget(canvas);
    if(auto *strip=findChild<QWidget *>("viewport-toolbar"))strip->show();

    // Properties use an editor-local vertical context rail, as in the reference.
    auto *inspector=new QWidget(m_properties);auto *inspectorLayout=new QVBoxLayout(inspector);
    inspectorLayout->setContentsMargins(0,0,0,0);inspectorLayout->setSpacing(0);
    auto *context=new QLabel(inspector);context->setObjectName("property-context");inspectorLayout->addWidget(context);
    const QStringList contexts={tr("Room"),tr("Item"),tr("Lighting")};
    const QList<QIcon> contextIcons={m_drawAction->icon(),findChild<QAction *>("exact-transform")->icon(),outlineIcon("bulb")};
    m_propertiesTabs->setTabPosition(QTabWidget::West);m_propertiesTabs->tabBar()->setExpanding(false);m_propertiesTabs->tabBar()->setDrawBase(false);m_propertiesTabs->setIconSize({18,18});
    for(int i=0;i<contexts.size();++i){m_propertiesTabs->setTabToolTip(i,contexts[i]);m_propertiesTabs->setTabIcon(i,contextIcons[i]);m_propertiesTabs->setTabText(i,QString());}
    context->setText(contexts.value(m_propertiesTabs->currentIndex()));
    connect(m_propertiesTabs,&QTabWidget::currentChanged,context,[context,contexts](int i){context->setText(contexts.value(i));});
    inspectorLayout->addWidget(m_propertiesTabs,1);m_properties->setWidget(inspector);
    // Open, labelled tools precede the library in the same left region.
    m_library->setWindowTitle(tr("Library"));
    auto *libraryLayout=qobject_cast<QVBoxLayout *>(m_library->widget()->layout());
    auto *tools=new QWidget(m_library);tools->setObjectName("open-tools");
    auto *toolLayout=new QVBoxLayout(tools);toolLayout->setContentsMargins(0,0,0,6);toolLayout->setSpacing(1);
    auto heading=[&](const QString &text){auto *label=new QLabel(text,tools);label->setWordWrap(true);label->setProperty("sectionHeading",true);toolLayout->addWidget(label);};
    auto add=[&](QAction *a){if(!a)return;auto *b=actionButton(a,tools,true);if(a->objectName()=="exact-transform")b->setText(tr("Transform…"));if(a->objectName()=="create-hole")b->setText(tr("Hole…"));if(a->objectName()=="draw-cadcraft-circle")b->setText(tr("Circle"));if(a->objectName()=="draw-cadcraft-arc")b->setText(tr("Arc"));b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);toolLayout->addWidget(b);};
    heading(tr("Room and objects"));
    add(m_selectAction);add(m_drawAction);add(m_partitionAction);add(findChild<QAction *>("exact-transform"));
    heading(tr("CAD"));
    for(const auto *id:{"draw-cadcraft-circle","draw-cadcraft-arc","draw-profile","extrude-profile","create-hole"})add(findChild<QAction *>(id));
    heading(tr("Surface"));
    add(findChild<QAction *>("open-material-graph"));
    add(findChild<QAction *>("open-geometry-graph"));
    add(findChild<QAction *>("open-light-graph"));
    add(findChild<QAction *>("paint-wall-side"));add(findChild<QAction *>("open-wall-palette"));
    auto *presets=m_viewport->createWallPresets(tools);
    presets->hide();
    toolLayout->addWidget(presets);
    auto *paint=findChild<QAction *>("paint-wall-side");
    connect(paint,&QAction::toggled,presets,&QWidget::setVisible);
    if(libraryLayout) {
        auto *catalogue=m_library->widget();
        auto *split=new QSplitter(Qt::Vertical,m_library);split->setObjectName("tools-library-split");
        auto *scroller=new QScrollArea(split);scroller->setObjectName("tools-scroll");
        scroller->setFrameShape(QFrame::NoFrame);scroller->setWidgetResizable(true);scroller->setMinimumHeight(90);
        tools->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);scroller->setWidget(tools);
        connect(paint,&QAction::toggled,scroller,[scroller,presets](bool enabled) {
            if(enabled)QTimer::singleShot(0,scroller,[scroller,presets]{scroller->ensureWidgetVisible(presets,0,3);});
        });
        split->addWidget(scroller);split->addWidget(catalogue);split->setChildrenCollapsible(false);
        split->setStretchFactor(0,0);split->setStretchFactor(1,1);
        const auto saved=QSettings().value("workspace/toolsLibrarySplit").toList();
        split->setSizes(saved.size()==2&&saved[0].toInt()>0&&saved[1].toInt()>0?QList<int>{saved[0].toInt(),saved[1].toInt()}:QList<int>{220,440});
        connect(split,&QSplitter::splitterMoved,this,[this,split]{if(m_rememberWorkspace){QVariantList sizes;for(int n:split->sizes())sizes.append(n);QSettings().setValue("workspace/toolsLibrarySplit",sizes);}});
        m_library->setWidget(split);
    }
    if(auto *toggle=findChild<QAction *>("toggle-viewport-tools")) {
        toggle->disconnect(this);connect(toggle,&QAction::toggled,tools,&QWidget::setVisible);
        if(auto *strip=findChild<QWidget *>("viewport-toolbar"))connect(toggle,&QAction::toggled,strip,&QWidget::setVisible);
    }
    // Shortcuts belong to the canvas; plain typing belongs to native editors.
    qApp->installEventFilter(this);
    updateWorkspacePresentation();
}
void Window::updateWorkspacePresentation() {
    const bool plan=m_mode==ViewMode::Plan;
    if(m_editorMode){const QSignalBlocker blocked(m_editorMode);m_editorMode->setCurrentIndex(plan?0:1);}
    if(m_workspaces){const QSignalBlocker blocked(m_workspaces);m_workspaces->setCurrentIndex(plan?0:(m_mode==ViewMode::MaterialPreview||m_mode==ViewMode::Rendered?2:1));}
    if(m_shadingControls)m_shadingControls->setVisible(!plan);
    if(auto *save=findChild<QAction *>("save-camera-view"))save->setEnabled(!plan);
    if(auto *grid=findChild<QAction *>("show-grid"))grid->setEnabled(true);
    if(auto *axes=findChild<QAction *>("show-datums"))axes->setEnabled(plan);
    if(auto *a=findChild<QAction *>("paint-wall-side"))a->setEnabled(!plan);
}
bool Window::eventFilter(QObject *watched,QEvent *event) {
    if(watched==m_editorHeaderGroup&&event->type()==QEvent::Resize) {
        auto *layout=qobject_cast<QBoxLayout *>(m_editorHeaderGroup->layout());
        const auto direction=m_editorHeaderGroup->width()<720?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight;
        if(layout&&layout->direction()!=direction)layout->setDirection(direction);
    }
    if(event->type()==QEvent::Resize&&m_properties) {
        auto *widget=qobject_cast<QWidget *>(watched);
        if(widget&&m_properties->isAncestorOf(widget))for(auto *form:m_properties->findChildren<QFormLayout *>()) {
            const auto policy=form->parentWidget()&&form->parentWidget()->width()<330?QFormLayout::WrapAllRows:QFormLayout::WrapLongRows;
            if(form->rowWrapPolicy()!=policy)form->setRowWrapPolicy(policy);
            if(form->fieldGrowthPolicy()!=QFormLayout::AllNonFixedFieldsGrow)form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        }
    }
    if(event->type()==QEvent::ShortcutOverride) {
        auto *key=static_cast<QKeyEvent *>(event);auto *focus=QApplication::focusWidget();
        if(focus==m_viewport && m_mode!=ViewMode::Plan && key->key()==Qt::Key_G &&
           key->modifiers()==Qt::NoModifier && !m_document.selectedObject().isEmpty()) {
            key->accept();
            return true;
        }
        bool editor=false;for(auto *w=focus;w;w=w->parentWidget()) {
            if(qobject_cast<QLineEdit *>(w)||qobject_cast<QAbstractSpinBox *>(w)||qobject_cast<QTextEdit *>(w)||qobject_cast<QPlainTextEdit *>(w)||qobject_cast<QComboBox *>(w)){editor=true;break;}
        }
        if(editor&&focus&&isAncestorOf(focus)&&!(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))){key->accept();return true;}
    }
    return QMainWindow::eventFilter(watched,event);
}
}
