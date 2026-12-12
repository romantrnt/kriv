#include "window.hpp"
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace kriv {
namespace {
QWidget *section(QVBoxLayout *parent,const QString &title,const char *name) {
    auto *heading=new QToolButton;
    heading->setText(title);
    heading->setObjectName(name);
    heading->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    heading->setArrowType(Qt::DownArrow);
    heading->setCheckable(true);
    heading->setChecked(true);
    heading->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);
    auto *body=new QWidget;
    parent->addWidget(heading);
    parent->addWidget(body);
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
    auto *layout=new QVBoxLayout(body);
    layout->setContentsMargins(5,5,5,5);
    layout->setSpacing(5);
    scroll->setWidget(body);
    tabs->addTab(scroll,label);
    return layout;
}
}

void Window::buildProperties() {
    m_properties=new QDockWidget("Properties",this);
    m_properties->setObjectName("properties");
    m_properties->setAllowedAreas(Qt::LeftDockWidgetArea|Qt::RightDockWidgetArea);
    m_propertiesTabs=new QTabWidget(m_properties);
    m_propertiesTabs->setObjectName("properties-tabs");
    m_propertiesTabs->setMinimumWidth(218);

    auto *roomTab=tab(m_propertiesTabs,"Room");
    auto *room=section(roomTab,"Dimensions","room-dimensions-section");
    auto *roomForm=new QFormLayout(room);
    m_roomMetrics=new QLabel(room);
    m_roomMetrics->setWordWrap(true);
    roomForm->addRow(m_roomMetrics);
    m_thickness=new QDoubleSpinBox(room);
    m_thickness->setObjectName("wall-thickness");
    m_thickness->setRange(60,500);
    m_thickness->setSuffix(" mm");
    m_thickness->setDecimals(0);
    m_thickness->setSingleStep(10);
    m_thickness->setKeyboardTracking(false);
    roomForm->addRow("Wall thickness",m_thickness);
    auto *planTools=section(roomTab,"Checks and measurements","room-checks-section");
    auto *roomTools=new QVBoxLayout(planTools);
    roomTools->setContentsMargins(4,4,4,8);
    auto *measurement=new QPushButton("Assign measurement…",planTools);
    auto *sweep=new QPushButton("Door sweep",planTools);
    auto *passage=new QPushButton("Passage width…",planTools);
    for (auto *button : {measurement,sweep,passage}) roomTools->addWidget(button);
    connect(measurement,&QPushButton::clicked,this,&Window::assignMeasurement);
    connect(sweep,&QPushButton::clicked,this,&Window::showDoorSweep);
    connect(passage,&QPushButton::clicked,this,&Window::showWalkable);
    roomTab->addStretch();

    auto *itemTab=tab(m_propertiesTabs,"Item");
    auto *context=section(itemTab,"Selection","item-selection-section");
    auto *selected=new QVBoxLayout(context);
    m_inspectorName=new QLabel(context);
    m_inspectorDetails=new QLabel(context);
    m_inspectorDetails->setWordWrap(true);
    selected->addWidget(m_inspectorName);
    selected->addWidget(m_inspectorDetails);
    auto *transform=section(itemTab,"Transform","item-transform-section");
    auto *itemForm=new QFormLayout(transform);
    for (const QString key : {"x","z","y","angle"}) {
        const bool angle=key=="angle";
        auto *field=new QDoubleSpinBox(transform);
        field->setObjectName("item-transform-"+key);
        field->setDecimals(1);
        field->setKeyboardTracking(false);
        field->setRange(angle?-360:key=="y"?0:-30000,angle?360:key=="y"?6000:30000);
        field->setSingleStep(angle?5:10);
        field->setSuffix(angle?"°":" mm");
        itemForm->addRow(angle?"Rotation":key=="y"?"Elevation":key.toUpper(),field);
        m_transformFields.insert(key,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,key,angle](double value){
            auto item=m_document.selectedObject();
            if (item.isEmpty()) return;
            item.insert(key,angle?value:value/1000);
            QString error;
            if (item.value("y").toDouble()+item.value("h").toDouble()>m_document.room().value("height").toDouble())
                error="The item would extend through the ceiling.";
            else if (m_document.fits(item,&error) && m_document.move(item)) return;
            updateProperties();
            if (!error.isEmpty()) statusBar()->showMessage(error,6500);
        });
    }
    itemTab->addStretch();

    auto *lightTab=tab(m_propertiesTabs,"Lighting");
    auto *light=section(lightTab,"Scene light","lighting-section");
    auto *lightForm=new QFormLayout(light);
    m_lighting=new QComboBox(light);
    m_lighting->setObjectName("light-preset");
    m_lighting->addItems({"Afternoon","Overcast","After dark"});
    lightForm->addRow("Preset",m_lighting);
    auto *graph=new QPushButton("Edit in Blender…",light);
    lightForm->addRow(graph);
    connect(graph,&QPushButton::clicked,this,&Window::openLightGraph);
    lightTab->addStretch();
    m_propertiesTabs->setTabVisible(1,false);

    connect(m_thickness,&QDoubleSpinBox::valueChanged,this,[this](double value){
        QString error;
        if (!m_document.setThickness(value/1000.0,&error)) {
            updateProperties();
            statusBar()->showMessage(error,5000);
        }
    });
    connect(m_lighting,&QComboBox::currentIndexChanged,&m_document,&Document::setLighting);
    m_properties->setWidget(m_propertiesTabs);
    addDockWidget(Qt::RightDockWidgetArea,m_properties);
    m_properties->hide();
}

void Window::updateProperties() {
    const auto room=m_document.room();
    const auto selected=m_document.selectedObject();
    const auto id=selected.value("id").toString();
    m_propertiesTabs->setTabVisible(1,!id.isEmpty());
    if (id!=m_inspectedId) {
        if (!id.isEmpty()) m_propertiesTabs->setCurrentIndex(1);
        else if (m_propertiesTabs->currentIndex()!=2) m_propertiesTabs->setCurrentIndex(0);
        m_inspectedId=id;
    }
    m_roomMetrics->setText(QString("%1 m² finished\nCeiling %2 m")
        .arg(finishedArea(room),0,'f',2).arg(room.value("height").toDouble(),0,'f',2));
    if (!selected.isEmpty()) {
        m_inspectorName->setText(selected.value("name").toString());
        m_inspectorDetails->setText(QString("%1 × %2 m")
            .arg(selected.value("w").toDouble(),0,'f',2).arg(selected.value("d").toDouble(),0,'f',2));
        for (auto i=m_transformFields.constBegin();i!=m_transformFields.constEnd();++i) {
            const QSignalBlocker field(i.value());
            i.value()->setValue(selected.value(i.key()).toDouble()*(i.key()=="angle"?1:1000));
        }
    }
    const QSignalBlocker thickness(m_thickness),lighting(m_lighting);
    m_thickness->setValue(room.value("thickness").toDouble()*1000);
    m_lighting->setCurrentIndex(room.value("lighting").toInt());
}

void Window::buildOutliner() {
    m_outliner=new QDockWidget("Outliner",this);
    m_outliner->setObjectName("outliner");
    m_outliner->setAllowedAreas(Qt::RightDockWidgetArea|Qt::LeftDockWidgetArea);
    m_sceneTree=new QTreeWidget(m_outliner);
    m_sceneTree->setObjectName("scene-tree");
    m_sceneTree->setHeaderHidden(true);
    m_sceneTree->setUniformRowHeights(true);
    m_sceneTree->setMinimumHeight(98);
    m_roomBranch=new QTreeWidgetItem(m_sceneTree,{"Room shell"});
    m_roomBranch->setIcon(0,style()->standardIcon(QStyle::SP_DirIcon));
    m_furnitureBranch=new QTreeWidgetItem(m_sceneTree,{"Furniture"});
    m_furnitureBranch->setIcon(0,style()->standardIcon(QStyle::SP_DirIcon));
    for (int i=0;i<4;++i) new QTreeWidgetItem(m_roomBranch);
    m_furnitureBranch->setExpanded(true);
    connect(m_sceneTree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item){
        if (item) m_document.select(item->data(0,Qt::UserRole).toString());
    });
    m_outliner->setWidget(m_sceneTree);
    addDockWidget(Qt::RightDockWidgetArea,m_outliner);
    splitDockWidget(m_outliner,m_properties,Qt::Vertical);
    m_outliner->hide();
    m_properties->hide();
}

void Window::rebuildOutliner() {
    const auto room=m_document.room();
    const int counts[]={int(outline(room).size()),int(room.value("doors").toArray().size()),
                        int(room.value("windows").toArray().size()),int(room.value("partitions").toArray().size())};
    const QString names[]={"Walls","Doors","Windows","Partitions"};
    for (int i=0;i<4;++i) m_roomBranch->child(i)->setText(0,QString("%1 (%2)").arg(names[i]).arg(counts[i]));
    QJsonArray items;
    for (auto value : m_document.objects()) {
        const auto item=value.toObject();
        items.append(QJsonObject{{"id",item.value("id")},{"name",item.value("name")},{"kind",item.value("kind")}});
    }
    if (items==m_outlinerItems) return;
    m_outlinerItems=items;
    const QSignalBlocker block(m_sceneTree);
    qDeleteAll(m_furnitureBranch->takeChildren());
    m_furnitureBranch->setText(0,QString("Furniture (%1)").arg(items.size()));
    for (const auto &entry : items) {
        const auto item=entry.toObject();
        auto *row=new QTreeWidgetItem(m_furnitureBranch,{item.value("name").toString()});
        row->setData(0,Qt::UserRole,item.value("id"));
        const auto icon=QIcon(":/assets/icons/"+item.value("kind").toString()+".svg");
        row->setIcon(0,icon.isNull()?style()->standardIcon(QStyle::SP_FileIcon):icon);
    }
    syncOutliner();
}

void Window::syncOutliner() {
    const QSignalBlocker block(m_sceneTree);
    const auto id=m_document.selection();
    if (id.isEmpty()) {
        const auto *current=m_sceneTree->currentItem();
        if (current && !current->data(0,Qt::UserRole).toString().isEmpty()) m_sceneTree->setCurrentItem(nullptr);
        return;
    }
    for (int i=0;i<m_furnitureBranch->childCount();++i) {
        auto *row=m_furnitureBranch->child(i);
        if (row->data(0,Qt::UserRole).toString()!=id) continue;
        m_sceneTree->setCurrentItem(row);
        if (m_outliner->isVisible()) m_sceneTree->scrollToItem(row);
        break;
    }
}
}
