#include "wall_roll.hpp"
#include "user_settings.hpp"
#include "light_graph.hpp"
#include "render_presets.hpp"
#include "window.hpp"
#include "viewport.hpp"
#include <QCoreApplication>
#include <QLocale>
#include "area_zones.hpp"
#include "cad.hpp"
#include <QApplication>
#include <QAction>
#include "ui_icons.hpp"
#include <QComboBox>
#include <QCheckBox>
#include <QPainter>
#include <QIconEngine>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QColorDialog>
#include <QFileDialog>
#include <QFile>
#include <QLabel>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QPointer>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QStyle>
#include <QStyleOptionFrame>
#include <QTabWidget>
#include <QTabBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace kriv {
namespace {

// Once fitted, use the same inspector slot to reach the covering even when
// it is hidden by other objects. Free objects do not have this relationship.
QString fittedCover(const Document &doc, bool mattress) {
    const auto id=doc.selection();
    if(id.isEmpty())return {};
    for(const auto &value:doc.objects()) {
        const auto item=value.toObject();
        if((mattress ? item["kind"]=="mattress" : item["textile"]=="tablecloth") &&
            item["restsOn"].toObject()["id"]==id)return item["id"].toString();
    }
    return {};
}

// Drag a property label to scrub a coordinate, or click it to type.
// Keep pointer motion local to the field; commit once on release through
// the normal validation / undo path. The text editor and steppers remain native.
class TransformLabel final : public QLabel {
    QDoubleSpinBox *field;
    double initial=0, delta=0;
    QPointF last;
    bool held=false, dragged=false;
    void cancel() {
        if(!held)return;
        held=false;
        const QSignalBlocker block(field);
        field->setValue(initial);
        update();
    }
public:
    TransformLabel(QString title,QDoubleSpinBox *spin,QWidget *parent):QLabel(title,parent),field(spin) {
        setBuddy(field);
        setMinimumWidth(30);
        setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        setCursor(Qt::SizeHorCursor);
        setFocusPolicy(Qt::ClickFocus);
        setAttribute(Qt::WA_Hover);
        setObjectName("scrub-"+field->objectName());
    }
protected:
    void paintEvent(QPaintEvent *event) override {
        if(isEnabled() && (held || underMouse())) {
            QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);p.setBrush(held?palette().highlight():palette().midlight());
            p.drawRoundedRect(rect(),3,3);
        }
        QLabel::paintEvent(event);
    }
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton){QLabel::mousePressEvent(e);return;}
        initial=field->value();delta=0;last=e->globalPosition();held=true;dragged=false;
        setFocus(Qt::MouseFocusReason);e->accept();update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(!held)return;
        const double dx=e->globalPosition().x()-last.x();
        if(!dragged && std::abs(dx)<3)return;
        dragged=true;last=e->globalPosition();
        delta+=dx*field->singleStep()*(e->modifiers().testFlag(Qt::ShiftModifier)?.02:.2);
        const QSignalBlocker block(field);
        field->setValue(initial+delta);
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(!held || e->button()!=Qt::LeftButton)return;
        const auto target=field->value();
        cancel();
        if(dragged)field->setValue(target);
        else {field->setFocus(Qt::MouseFocusReason);field->selectAll();}
        e->accept();
    }
    bool event(QEvent *e) override {
        if(held && (e->type()==QEvent::KeyPress || e->type()==QEvent::ShortcutOverride)
           && static_cast<QKeyEvent *>(e)->key()==Qt::Key_Escape) {
            if(e->type()==QEvent::KeyPress)cancel();
            e->accept();return true;
        }
        if(held && (e->type()==QEvent::FocusOut || e->type()==QEvent::Hide ||
           e->type()==QEvent::UngrabMouse || e->type()==QEvent::WindowDeactivate))cancel();
        return QLabel::event(e);
    }
};

class IconContextBar final : public QTabBar {
public:
    explicit IconContextBar(QWidget *parent):QTabBar(parent){setExpanding(false);setDrawBase(false);}
protected:
    QSize tabSizeHint(int) const override {
        // A vertical, icon-only cell must not inherit horizontal text-tab spacing.
        const int side=std::max(30,iconSize().expandedTo(QSize(18,18)).height()+12);
        return {side,side};
    }
    QSize minimumTabSizeHint(int index) const override {return tabSizeHint(index);}
};
class PropertyTabs final : public QTabWidget {
public:
    explicit PropertyTabs(QWidget *parent):QTabWidget(parent){setTabBar(new IconContextBar(this));}
};
QWidget *section(QVBoxLayout *parent,const QString &title,const char *name) {
    // The disclosure and its contents share one outer edge. Folding leaves
    // the header's rounded outline intact, including at narrow dock widths.
    auto *fold=new QFrame;
    fold->setObjectName("inspector-fold");
    // A long dimension line can wrap after the inspector narrows. Maximum
    // would cap its parent at the original two-line height and cut the text.
    fold->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    auto *stack=new QVBoxLayout(fold);
    stack->setContentsMargins(0,0,0,0);
    stack->setSpacing(0);
    auto *heading=new QToolButton(fold);
    heading->setFocusPolicy(Qt::StrongFocus);
    heading->setText(title);
    heading->setObjectName(name);
    heading->setProperty("inspectorSection",true);
    heading->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    heading->setArrowType(Qt::DownArrow);
    heading->setCheckable(true);
    heading->setChecked(true);
    heading->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    auto *body=new QWidget(fold);
    body->setProperty("propertyGroup",true);
    stack->addWidget(heading);
    stack->addWidget(body);
    parent->addWidget(fold);
    QObject::connect(heading,&QToolButton::toggled,body,[heading,body](bool expanded){
        heading->setArrowType(expanded?Qt::DownArrow:Qt::RightArrow);
        body->setVisible(expanded);
    });
    return body;
}
QVBoxLayout *tab(QTabWidget *tabs,const QString &label) {
    auto *scroll=new QScrollArea(tabs);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *body=new QWidget(scroll);
    body->setObjectName("property-sheet");
    body->setAttribute(Qt::WA_StyledBackground);
    body->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    auto *layout=new QVBoxLayout(body);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->setContentsMargins(3,0,5,5);
    layout->setSpacing(2);
    scroll->setWidget(body);
    tabs->addTab(scroll,label);
    return layout;
}
}

// Only a lighting gesture may change shading. Project loads, inspector
// refreshes and Undo must not pull a user out of a chosen working view.
void Window::previewSceneLighting() {
    if(m_mode==ViewMode::Plan || m_mode==ViewMode::Rendered || m_finalRender)return;
    QPointer<QWidget> field=focusWidget();
    const bool editing=field && m_propertiesTabs->isAncestorOf(field);
    setViewMode(ViewMode::Rendered);
    if(editing && field && field->isVisible())field->setFocus(Qt::OtherFocusReason);
}

void Window::useWindowLight(bool enabled) {
    const auto saved=m_document.room()["windowLook"].toObject();
    QString error;
    const bool applied=enabled
        ? m_document.setWindowLook(saved.isEmpty()?defaultWindowLook():saved)
        : m_document.setInteriorLighting(false,&error);
    if(applied)previewSceneLighting();
    else if(!error.isEmpty())statusBar()->showMessage(error,4500);
}

void Window::buildProperties() {
    m_properties=new QDockWidget(tr("Properties"),this);
    m_properties->setObjectName("properties");
    m_properties->setAllowedAreas(Qt::LeftDockWidgetArea|Qt::RightDockWidgetArea);
    m_propertiesTabs=new PropertyTabs(m_properties);
    m_propertiesTabs->setObjectName("properties-tabs");
    // Include the tab rail inset in this budget, not on top of it.
    m_properties->setMinimumWidth(218);

    auto *roomTab=tab(m_propertiesTabs,tr("Room"));
    auto *room=section(roomTab,tr("Dimensions"),"room-dimensions-section");
    auto *roomForm=new QFormLayout(room);
    roomForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_roomMetrics=new QLabel(room);
    m_roomMetrics->setObjectName("finished-area-metrics");
    m_roomMetrics->setWordWrap(true);
    roomForm->addRow(m_roomMetrics);
    m_thickness=new QDoubleSpinBox(room);
    m_thickness->setObjectName("wall-thickness");
    m_thickness->setRange(60,500);
    m_thickness->setSuffix(QCoreApplication::translate("Units"," mm"));
    m_thickness->setDecimals(0);
    m_thickness->setSingleStep(10);
    m_thickness->setKeyboardTracking(false);
    roomForm->addRow(tr("Wall thickness"),m_thickness);
    auto *planTools=section(roomTab,tr("Room checks"),"room-checks-section");
    auto *roomTools=new QVBoxLayout(planTools);
    roomTools->setContentsMargins(4,4,4,8);
    auto *measurement=new QPushButton(outlineIcon("ruler-measure"),tr("Set a dimension…"),planTools);
    auto *sweep=new QPushButton(outlineIcon("door-exit"),tr("Door sweep"),planTools);
    auto *passage=new QPushButton(outlineIcon("walk"),tr("Passage width…"),planTools);
    for (auto *button : {measurement,sweep,passage}) roomTools->addWidget(button);
    connect(measurement,&QPushButton::clicked,this,&Window::assignMeasurement);
    connect(sweep,&QPushButton::clicked,this,&Window::showDoorSweep);
    connect(passage,&QPushButton::clicked,this,&Window::showWalkable);
    roomTab->addStretch();

    auto *itemTab=tab(m_propertiesTabs,tr("Item"));
    auto *context=section(itemTab,tr("Selection"),"item-selection-section");
    auto *selected=new QVBoxLayout(context);
    selected->setContentsMargins(7,4,7,7);
    selected->setSpacing(4);
    m_inspectorName=new QLabel(context);
    m_inspectorName->setObjectName("selected-name");
    m_inspectorName->setTextFormat(Qt::PlainText);
    m_inspectorName->setWordWrap(true);
    m_inspectorName->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    m_inspectorDetails=new QLabel(context);
    m_inspectorDetails->setObjectName("selected-dimensions");
    m_inspectorDetails->setWordWrap(true);
    selected->addWidget(m_inspectorName);
    selected->addWidget(m_inspectorDetails);
    auto *support=new QPushButton(Viewport::tr("Select support"),context);
    support->setObjectName("item-select-support");
    selected->addWidget(support);
    connect(support,&QPushButton::clicked,this,[this]{
        const auto id=m_document.selectedObject()["restsOn"].toObject()["id"].toString();
        if(!id.isEmpty())m_document.select(id);
    });
    auto *mount=new QWidget(context);mount->setObjectName("item-mount");selected->addWidget(mount);
    auto *mountForm=new QFormLayout(mount);mountForm->setContentsMargins(0,0,0,0);
    auto anchorField=[&](QString key,QString title,QString hint){
        auto *field=new QDoubleSpinBox(mount);
        field->setObjectName("mount-"+key);field->setAlignment(Qt::AlignRight);
        field->setKeyboardTracking(false);field->setToolTip(hint);field->setAccessibleName(title);
        auto *label=new TransformLabel(title,field,mount);label->setToolTip(hint);
        mountForm->addRow(label,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,key](double value){
            const auto original=m_document.selectedObject();
            const auto metres=value/displayUnitScale();
            QJsonObject item;
            if(key=="gap")item=m_document.mountGap(original,metres);
            else {
                auto at=Viewport::mountAnchor(original);
                if(key=="along")at.setX(metres);else at.setY(metres);
                item=m_viewport->withMountAnchor(original,at);
            }
            QString reason;
            if(!item.isEmpty() && m_document.canPlace(item,&reason) && m_document.move(item))return;
            updateProperties();
            statusBar()->showMessage(reason.isEmpty()?Viewport::tr("Choose a clear, solid mounting face."):reason,4500);
        });
    };
    anchorField("along",tr("Along face"),tr("Bracket position from the support centre, along the face."));
    anchorField("height",tr("Pin height"),tr("Mounting point above the floor."));
    anchorField("gap",tr("Gap"),tr("Distance from the finished face. Wheel adjusts it while dragging; Shift for fine steps."));
    m_lightSwitch=new QCheckBox(tr("Light on"),context);
    m_lightSwitch->setObjectName("item-light-switch");
    m_lightSwitch->setToolTip(tr("Click to select a lamp. In 3D Planner, Alt-click switches it."));
    auto *attach=new QPushButton(tr("Attach light"),context);
    attach->setObjectName("item-attach-light");selected->addWidget(attach);
    connect(attach,&QPushButton::clicked,this,[this]{
        const bool remove=m_document.selectedObject().contains("attachedLight");
        if(m_document.setAttachedLight(remove?QJsonObject{}:QJsonObject{{"height",1.08},{"kelvin",3000},{"power",2.5}})){
            if(!remove)setViewMode(ViewMode::Rendered);
        }else statusBar()->showMessage(tr("Cannot attach a light to a linked object."),5000);
    });
    selected->addWidget(m_lightSwitch);
    auto *profile=new QComboBox(context);profile->setObjectName("fixture-beam");
    profile->setAccessibleName(tr("Light distribution"));
    profile->setToolTip(tr("Direction follows the fixture. Original restores its own light."));
    profile->addItem(tr("Original light"),QString());
    profile->addItem(tr("Spot down"),"down");
    profile->addItem(tr("Spot forward"),"forward");
    profile->addItem(tr("Spot up"),"up");
    profile->addItem(tr("Ember diffuser"),"ember");
    selected->addWidget(profile);
    connect(profile,&QComboBox::activated,this,[this,profile](int i) {
        if(!m_document.setLightProfile(profile->itemData(i).toString()))updateProperties();
    });
    auto *source=new QWidget(context);source->setObjectName("item-emitter");selected->addWidget(source);
    auto *sourceForm=new QFormLayout(source);sourceForm->setContentsMargins(0,0,0,0);
    sourceForm->setVerticalSpacing(1);
    sourceForm->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    auto setting=[&](QString key,QString name,double lo,double hi,double step,QString suffix){
        auto *field=new QDoubleSpinBox(source);field->setObjectName("emitter-"+key);
        field->setDecimals(step>=1?0:2);field->setRange(lo,hi);field->setSingleStep(step);
        field->setKeyboardTracking(false);field->setSuffix(suffix);sourceForm->addRow(name,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,key](double x){
            auto light=m_document.selectedObject()["attachedLight"].toObject();
            light[key]=key=="height"?x/100.:x;
            if(!m_document.setAttachedLight(light))updateProperties();
        });
    };
    setting("power",tr("Intensity"),0,30,.25,"×");
    setting("height",tr("Emitter height"),0,300,1,"%");
    setting("kelvin",tr("Temperature"),1800,7000,100," K");
    connect(m_lightSwitch,&QCheckBox::clicked,this,[this] {
        const auto id=m_document.selection();
        if (!m_document.lightState(id).has_value() || !m_document.toggleMotion(id)) {
            updateProperties();
            statusBar()->showMessage(tr("Cannot switch this light."),5000);
        }
    });
    auto *surfaces=new QComboBox(context);surfaces->setObjectName("hang-wall");selected->addWidget(surfaces);
    auto *hang=new QPushButton(tr("Hang on wall"),context);hang->setObjectName("hang-item");selected->addWidget(hang);
    connect(hang,&QPushButton::clicked,this,[this,surfaces]{
        const int face=surfaces->currentData().toInt();QString error;
        if(!m_document.hangSelection(std::abs(face)-1,face<0,&error))statusBar()->showMessage(error,6000);
    });
    auto *release=new QPushButton(tr("Detach from wall"),context);release->setObjectName("unhang-item");selected->addWidget(release);
    connect(release,&QPushButton::clicked,this,[this]{
        auto item=m_document.selectedObject();
        if(item.value("kind")!="import" || item.contains("behavior") || !item.value("hung").toBool())return;
        if(item.value("restsOn").toObject().contains("face") && m_document.plannerPlacement()){
            // The detached model can overlap its former carrier's box.
            // Let the user pick a real destination; Esc keeps the link.
            setViewMode(m_last3D);m_viewport->startMove();
            statusBar()->showMessage(tr("Place on a surface or floor. Esc keeps the mount."),4500);
            return;
        }
        item.remove("restsOn");item.remove("wallAnchor");item.remove("hung");m_document.move(item);
    });
    auto *floor=new QPushButton(tr("Lay on floor"),context);floor->setObjectName("lay-rug");selected->addWidget(floor);
    connect(floor,&QPushButton::clicked,this,[this]{QString error;if(!m_document.layRug(&error))statusBar()->showMessage(error,6000);});
    auto *cloth=new QPushButton(tr("Add tablecloth"),context);cloth->setObjectName("add-tablecloth");selected->addWidget(cloth);
    auto *pad=new QPushButton(tr("Add mattress"),context);pad->setObjectName("add-mattress");selected->addWidget(pad);
    auto fitCover=[this](bool mattress){
        const auto existing=fittedCover(m_document,mattress);
        if(!existing.isEmpty()){m_document.select(existing);return;}
        QString error;
        if(!(mattress ? m_document.addMattress(&error) : m_document.addTablecloth(&error)))
            statusBar()->showMessage(error,6000);
    };
    connect(pad,&QPushButton::clicked,this,[fitCover]{fitCover(true);});
    connect(cloth,&QPushButton::clicked,this,[fitCover]{fitCover(false);});
    auto *art=new QPushButton(tr("Choose image…"),context);art->setObjectName("load-frame-picture");selected->addWidget(art);
    auto *fit=new QComboBox(context);fit->setObjectName("picture-fit");fit->addItems({tr("Fit"),tr("Crop")});selected->addWidget(fit);
    connect(art,&QPushButton::clicked,this,[this,fit]{
        const auto id=m_document.selection();
        const auto path=QFileDialog::getOpenFileName(this,tr("Choose image"),{},tr("Pictures (*.jpg *.jpeg *.png *.JPG *.JPEG *.PNG)"));
        if(path.isEmpty() || id!=m_document.selection())return;
        QFile file(path);QString error;
        if(!file.open(QIODevice::ReadOnly) || file.size()<1 || file.size()>8000000){statusBar()->showMessage(tr("Choose a readable image up to 8 MB."),6000);return;}
        const auto bytes=file.read(8000001);
        if(bytes.isEmpty() || !m_document.attachPicture(bytes,fit->currentIndex()==1,&error))statusBar()->showMessage(error,6000);
        else if(m_mode!=ViewMode::Rendered)setViewMode(ViewMode::MaterialPreview);
    });
    connect(fit,&QComboBox::activated,this,[this](int index){
        QString error;if(!m_document.attachPicture({},index==1,&error)){updateProperties();statusBar()->showMessage(error,6000);}
    });
    m_cadPane=buildCadProperties();
    itemTab->addWidget(m_cadPane);
    m_materialPane=new QWidget;
    itemTab->addWidget(m_materialPane);
    auto *materialLayout=new QVBoxLayout(m_materialPane);
    materialLayout->setContentsMargins(0,0,0,0);
    materialLayout->setSpacing(5);
    auto *material=section(materialLayout,tr("Material"),"item-material-section");
    auto *materialForm=new QFormLayout(material);
    materialForm->setContentsMargins(7,5,7,7);
    materialForm->setVerticalSpacing(4);
    materialForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto *tintRow=new QWidget(material);
    auto *tintLayout=new QHBoxLayout(tintRow);
    tintLayout->setContentsMargins(0,0,0,0);
    m_materialTint=new QLineEdit(tintRow);
    m_materialTint->setObjectName("furniture-tint");
    m_materialTint->setAccessibleName(tr("Colour multiplier"));
    m_materialTint->setMaxLength(7);
    m_materialTint->setToolTip(tr("Enter an sRGB hex multiplier. White keeps the source colours."));
    tintLayout->addWidget(m_materialTint,1);
    m_materialSwatch=new QPushButton(tintRow);
    m_materialSwatch->setObjectName("choose-furniture-tint");
    m_materialSwatch->setFixedSize(24,24);
    m_materialSwatch->setToolTip(tr("Choose a colour multiplier"));
    m_materialSwatch->setAccessibleName(m_materialSwatch->toolTip());
    connect(m_materialSwatch,&QPushButton::clicked,this,[this]{
        const auto item=m_document.selectedObject();
        if(!hasFurnitureMaterial(item) || item.contains("materialGraph"))return;
        const auto id=item["id"].toString();auto finish=item["furnitureFinish"].toObject();
        const auto c=QColorDialog::getColor(QColor(finish["tint"].toString("#ffffff")),this,tr("Colour multiplier"));
        if(!c.isValid() || id!=m_document.selection())return;
        finish["tint"]=c.name();
        if(!m_document.setFurnitureMaterial(id,finish))updateProperties();
    });
    tintLayout->addWidget(m_materialSwatch);
    materialForm->addRow(tr("Colour multiplier"),tintRow);

    m_materialRoughness=new QDoubleSpinBox(material);
    m_materialRoughness->setObjectName("furniture-roughness");
    m_materialRoughness->setRange(-.01,1);
    m_materialRoughness->setDecimals(2);
    m_materialRoughness->setSingleStep(.01);
    m_materialRoughness->setSpecialValueText(tr("Original"));
    m_materialRoughness->setKeyboardTracking(false);
    m_materialRoughness->setToolTip(tr("Set the same roughness across this item's surfaces. Original uses each source slot."));
    materialForm->addRow(tr("Roughness"),m_materialRoughness);
    m_materialReset=new QPushButton(tr("Reset material"),material);
    m_materialReset->setObjectName("furniture-reset-material");
    materialForm->addRow(m_materialReset);
    auto *transfer=new QWidget(material);transfer->setObjectName("finish-transfer");
    auto *line=new QHBoxLayout(transfer);line->setContentsMargins(0,0,0,0);
    auto *sample=new QPushButton(tr("Pick finish"),transfer);
    auto *apply=new QPushButton(tr("Apply finish"),transfer);
    sample->setObjectName("pick-finish");apply->setObjectName("apply-finish");
    apply->setEnabled(false);line->addWidget(sample);line->addWidget(apply);
    materialForm->addRow(transfer);
    connect(sample,&QPushButton::clicked,this,[this,apply]{
        const auto item=m_document.selectedObject();
        if(!hasFurnitureMaterial(item)||item.contains("materialGraph"))return;
        m_finishSample=item["furnitureFinish"].toObject();m_hasFinishSample=true;
        apply->setEnabled(true);apply->setToolTip(tr("Apply tint and roughness from %1").arg(item["name"].toString()));
        statusBar()->showMessage(tr("Select another item and apply this finish. Its texture stays in place."),5500);
    });
    connect(apply,&QPushButton::clicked,this,[this]{
        if(m_hasFinishSample && !m_document.selectedObject().contains("materialGraph"))
            m_document.setFurnitureMaterial(m_document.selection(),m_finishSample);
    });
    connect(&m_document,&Document::replaced,this,[this,apply]{
        m_finishSample={};m_hasFinishSample=false;apply->setEnabled(false);apply->setToolTip({});
    });
    auto *editGraph=new QPushButton(outlineIcon("hierarchy-2"),tr("Material nodes…"),material);
    editGraph->setObjectName("inspect-material-graph");
    materialForm->addRow(editGraph);
    connect(editGraph,&QPushButton::clicked,this,[this] { openObjectGraph("material"); });

    connect(m_materialTint,&QLineEdit::editingFinished,this,[this] {
        const auto item=m_document.selectedObject();
        if (!hasFurnitureMaterial(item)) return;
        auto finish=item.value("furnitureFinish").toObject();
        const auto value=m_materialTint->text().trimmed();
        finish.insert("tint",value);
        if (!m_document.setFurnitureMaterial(item.value("id").toString(),finish))
            statusBar()->showMessage(tr("Use a six-digit hex colour such as #ffffff."),4500);
        updateProperties();
    });
    connect(m_materialRoughness,&QDoubleSpinBox::valueChanged,this,[this](double value) {
        const auto item=m_document.selectedObject();
        if (!hasFurnitureMaterial(item)) return;
        auto finish=item.value("furnitureFinish").toObject();
        if (value<0) finish.remove("roughness");
        else finish.insert("roughness",value);
        m_document.setFurnitureMaterial(item.value("id").toString(),finish);
    });
    connect(m_materialReset,&QPushButton::clicked,this,[this] {
        m_document.setFurnitureMaterial(m_document.selection(),{});
    });
    auto *transform=section(itemTab,tr("Transform"),"item-transform-section");
    auto *itemForm=new QFormLayout(transform);
    itemForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    transform->setObjectName("position-controls");
    itemForm->setContentsMargins(7,6,7,7);
    itemForm->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    itemForm->setVerticalSpacing(0);
    itemForm->setHorizontalSpacing(9);
    itemForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (const QString key : {"x","z","y","angle"}) {
        const bool angle=key=="angle";
        auto *field=new QDoubleSpinBox(transform);
        field->setObjectName("item-transform-"+key);
        field->setDecimals(1);
        field->setKeyboardTracking(false);
        field->setRange(angle?-360:key=="y"?0:-30000,angle?360:key=="y"?6000:30000);
        field->setSingleStep(angle?5:10);
        field->setSuffix(angle?QStringLiteral("°"):QCoreApplication::translate("Units"," mm"));
        field->setAlignment(Qt::AlignRight);
        if(angle)itemForm->addItem(new QSpacerItem(1,7,QSizePolicy::Fixed,QSizePolicy::Fixed));
        const auto title=angle?tr("Rotation Y"):key=="y"?tr("Height Y"):key.toUpper();
        auto *label=new TransformLabel(title,field,transform);
        label->setToolTip(tr("Drag horizontally to adjust. Shift for finer steps. Esc cancels."));
        field->setAccessibleName(title);
        itemForm->addRow(label,field);
        m_transformFields.insert(key,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,key,angle](double value){
            auto item=m_document.selectedObject();
            if (item.isEmpty()) return;
            if(angle)setToolRotation(item,m_document.plannerPlacement(),value);
            else item.insert(key,value/displayUnitScale());
            QString error;
            if (m_document.canPlace(item,&error) && m_document.move(item)) return;
            updateProperties();
            statusBar()->showMessage(error.isEmpty()?tr("Cannot move the object and its linked parts."):error,6500);
        });
    }
    itemTab->addStretch();

    auto *lightTab=tab(m_propertiesTabs,tr("Lighting"));
    auto *light=section(lightTab,tr("Scene light"),"lighting-section");
    auto *lightForm=new QFormLayout(light);
    lightForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_lighting=new QComboBox(light);
    m_lighting->setObjectName("light-preset");
    m_lighting->setToolTip(tr("In 3D, choosing a preset switches to Rendered shading."));
    m_lighting->addItems({tr("Daylight"),tr("Overcast"),tr("Evening")});
    auto *presetRow=new QHBoxLayout;
    presetRow->setSpacing(3);
    auto *saved=new QToolButton(light);
    saved->setObjectName("lighting-presets");
    saved->setIcon(outlineIcon("stack-2"));
    saved->setText(tr("Lighting presets…"));
    saved->setAccessibleName(saved->text());
    saved->setToolTip(tr("Save, import and apply scene lighting without changing the view."));
    saved->setFocusPolicy(Qt::StrongFocus);
    connect(saved,&QToolButton::clicked,this,[this]{
        openPresetShelf(this,m_document,Document::PresetScope::SceneLighting);
    });
    presetRow->addWidget(m_lighting,1);presetRow->addWidget(saved);
    auto *presetLabel=new QLabel(tr("Preset"),light);
    presetLabel->setBuddy(m_lighting);
    lightForm->addRow(presetLabel,presetRow);
    auto *look=new QComboBox(light);look->setObjectName("scene-look");
    look->addItems({tr("Neutral"),tr("Window light")});lightForm->addRow(tr("Look"),look);
    connect(look,&QComboBox::activated,this,[this](int i){useWindowLight(i==1);});
    auto *controls=new QWidget(light);controls->setObjectName("look-controls");
    auto *params=new QFormLayout(controls);
    params->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
    params->setContentsMargins(0,4,0,2);
    params->setVerticalSpacing(1);
    params->setHorizontalSpacing(8);
    params->setRowWrapPolicy(QFormLayout::WrapLongRows);
    auto param=[&](QString key,const QString &name,double low,double high=4,double step=.1){
        auto *v=new QDoubleSpinBox(controls);v->setObjectName("look-"+key);v->setRange(low,high);
        v->setSingleStep(step);if(high>4)v->setSuffix("°");v->setKeyboardTracking(false);params->addRow(name,v);
        connect(v,&QDoubleSpinBox::valueChanged,this,[this,key](double x){
            auto p=m_document.room()["windowLook"].toObject();p[key]=x;
            if(m_document.setWindowLook(p))previewSceneLighting();
        });
    };
    param("exposure",tr("Exposure (EV)"),-4);param("windows",tr("Windows"),0);param("lamps",tr("Lamps"),0);
    params->addItem(new QSpacerItem(1,5,QSizePolicy::Fixed,QSizePolicy::Fixed));
    param("azimuth",tr("Sun bearing"),0,360,5);
    param("altitude",tr("Sun height"),1,89,2);
    param("softness",tr("Sun diameter"),.1,30,.5);
    param("sky",tr("Sky fill"),0);
    param("sun",tr("Sun strength"),0);
    auto *save=new QPushButton(tr("Save copy"),controls);save->setObjectName("look-copy");
    auto *load=new QPushButton(tr("Use copy"),controls);load->setObjectName("look-recall");
    auto *resetLook=new QPushButton(tr("Reset look"),controls);resetLook->setObjectName("look-reset");
    connect(save,&QPushButton::clicked,this,[this]{m_document.setWindowLook(m_document.room()["windowLook"].toObject(),true);});
    connect(load,&QPushButton::clicked,this,[this]{
        if(m_document.setWindowLook(m_document.room()["windowLookCopy"].toObject()))previewSceneLighting();
    });
    connect(resetLook,&QPushButton::clicked,this,[this]{
        if(m_document.setWindowLook(defaultWindowLook()))previewSceneLighting();
    });
    params->addRow(save,load);params->addRow(resetLook);
    lightForm->addRow(controls);
    auto *graph=new QPushButton(tr("Edit lighting nodes…"),light);
    graph->setObjectName("open-light-graph-properties");graph->setIcon(outlineIcon("hierarchy-2"));
    lightForm->addRow(graph);
    connect(graph,&QPushButton::clicked,this,&Window::openLightGraph);
    lightTab->addStretch();
    m_propertiesTabs->setTabVisible(1,false);

    connect(m_thickness,&QDoubleSpinBox::valueChanged,this,[this](double value){
        QString error;
        if (!m_document.setThickness(value/displayUnitScale(),&error)) {
            updateProperties();
            statusBar()->showMessage(error,5000);
        }
    });
    connect(m_lighting,&QComboBox::currentIndexChanged,&m_document,&Document::setLighting);
    // activated also fires for an explicit re-selection of the current preset.
    connect(m_lighting,&QComboBox::activated,this,&Window::previewSceneLighting);
    for(auto *form:m_propertiesTabs->findChildren<QFormLayout *>()) {
        form->setLabelAlignment(Qt::AlignRight|Qt::AlignVCenter);
        form->setHorizontalSpacing(7);
        const bool linked=form==itemForm || form==params || form==sourceForm;
        form->setVerticalSpacing(linked?1:4);
        form->setContentsMargins(form==params || form==sourceForm?QMargins(0,2,0,2):QMargins(7,5,7,7));
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    }
    m_properties->setWidget(m_propertiesTabs);
    addDockWidget(Qt::RightDockWidgetArea,m_properties);
    m_properties->hide();
}

void Window::updateProperties() {
    const auto room=m_document.room();
    const auto selected=m_document.selectedObject();
    refreshCadProperties(selected);
    m_propertiesTabs->findChild<QPushButton *>("item-select-support")->setVisible(
        !selected["restsOn"].toObject()["id"].toString().isEmpty());
    const auto kind=selected["kind"].toString();
    const bool picture=kind=="picture",rug=(kind=="rug" && selected["textile"]!="tablecloth") || flatTextile(selected);
    const auto face=selected["restsOn"].toObject()["face"].toObject();
    const bool fixed=m_document.plannerPlacement() && !face.isEmpty();
    auto *mount=m_propertiesTabs->findChild<QWidget *>("item-mount");
    const bool adjustable=fixed || (m_document.plannerPlacement() && !rug && selected.contains("wallAnchor"));
    mount->setVisible(adjustable);
    if(adjustable){
        const auto at=Viewport::mountAnchor(selected);
        auto *form=qobject_cast<QFormLayout *>(mount->layout());
        for(const QString key:{"along","height","gap"}){
            auto *field=mount->findChild<QDoubleSpinBox *>("mount-"+key);
            const QSignalBlocker guard(field);
            form->setRowVisible(field,fixed || key=="gap");
            if(key=="gap"){
                setupTransformInput(field,fixed?face["gap"].toDouble():selected["wallAnchor"].toObject()["gap"].toDouble(.004));
                field->setRange(0,.025*displayUnitScale());
                field->setSingleStep(.001*displayUnitScale());
            }else setupTransformInput(field,key=="along"?at.x():at.y());
        }
    }
    auto *surfaces=m_propertiesTabs->findChild<QComboBox *>("hang-wall");
    const auto prev=surfaces->currentData();surfaces->clear();
    if(picture || rug || (canHangImport(selected) && (m_document.plannerPlacement() || placementHint(selected)=="wall"))) {
        const int n=outline(room).size();
        for(int i=0;i<n;++i)surfaces->addItem(tr("Wall %1").arg(i+1),i+1);
        for(int i=0;i<room["partitions"].toArray().size();++i){
            surfaces->addItem(tr("Partition %1").arg(i+1)+" (A)",n+i+1);
            surfaces->addItem(tr("Partition %1").arg(i+1)+" (B)",-(n+i+1));
        }
        const auto anchor=selected["wallAnchor"].toObject();
        const int wall=anchor["wall"].toInt(-1);
        const int actual=(wall+1)*(anchor["reverse"].toBool()?-1:1);
        const auto face=wall>=0 ? QVariant(actual) : prev;
        if(face.isValid())surfaces->setCurrentIndex(std::max(0,surfaces->findData(face)));
    }
    surfaces->setVisible(surfaces->count()>0);
    m_propertiesTabs->findChild<QPushButton *>("hang-item")->setVisible(surfaces->count()>0);
    auto *release=m_propertiesTabs->findChild<QPushButton *>("unhang-item");
    release->setText(fixed?tr("Move to surface…"):tr("Detach from wall"));
    release->setVisible(kind=="import" && !selected.contains("behavior") && selected.value("hung").toBool());
    m_propertiesTabs->findChild<QPushButton *>("lay-rug")->setVisible(rug && selected["hung"].toBool());
    const bool looseImport=kind=="import" && !selected.value("hung").toBool() &&
        !selected.contains("behavior");
    auto covering=[&](bool mattress,bool available){
        auto *b=m_propertiesTabs->findChild<QPushButton *>(mattress?"add-mattress":"add-tablecloth");
        b->setVisible(available);
        if(!available)return;
        const auto child=fittedCover(m_document,mattress);
        if(!child.isEmpty()) {
            b->setText(mattress?tr("Select mattress"):tr("Select tablecloth"));
            b->setToolTip(b->text());
        } else {
            b->setText(mattress?tr("Add mattress"):tr("Add tablecloth"));
            b->setToolTip(mattress?tr("Fit a mattress to the exposed bed surface."):
                                   tr("Fit a separate textile to the tabletop. It moves with the table in Planner."));
        }
    };
    covering(true,kind=="bed" || looseImport);
    covering(false,kind=="table" || kind=="desk" || kind=="side_table" || looseImport);
    m_propertiesTabs->findChild<QPushButton *>("load-frame-picture")->setVisible(picture);
    auto *fit=m_propertiesTabs->findChild<QComboBox *>("picture-fit");
    fit->setVisible(picture && selected.contains("artwork"));fit->setCurrentIndex(selected["artwork"].toObject()["crop"].toBool()?1:0);
    const auto lightState=m_document.lightState(selected.value("id").toString());
    auto *attach=m_propertiesTabs->findChild<QPushButton *>("item-attach-light");
    const bool attached=selected.contains("attachedLight");
    bool bound=false;
    for(const auto b:m_document.data()["motions"].toArray())if(b.toObject()["id"]==selected["id"])bound=true;
    attach->setVisible(selected["kind"]=="import" && !bound && !selected.contains("behavior"));
    attach->setText(attached?tr("Detach light"):tr("Attach light"));
    m_propertiesTabs->findChild<QWidget *>("item-emitter")->setVisible(attached);
    if(attached) {
        const auto source=selected["attachedLight"].toObject();
        for(const auto key:{"power","height","kelvin"}){
            auto *field=m_propertiesTabs->findChild<QDoubleSpinBox *>(QString("emitter-")+key);
            const QSignalBlocker guard(field);
            const QString k(key);
            field->setValue(k=="height"?source[k].toDouble(.83)*100.:source[k].toDouble(k=="kelvin"?3000.:1.));
        }
    }
    m_lightSwitch->setVisible(lightState.has_value());
    auto *profile=m_propertiesTabs->findChild<QComboBox *>("fixture-beam");
    profile->setVisible(isLuminaire(selected));
    profile->setCurrentIndex(std::max(0,profile->findData(selected.value("lightProfile").toString())));
    m_lightSwitch->setChecked(lightState.value_or(false));
    m_lightSwitch->setToolTip(tr("Click to select a lamp. In 3D Planner, Alt-click switches it."));
    if(lightState.has_value()){
        auto note=m_lightSwitch->toolTip();
        if(catalogLight(selected) && selected["behavior"].toObject()["anchorSource"]=="estimated")
            note+=QStringLiteral("\n")+tr("This catalogue uses estimated light positions.");
        note+=QStringLiteral("\n")+tr("Rendered view shows up to eight local sources. Cycles renders all sources.");
        m_lightSwitch->setToolTip(note);
    }
    const auto draft=m_document.selectedDrafting();
    const auto id=draft.isEmpty()?selected.value("id").toString():draft.value("id").toString();
    for (auto it=m_transformFields.begin();it!=m_transformFields.end();++it) it.value()->setEnabled(!fixed && !selected.isEmpty() && (selected["kind"]!="procedural" || (it.key()!="w" && it.key()!="d" && it.key()!="h")));
    const bool hasRoom=!outline(room).isEmpty();
    const bool roomAppeared=hasRoom && !m_propertiesTabs->isTabVisible(0);
    // Hiding Item automatically selects its next sibling (Lighting) in Qt.
    // Remember explicit user choice before the tab bar changes its selection.
    const bool lightingChosen=m_propertiesTabs->currentIndex()==2;
    m_propertiesTabs->setTabVisible(0,hasRoom);
    m_propertiesTabs->setTabVisible(1,!id.isEmpty());
    if (id!=m_inspectedId || roomAppeared) {
        if (!id.isEmpty()) m_propertiesTabs->setCurrentIndex(1);
        else if (roomAppeared || !lightingChosen) m_propertiesTabs->setCurrentIndex(hasRoom?0:2);
        m_inspectedId=id;
    }
    m_roomMetrics->setText(areazones::description(areazones::report(room),displayPrecision())+tr("\nCeiling: %1").arg(displayLength(room.value("height").toDouble())));
    if (!selected.isEmpty()) {
        m_inspectorName->setText(objectLabel(selected));
        m_inspectorDetails->setVisible(!isCad(selected));
        m_inspectorDetails->setText(tr("%1 × %2 × %3  (W × D × H)").arg(
            displayLength(selected.value("w").toDouble()),displayLength(selected.value("d").toDouble()),
            displayLength(selected.value("h").toDouble())).replace("  (","\n("));
        for (auto i=m_transformFields.constBegin();i!=m_transformFields.constEnd();++i) {
            const QSignalBlocker field(i.value());
            const auto value=selected.value(i.key()).toDouble();
            if (i.key()=="angle") {
                const auto title=m_document.plannerPlacement() && wallTurnEnabled(selected)?tr("Rotation"):tr("Rotation Y");
                if(auto *label=findChild<QLabel *>("scrub-item-transform-angle"))label->setText(title);
                i.value()->setAccessibleName(title);
                i.value()->setValue(toolRotation(selected,m_document.plannerPlacement()));
            }
            else setupTransformInput(i.value(),value);
        }
    }
    if (!draft.isEmpty()) {
        m_inspectorName->setText("Exact "+draft.value("type").toString());
        m_inspectorDetails->setVisible(true);
        m_inspectorDetails->setText("Plan drafting with CADCraft. Double-click its Outliner row to edit exact parameters. Delete removes it; Undo restores it.");
    }
    const bool materialAvailable=hasFurnitureMaterial(selected);
    m_materialPane->setVisible(materialAvailable);
    const bool driven=selected.contains("materialGraph");
    if(auto *edit=m_materialPane->findChild<QPushButton *>("inspect-material-graph"))edit->setVisible(driven);
    if(auto *form=qobject_cast<QFormLayout *>(m_materialReset->parentWidget()->layout())) {
        form->setRowVisible(m_materialTint->parentWidget(),!driven);
        form->setRowVisible(m_materialRoughness,!driven);
        form->setRowVisible(m_materialReset,!driven);
        form->setRowVisible(m_materialPane->findChild<QWidget *>("finish-transfer"),!driven);
    }
    m_materialTint->setEnabled(!selected.contains("materialGraph"));
    m_materialRoughness->setEnabled(!selected.contains("materialGraph"));
    if (materialAvailable) {
        const auto finish=selected.value("furnitureFinish").toObject();
        const auto tint=finish.value("tint").toString("#ffffff");
        const QSignalBlocker tintSignals(m_materialTint),roughnessSignals(m_materialRoughness);
        if (m_materialTint->text()!=tint) m_materialTint->setText(tint);
        m_materialSwatch->setStyleSheet("background-color: "+tint+"; border: 1px solid palette(mid);");
        m_materialRoughness->setValue(finish.value("roughness").toDouble(-.01));
        m_materialReset->setEnabled(!finish.isEmpty() && !selected.contains("materialGraph"));
    }
    const QSignalBlocker thickness(m_thickness),lighting(m_lighting);
    const auto unitScale=displayUnitScale();
    m_thickness->setDecimals(std::max(displayPrecision(),unitScale>1?1:4));
    m_thickness->setRange(.06*unitScale,.5*unitScale);
    m_thickness->setSingleStep(.01*unitScale);
    m_thickness->setSuffix(displayUnitSuffix());
    m_thickness->setValue(room.value("thickness").toDouble()*displayUnitScale());
    m_lighting->setCurrentIndex(room.value("lighting").toInt());
    m_propertiesTabs->findChild<QToolButton *>("lighting-presets")->setEnabled(hasRoom);
    const auto setting=room["windowLook"].toObject();
    const bool enabled=room["renderStyle"]=="interior" && !setting.isEmpty();
    auto *style=m_propertiesTabs->findChild<QComboBox *>("scene-look");style->setEnabled(hasRoom);
    style->setCurrentIndex(enabled?1:room["renderStyle"]=="interior"?-1:0);
    style->setPlaceholderText(tr("Interior lighting"));
    m_propertiesTabs->findChild<QWidget *>("look-controls")->setVisible(enabled);
    if(enabled){
        m_propertiesTabs->findChild<QPushButton *>("look-recall")->setEnabled(room.contains("windowLookCopy"));
        for(const auto key:{"exposure","windows","lamps","azimuth","altitude","softness","sky","sun"}){
            auto *v=m_propertiesTabs->findChild<QDoubleSpinBox *>(QString("look-")+key);
            const QSignalBlocker block(v);const QString k(key);
            v->setValue(setting[key].toDouble(k=="azimuth"?228.:k=="altitude"?52.:k=="softness"?10.31:1.));
        }
    }
}

void Window::buildOutliner() {
    m_outliner=new QDockWidget(tr("Scene"),this);
    m_outliner->setObjectName("outliner");
    m_outliner->setAllowedAreas(Qt::RightDockWidgetArea|Qt::LeftDockWidgetArea);
    m_sceneTree=new QTreeWidget(m_outliner);
    m_sceneTree->setObjectName("scene-tree");
    m_sceneTree->setHeaderHidden(true);
    m_sceneTree->setIndentation(17);
    m_sceneTree->setAlternatingRowColors(true);
    m_sceneTree->setIconSize({16,16});
    connect(m_viewport,&Viewport::wallViewChanged,this,[this]{rebuildOutliner();});
    m_sceneTree->setUniformRowHeights(true);
    m_sceneTree->setMinimumHeight(98);
    auto *model=new QTreeWidgetItem(m_sceneTree,{tr("Model")});
    m_viewsBranch=new QTreeWidgetItem(m_sceneTree,{tr("Views")});
    m_roomBranch=new QTreeWidgetItem(model,{tr("Room shell")});
    m_roomBranch->setIcon(0,outlineIcon("wall"));
    m_furnitureBranch=new QTreeWidgetItem(model,{tr("Furniture")});
    m_bodyBranch=new QTreeWidgetItem(model,{tr("CAD bodies")});
    m_draftBranch=new QTreeWidgetItem(model,{tr("Exact drafting")});
    m_draftBranch->setExpanded(true);
    auto groupFont=m_sceneTree->font();
    groupFont.setWeight(QFont::Medium);
    for(auto *group:{model,m_roomBranch,m_furnitureBranch,m_bodyBranch,m_draftBranch,m_viewsBranch})
        group->setFont(0,groupFont);
    model->setIcon(0,outlineIcon("folders"));
    m_viewsBranch->setIcon(0,outlineIcon("eye"));
    m_draftBranch->setIcon(0,outlineIcon("ruler-measure"));
    m_bodyBranch->setIcon(0,outlineIcon("box"));
    m_furnitureBranch->setIcon(0,outlineIcon("sofa"));
    for (int i=0;i<4;++i) new QTreeWidgetItem(m_roomBranch);
    model->setExpanded(true);
    m_furnitureBranch->setExpanded(true);
    m_bodyBranch->setExpanded(true);
    for (const auto &label : {tr("Plan"),tr("Perspective"),tr("Section…")}) new QTreeWidgetItem(m_viewsBranch,{label});
    const QString roomIcons[]={"wall","door","window","line"};
    for(int i=0;i<4;++i)m_roomBranch->child(i)->setIcon(0,outlineIcon(roomIcons[i]));
    const QString viewIcons[]={"layout-dashboard","cube","cut"};
    for(int i=0;i<3;++i)m_viewsBranch->child(i)->setIcon(0,outlineIcon(viewIcons[i]));
    // A partition can block all picks on the object. The outline offers the
    // same contextual actions without requiring a visible triangle to hit.
    m_sceneTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_sceneTree,&QTreeWidget::customContextMenuRequested,this,[this](QPoint at){
        auto *row=m_sceneTree->itemAt(at);
        if (row && row->data(0,Qt::UserRole+5).isValid()) {
            m_sceneTree->setCurrentItem(row);
            const auto wall=row->data(0,Qt::UserRole+5).toInt();
            if (!m_document.selectPartitionWall(wall)) return;
            if (auto *remove=findChild<QAction *>("edit-delete")) {
                auto *menu=new QMenu(m_sceneTree);
                connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
                menu->addAction(remove);
                menu->popup(m_sceneTree->viewport()->mapToGlobal(at));
            }
            return;
        }
        if(m_mode==ViewMode::Plan)return;
        if(!row || (row->parent()!=m_furnitureBranch && row->parent()!=m_bodyBranch))return;
        const auto id=row->data(0,Qt::UserRole).toString();
        if(!id.isEmpty())m_viewport->objectContextAt(id,m_sceneTree->viewport()->mapToGlobal(at));
    });
    connect(m_sceneTree,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem *item){
        if(item->data(0,Qt::UserRole+4).isValid()) {
            const int index=item->data(0,Qt::UserRole+4).toInt();
            setViewMode(m_last3D);m_viewport->focusRoom(index);return;
        }
        if (item->parent()==m_draftBranch) { m_document.select(item->data(0,Qt::UserRole).toString());editDraftingEntity();return; }
        if (item->parent()!=m_viewsBranch) return;
        const int index=m_viewsBranch->indexOfChild(item);
        setViewMode(index==0?ViewMode::Plan:m_last3D);
        if (index==2) editSection();
    });
    connect(m_sceneTree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item){
        if (!item || item==m_viewsBranch || item->parent()==m_viewsBranch) {
            if (m_document.selectedPartitionWall()>=0) m_document.select({});
            return;
        }
        const auto partition=item->data(0,Qt::UserRole+5);
        const bool roomRow=item==m_roomBranch || item->parent()==m_roomBranch || partition.isValid();
        if (partition.isValid()) m_document.selectPartitionWall(partition.toInt());
        else m_document.select(item->data(0,Qt::UserRole).toString());
        if(roomRow && m_propertiesTabs->isTabVisible(0))m_propertiesTabs->setCurrentIndex(0);
    });
    connect(m_outliner,&QDockWidget::visibilityChanged,this,[this](bool shown) {
        if(shown)syncOutliner();
    });
    auto *browser=new QWidget(m_outliner);
    auto *browserLayout=new QVBoxLayout(browser);browserLayout->setContentsMargins(0,0,0,0);browserLayout->setSpacing(0);
    auto *header=new QWidget(browser);auto *headerLayout=new QHBoxLayout(header);headerLayout->setContentsMargins(6,4,6,4);
    class SceneSearch final : public QLineEdit {
        const QString full, compact;
        void resizeEvent(QResizeEvent *event) override {
            QLineEdit::resizeEvent(event);
            QStyleOptionFrame option;
            initStyleOption(&option);
            const int contentWidth=style()->subElementRect(QStyle::SE_LineEditContents,&option,this).width();
            // Reserve the leading search action and the line edit's text gutter.
            const int room=contentWidth-style()->pixelMetric(QStyle::PM_SmallIconSize,&option,this)-12;
            const auto &hint=fontMetrics().horizontalAdvance(full)<=room?full:compact;
            if(placeholderText()!=hint)setPlaceholderText(hint);
        }
    public:
        SceneSearch(const QString &expanded,const QString &shortHint,QWidget *parent)
            : QLineEdit(parent),full(expanded),compact(shortHint) {
            setPlaceholderText(full);
            setAccessibleName(full);
            setToolTip(full);
        }
    };
    auto *search=new SceneSearch(tr("Search scene"),tr("Search"),header);
    search->setObjectName("scene-search");
    search->addAction(outlineIcon("search"),QLineEdit::LeadingPosition);
    search->setClearButtonEnabled(true);
    headerLayout->addWidget(search,1);
    auto *filter=new QToolButton(header);filter->setText(tr("Filter"));filter->setObjectName("scene-filter");filter->setIcon(outlineIcon("filter"));filter->setToolTip(tr("Filter"));
    auto *menu=new QMenu(filter);
    for(auto *branch:{m_roomBranch,m_furnitureBranch,m_bodyBranch,m_draftBranch,m_viewsBranch}) {
        auto *a=menu->addAction(branch->text(0));a->setCheckable(true);a->setChecked(true);
        connect(a,&QAction::toggled,this,[this,branch](bool visible){if(visible)m_hiddenSceneGroups.remove(branch);else m_hiddenSceneGroups.insert(branch);filterSceneTree();});
    }
    filter->setMenu(menu);filter->setPopupMode(QToolButton::InstantPopup);headerLayout->addWidget(filter);
    connect(search,&QLineEdit::textChanged,this,[this](const QString &value){m_sceneQuery=value;filterSceneTree();});
    browserLayout->addWidget(header);browserLayout->addWidget(m_sceneTree,1);
    m_outliner->setWidget(browser);
    addDockWidget(Qt::RightDockWidgetArea,m_outliner);
    splitDockWidget(m_outliner,m_properties,Qt::Vertical);
    m_outliner->hide();
    m_properties->hide();
}

void Window::rebuildOutliner() {
    const auto room=m_document.room();
    const int counts[]={int(outline(room).size()),int(room.value("doors").toArray().size()),
                        int(room.value("windows").toArray().size()),int(room.value("partitions").toArray().size())};
    const QString names[]={tr("Walls"),tr("Doors"),tr("Windows"),tr("Partitions")};
    for (int i=0;i<4;++i) m_roomBranch->child(i)->setText(0,QString("%1 (%2)").arg(names[i]).arg(counts[i]));
    m_roomBranch->setHidden(outline(room).isEmpty());
    {
        const QSignalBlocker guard(m_sceneTree);
        m_viewsBranch->child(2)->setText(0,m_viewport->wallMode()==Viewport::Section?
            tr("Section %1 at %L2 mm").arg(QString("%1° / %2°").arg(m_viewport->sectionYaw(),0,'f',1).arg(m_viewport->sectionTilt(),0,'f',1)).arg(qRound(m_viewport->sectionOffset()*1000)):tr("Section…"));
        const auto titles=m_viewport->focusRooms();
        while(m_viewsBranch->childCount()>3+titles.size())delete m_viewsBranch->takeChild(3);
        for(int i=0;i<titles.size();++i) {
            auto *row=m_viewsBranch->child(i+3);
            if(!row)row=new QTreeWidgetItem(m_viewsBranch);
            row->setText(0,titles[i]);row->setToolTip(0,tr("Double-click to focus on this room"));
            row->setData(0,Qt::UserRole+4,i);
            row->setIcon(0,outlineIcon(i==m_viewport->focusIndex() && m_viewport->wallMode()==Viewport::ByAngle?"eye":"layout-dashboard"));
        }
        for(int group:{0,3}) {
            auto *branch=m_roomBranch->child(group);
            while(branch->childCount()>counts[group])delete branch->takeChild(branch->childCount()-1);
            for(int i=0;i<counts[group];++i) {
                auto *row=branch->child(i);
                if(!row) {
                    row=new QTreeWidgetItem(branch);
                    auto *eye=new QToolButton(m_sceneTree);
                    eye->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);eye->setCheckable(true);eye->setAutoRaise(true);
                    eye->setIcon(outlineIcon("eye"));eye->setIconSize({15,15});
                    eye->setToolTip(tr("Show or hide this wall in 3D only"));
                    connect(eye,&QToolButton::clicked,this,[this,eye](bool visible){
                        m_viewport->setManualHide(eye->property("wall").toInt(),!visible);
                        if(!visible && m_viewport->wallMode()==Viewport::AllWalls)m_viewport->setWallMode(Viewport::ByAngle);
                    });
                    if (group==3) {
                        // Keep the eye independent from the selectable row.
                        // Its label is drawn by the tree, including selection.
                        auto *holder=new QWidget(m_sceneTree);
                        auto *layout=new QHBoxLayout(holder);
                        layout->setContentsMargins(0,0,0,0);
                        layout->addStretch();
                        layout->addWidget(eye);
                        eye->setToolButtonStyle(Qt::ToolButtonIconOnly);
                        eye->setFixedWidth(22);
                        m_sceneTree->setItemWidget(row,0,holder);
                    } else m_sceneTree->setItemWidget(row,0,eye);
                }
                const int id=group?counts[0]+i:i;
                auto *widget=m_sceneTree->itemWidget(row,0);
                if (!widget) continue;
                auto *eye=group==3?widget->findChild<QToolButton *>():qobject_cast<QToolButton *>(widget);
                if(!eye)continue;
                eye->setObjectName("eye-wall-"+QString::number(id));eye->setProperty("wall",id);
                eye->setChecked(!m_viewport->manuallyHidden(id) || m_viewport->wallMode()==Viewport::AllWalls);
                const auto label=(group?tr("Partition %1"):tr("Wall %1")).arg(i+1);
                row->setData(0,Qt::UserRole+1,label);
                if (group==3) {
                    row->setData(0,Qt::UserRole+5,id);
                    row->setText(0,label);
                    eye->setAccessibleName(label+": "+eye->toolTip());
                } else eye->setText(label);
            }
        }
    }
    QJsonArray items;
    for (auto value : m_document.objects()) {
        const auto item=value.toObject();
        QJsonObject row{{"id",item.value("id")},{"name",objectLabel(item)},{"rawName",item.value("name")},{"kind",item.value("kind")}};
        if (isCad(item)) {
            const auto cad=item.value("cad").toObject();
            row.insert("profile",cad.contains("profile"));
            row.insert("solid",item.value("solid"));
            row.insert("roomPlaced",item.value("roomPlaced").toBool());
            row.insert("holes",cad.value("holes").toArray().size());
        }
        items.append(row);
    }
    for (const auto &entry : m_document.drafting()) {
        const auto entity=entry.toObject();
        items.append(QJsonObject{{"id",entity.value("id")},{"name",entity.value("type")},
                                 {"kind","drafting"}});
    }
    if (items==m_outlinerItems) {
        if (!m_sceneQuery.isEmpty()) filterSceneTree();
        return;
    }
    m_outlinerItems=items;
    const QSignalBlocker block(m_sceneTree);
    qDeleteAll(m_furnitureBranch->takeChildren());
    qDeleteAll(m_bodyBranch->takeChildren());
    qDeleteAll(m_draftBranch->takeChildren());
    for (const auto &entry : items) {
        const auto item=entry.toObject();
        auto *branch=item.value("kind")=="drafting"?m_draftBranch:
            isCad(item) && !item.value("roomPlaced").toBool()?m_bodyBranch:m_furnitureBranch;
        auto *row=new QTreeWidgetItem(branch,{item.value("name").toString()});
        row->setData(0,Qt::UserRole,item.value("id").toString());
        row->setData(0,Qt::UserRole+1,item.value("rawName").toString());
        const auto kind=item.value("kind").toString();
        const auto icon=kind=="drafting"?paletteIcon(":/assets/icons/tabler/polygon.svg"):
            isCad(item) || kind=="import" || kind=="procedural"?paletteIcon(":/assets/icons/tabler/box.svg"):furnitureIcon(kind);
        row->setIcon(0,icon.isNull()?style()->standardIcon(QStyle::SP_FileIcon):icon);
        if (isCad(item)) {
            auto add=[&](const QString &feature) {
                auto *child=new QTreeWidgetItem(row,{feature});
                child->setData(0,Qt::UserRole,item.value("id").toString());
            };
            if (item.value("profile").toBool()) {
                add(tr("Sketch"));
                if (item.value("solid").toBool()) add(tr("Extrude"));
                if (const auto holes=item.value("holes").toInt();holes>0) add(tr("Through holes (%1)").arg(holes));
            } else add(tr("STEP solid"));
        }
    }
    m_furnitureBranch->setText(0,tr("Furniture (%1)").arg(m_furnitureBranch->childCount()));
    m_bodyBranch->setText(0,tr("CAD bodies (%1)").arg(m_bodyBranch->childCount()));
    m_bodyBranch->setHidden(m_bodyBranch->childCount()==0);
    m_draftBranch->setText(0,tr("Exact drafting (%1)").arg(m_draftBranch->childCount()));
    m_draftBranch->setHidden(m_draftBranch->childCount()==0);
    filterSceneTree();
    syncOutliner();
}

void Window::filterSceneTree() {
    if(!m_sceneTree)return;
    const auto query=m_sceneQuery.trimmed();
    const auto match=[&](auto &&self,QTreeWidgetItem *item,bool inherited)->bool {
        const bool own=inherited||item->text(0).contains(query,Qt::CaseInsensitive)||item->data(0,Qt::UserRole+1).toString().contains(query,Qt::CaseInsensitive);
        bool child=false;for(int i=0;i<item->childCount();++i)child=self(self,item->child(i),own)||child;
        const bool empty=(item==m_bodyBranch||item==m_draftBranch||item==m_furnitureBranch)&&item->childCount()==0;
        const bool missingRoom=item==m_roomBranch&&outline(m_document.room()).isEmpty();
        const bool visible=!empty&&!missingRoom&&!m_hiddenSceneGroups.contains(item)&& (query.isEmpty()||own||child);
        item->setHidden(!visible);
        if(!query.isEmpty()&&child)item->setExpanded(true);
        return visible;
    };
    for(int i=0;i<m_sceneTree->topLevelItemCount();++i)match(match,m_sceneTree->topLevelItem(i),query.isEmpty());
}

void Window::syncOutliner() {
    const QSignalBlocker block(m_sceneTree);
    const auto id=m_document.selection();
    const int partition=m_document.selectedPartitionWall();
    if (partition>=0) {
        auto *branch=m_roomBranch->child(3);
        if (auto *row=branch->child(partition-int(outline(m_document.room()).size()))) {
            m_sceneTree->setCurrentItem(row);
            if (m_outliner->isVisible() && !row->isHidden()) {
                for (auto *p=branch;p && !p->isHidden();p=p->parent()) p->setExpanded(true);
                m_sceneTree->scrollToItem(row);
            }
        }
        return;
    }
    if (id.isEmpty()) {
        const auto *current=m_sceneTree->currentItem();
        if (current && (!current->data(0,Qt::UserRole).toString().isEmpty() ||
                        current->data(0,Qt::UserRole+5).isValid())) m_sceneTree->setCurrentItem(nullptr);
        return;
    }
    const auto *current=m_sceneTree->currentItem();
    if (current && current->data(0,Qt::UserRole).toString()==id) {
        if(m_outliner->isVisible() && !current->isHidden()) {
            for(auto *p=current->parent();p && !p->isHidden();p=p->parent())p->setExpanded(true);
            m_sceneTree->scrollToItem(current);
        }
        return;
    }
    for (auto *branch : {m_furnitureBranch,m_bodyBranch,m_draftBranch}) for (int i=0;i<branch->childCount();++i) {
        auto *row=branch->child(i);
        if (row->data(0,Qt::UserRole).toString()!=id) continue;
        if (m_outliner->isVisible()) {
            branch->parent()->setExpanded(true);
            branch->setExpanded(true);
            m_sceneTree->scrollToItem(row);
        }
        m_sceneTree->setCurrentItem(row);
        return;
    }
}
}
