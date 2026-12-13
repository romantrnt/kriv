#include "window.hpp"
#include <QCoreApplication>
#include "ui_icons.hpp"
#include "cad.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace kriv {
namespace {
QDoubleSpinBox *millimetres(QWidget *parent,const QString &name,double initial,double minimum=.5) {
    auto *entry=new QDoubleSpinBox(parent);
    entry->setObjectName(name);
    entry->setRange(minimum,30000);
    entry->setDecimals(2);
    entry->setValue(initial);
    entry->setSuffix(QCoreApplication::translate("Units"," mm"));
    entry->setKeyboardTracking(false);
    return entry;
}
void dialogError(QLabel *label,const QString &message) {
    label->setText(message);
    label->setToolTip(message);
    label->setMinimumHeight(label->heightForWidth(label->width()));
    label->window()->adjustSize();
}
}

void Window::addCadActions(QMenu *file,QMenu *insert) {
    auto *beforeQuit=file->actions().last();
    auto *empty=new QAction(tr("New empty model"),this);
    empty->setShortcut(QKeySequence("Ctrl+Shift+N"));
    empty->setObjectName("new-empty-model");
    connect(empty,&QAction::triggered,this,[this] {
        if (!canReplace()) return;
        removeRecovery();
        m_document.newModel();
        setViewMode(ViewMode::Plan);
        m_plan->drawRoom(false);
        statusBar()->showMessage(tr("Draw a room (D), open the furniture library (L), or draw a profile (G)."),9000);
    });
    file->insertAction(beforeQuit,empty);
    auto *read=new QAction(tr("Import STEP solid…"),this);
    read->setObjectName("import-step");
    read->setShortcut(QKeySequence("Ctrl+Shift+I"));
    connect(read,&QAction::triggered,this,&Window::openStep);
    file->insertAction(beforeQuit,read);
    m_stepExport=new QAction(tr("Export selected solid as STEP…"),this);
    m_stepExport->setObjectName("export-step");
    m_stepExport->setShortcut(QKeySequence("Ctrl+Shift+E"));
    m_stepExport->setEnabled(false);
    connect(m_stepExport,&QAction::triggered,this,&Window::writeStep);
    file->insertAction(beforeQuit,m_stepExport);
    file->insertSeparator(beforeQuit);

    insert->addSeparator();
    auto icon=[](const QString &id) { return paletteIcon(":/assets/icons/tabler/"+id+".svg"); };
    auto *profile=insert->addAction(icon("polygon"),tr("Draw profile"),QKeySequence("G"),this,[this]{
        setViewMode(ViewMode::Plan);
        m_selectAction->setChecked(true);
        m_plan->drawProfile();
    });
    profile->setObjectName("draw-profile");
    m_constraintsAction=insert->addAction(tr("Sketch constraints…"),QKeySequence("K"),this,&Window::editSketchConstraints);
    m_constraintsAction->setObjectName("edit-sketch-constraints");
    m_constraintsAction->setEnabled(false);
    m_extrudeAction=insert->addAction(icon("box"),tr("Extrude profile…"),QKeySequence("E"),this,&Window::extrudeProfile);
    m_extrudeAction->setObjectName("extrude-profile");
    m_holeAction=insert->addAction(icon("circle-dot"),tr("Through hole…"),QKeySequence("H"),this,[this]{editCadHole();});
    m_holeAction->setObjectName("create-hole");
    m_extrudeAction->setEnabled(false);
    m_holeAction->setEnabled(false);
    m_cadPlacementAction=insert->addAction(tr("Place CAD body in room…"),QKeySequence("Shift+B"),this,[this] {
        const auto item=m_document.selectedObject();
        if (item.value("roomPlaced").toBool()) {
            if (m_document.releaseCadRoomPlacement())
                statusBar()->showMessage(tr("Released room placement. The CAD body stays in place."),6000);
            return;
        }
        setViewMode(ViewMode::Plan);
        m_selectAction->setChecked(true);
        m_plan->armCadPlacement();
    });
    m_cadPlacementAction->setObjectName("place-cad-in-room");
    m_cadPlacementAction->setEnabled(false);
    m_toolbar->addSeparator();
    m_toolbar->addActions({profile,m_extrudeAction,m_holeAction});
}

void Window::extrudeProfile() {
    const auto item=m_document.selectedObject();
    auto cad=item.value("cad").toObject();
    if (!isCad(item) || !cad.contains("profile")) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Extrude profile");
    auto *layout=new QFormLayout(&dialog);
    auto *height=millimetres(&dialog,"extrusion-height",std::max(8.0,cad.value("height").toDouble()),.02);
    if (cad.value("height").toDouble()>0) height->setValue(cad.value("height").toDouble());
    layout->addRow("Depth",height);
    auto *message=new QLabel(&dialog);
    message->setWordWrap(true);
    message->setMinimumWidth(270);
    layout->addRow(message);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    layout->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        cad.insert("height",height->value());
        QString error;
        if (!m_document.editCad(item.value("id").toString(),cad,"Extrude profile",&error)) {
            dialogError(message,error);
            return;
        }
        dialog.accept();
    });
    height->selectAll();
    if (dialog.exec()==QDialog::Accepted) {
        if (m_mode==ViewMode::Plan) {
            setViewMode(m_last3D);
            m_viewport->frameSelection();
        }
        m_properties->show();
        statusBar()->showMessage(QString("Extrusion set to %1 mm.").arg(height->value()),5000);
    }
}

void Window::editCadHole(int index) {
    const auto item=m_document.selectedObject();
    auto cad=item.value("cad").toObject();
    if (!isCad(item) || !cad.contains("profile") || !item.value("solid").toBool()) return;
    auto holes=cad.value("holes").toArray();
    if (index>=holes.size()) return;
    const auto current=index<0?QJsonObject{}:holes[index].toObject();
    const auto centre=QPointF(cad.value("width").toDouble()*.5,cad.value("depth").toDouble()*.5);
    QDialog dialog(this);
    dialog.setWindowTitle(index<0?"Add through hole":"Edit through hole");
    auto *layout=new QFormLayout(&dialog);
    auto *diameter=millimetres(&dialog,"hole-diameter",current.value("diameter").toDouble(10));
    const double minimum=cad.contains("sketch")?-60000:0;
    auto *x=millimetres(&dialog,"hole-x",0,minimum);
    auto *z=millimetres(&dialog,"hole-z",0,minimum);
    if (cad.contains("sketch")) {
        x->setMaximum(60000);
        z->setMaximum(60000);
    }
    x->setDecimals(3);
    z->setDecimals(3);
    auto *centered=new QCheckBox("Follow profile centre",&dialog);
    centered->setObjectName("hole-centred");
    centered->setChecked(current.value("centered").toBool(index<0));

    QPointF exactPosition, displayedPosition;
    auto showPosition=[&](QPointF position) {
        exactPosition=position;
        x->setValue(position.x());
        z->setValue(position.y());
        displayedPosition={x->value(),z->value()};
    };
    auto lockPosition=[&](bool locked) {
        if (locked) showPosition(centre);
        x->setDisabled(locked);
        z->setDisabled(locked);
    };
    if (!centered->isChecked()) showPosition(holeCentre(cad,current));
    lockPosition(centered->isChecked());
    connect(centered,&QCheckBox::toggled,&dialog,lockPosition);
    layout->addRow("Diameter",diameter);
    layout->addRow(centered);
    layout->addRow("X from profile origin",x);
    layout->addRow("Y from profile origin",z);
    auto *message=new QLabel(&dialog);
    message->setMinimumWidth(290);
    message->setWordWrap(true);
    layout->addRow(message);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    layout->addRow(buttons);
    QWidget::setTabOrder(diameter,centered);
    QWidget::setTabOrder(centered,x);
    QWidget::setTabOrder(x,z);
    QWidget::setTabOrder(z,buttons->button(QDialogButtonBox::Ok));
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    auto commit=[&](QJsonArray next,const QString &label) {
        cad.insert("holes",next);
        QString error;
        if (!m_document.editCad(item.value("id").toString(),cad,label,&error)) {
            dialogError(message,error);
            return;
        }
        statusBar()->showMessage(label,5000);
        dialog.accept();
    };
    if (index>=0) {
        const bool suppressed=current.value("suppressed").toBool();
        auto *toggle=buttons->addButton(suppressed?"Resume hole":"Suppress hole",QDialogButtonBox::ActionRole);
        toggle->setObjectName("toggle-through-hole");
        connect(toggle,&QPushButton::clicked,&dialog,[&,suppressed]{
            auto staged=holes;
            auto next=current;
            if (suppressed) next.remove("suppressed");
            else next.insert("suppressed",true);
            staged.replace(index,next);
            commit(staged,QString("Through hole %1 %2.").arg(index+1).arg(suppressed?"resumed":"suppressed"));
        });
        auto *remove=buttons->addButton("Remove hole",QDialogButtonBox::DestructiveRole);
        connect(remove,&QPushButton::clicked,&dialog,[&]{
            auto staged=holes;
            staged.removeAt(index);
            commit(staged,QString("Through hole %1 removed.").arg(index+1));
        });
    }
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        // Leaving a displayed value alone keeps its exact coordinate, even
        // if the spin box rounds a fractional micrometre for display.
        QPointF position(x->value()==displayedPosition.x()?exactPosition.x():x->value(),
                         z->value()==displayedPosition.y()?exactPosition.y():z->value());
        if (centered->isChecked()) position=centre;
        QJsonObject next{{"diameter",diameter->value()},{"x",position.x()},{"z",position.y()},
                               {"centered",centered->isChecked()}};
        if (current.value("suppressed").toBool()) next.insert("suppressed",true);
        auto staged=holes;
        if (index<0) staged.append(next);
        else staged.replace(index,next);
        commit(staged,index<0?QString("Through hole %1 added.").arg(staged.size()):
                             QString("Through hole %1 updated.").arg(index+1));
    });
    diameter->setFocus(Qt::OtherFocusReason);
    diameter->selectAll();
    if (dialog.exec()==QDialog::Accepted) m_properties->show();
}

void Window::openStep() {
    const auto path=QFileDialog::getOpenFileName(this,"Import STEP solid",{},"STEP (*.step *.stp)");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size()>4'000'000) {
        QMessageBox::warning(this,"Import STEP solid","Choose a readable STEP file up to 4 MB.");
        return;
    }
    QString error;
    if (!m_document.importStep(file.readAll(),QFileInfo(path).completeBaseName(),&error))
        QMessageBox::warning(this,"Import STEP solid",error);
    else {
        setViewMode(m_last3D);
        m_viewport->frameSelection();
        m_properties->show();
        statusBar()->showMessage("Imported STEP solid.",5000);
    }
}

void Window::writeStep() {
    const auto item=m_document.selectedObject();
    if (!isCad(item) || !item.value("solid").toBool()) return;
    auto path=QFileDialog::getSaveFileName(this,"Export selected solid as STEP",item.value("name").toString()+".step","STEP (*.step *.stp)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".step",Qt::CaseInsensitive) && !path.endsWith(".stp",Qt::CaseInsensitive)) path+=".step";
    QString error;
    if (!exportCadStep(item,path,&error)) QMessageBox::warning(this,"Export STEP solid",error);
    else statusBar()->showMessage("Exported "+QFileInfo(path).fileName(),6000);
}

QWidget *Window::buildCadProperties() {
    auto *box=new QGroupBox(tr("Features"));
    box->setObjectName("cad-properties");
    auto *layout=new QVBoxLayout(box);
    layout->setContentsMargins(6,7,6,6);
    layout->setSpacing(5);
    m_features=new QTreeWidget(box);
    m_features->setObjectName("cad-history");
    m_features->setColumnCount(2);
    m_features->setHeaderHidden(true);
    m_features->setRootIsDecorated(false);
    m_features->header()->setMinimumSectionSize(0);
    m_features->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    m_features->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    m_features->setToolTip(tr("Double-click a feature to edit its parameters."));
    layout->addWidget(m_features);
    m_featureEditButton=new QPushButton(tr("Edit feature…"),box);
    m_featureEditButton->setObjectName("edit-selected-feature");
    layout->addWidget(m_featureEditButton);
    connect(m_featureEditButton,&QPushButton::clicked,this,&Window::editSelectedFeature);
    connect(m_features,&QTreeWidget::currentItemChanged,this,[this](const QTreeWidgetItem *row) {
        m_featureEditButton->setVisible(row && row->data(0,Qt::UserRole).toInt()!=-3);
    });
    connect(m_features,&QTreeWidget::itemDoubleClicked,this,&Window::editSelectedFeature);
    m_cadForm=new QFormLayout;
    m_cadForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_cadForm->setContentsMargins(0,0,0,0);
    for (const auto &key : {QString("width"),QString("depth"),QString("height")}) {
        auto *field=millimetres(box,"cad-"+key,10,key=="height"?.02:.5);
        const auto label=key=="width"?tr("Width"):key=="depth"?tr("Length"):tr("Extrusion");
        m_cadForm->addRow(label,field);
        m_cadFields.insert(key,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,key](double value) {
            const auto item=m_document.selectedObject();
            if (!isCad(item) || !item.value("cad").toObject().contains("profile")) return;
            auto cad=item.value("cad").toObject();
            cad.insert(key,value);
            QString error;
            if (!m_document.editCad(item.value("id").toString(),cad,"Change body dimension",&error)) {
                refreshCadProperties(item);
                statusBar()->showMessage(error,8500);
            } else statusBar()->showMessage(tr("Dimension set to %1 mm.").arg(value),3500);
        });
    }
    layout->addLayout(m_cadForm);
    m_cadStats=new QLabel(box);
    m_cadStats->setWordWrap(true);
    layout->addWidget(m_cadStats);
    auto *paint=new QPushButton(tr("Material colour…"),box);
    connect(paint,&QPushButton::clicked,this,[this]{
        auto item=m_document.selectedObject();
        if (!isCad(item)) return;
        const auto colour=QColorDialog::getColor(QColor(item.value("color").toString()),this,tr("Body material colour"));
        if (!colour.isValid()) return;
        item.insert("color",colour.name());
        m_document.move(item);
    });
    layout->addWidget(paint);
    m_cadPlacementButton=new QPushButton(box);
    m_cadPlacementButton->setObjectName("cad-placement-button");
    m_cadPlacementButton->setToolTip(tr("Place this body in the room and keep its editable CAD features."));
    layout->addWidget(m_cadPlacementButton);
    connect(m_cadPlacementButton,&QPushButton::clicked,this,[this] { m_cadPlacementAction->trigger(); });
    box->hide();
    return box;
}

void Window::editSelectedFeature() {
    const auto *row=m_features->currentItem();
    if (!row) return;
    const int feature=row->data(0,Qt::UserRole).toInt();
    if (feature==-1) editSketchConstraints();
    else if (feature==-2) extrudeProfile();
    else if (feature>=0) editCadHole(feature);
}

void Window::refreshCadProperties(const QJsonObject &item) {
    if (!m_cadPane) return;
    const auto cad=item.value("cad").toObject();
    const bool body=isCad(item),profile=body && cad.contains("profile"),solid=body && item.value("solid").toBool();
    m_cadPane->setVisible(body);
    if (m_extrudeAction) m_extrudeAction->setEnabled(profile);
    if (m_holeAction) m_holeAction->setEnabled(profile && solid);
    if (m_constraintsAction) m_constraintsAction->setEnabled(profile);
    if (m_stepExport) m_stepExport->setEnabled(solid);
    const bool placed=item.value("roomPlaced").toBool();
    const bool canPlace=solid && !outline(m_document.room()).isEmpty();
    if (m_cadPlacementAction) {
        m_cadPlacementAction->setText(placed?tr("Release room placement"):tr("Place CAD body in room…"));
        m_cadPlacementAction->setEnabled(canPlace);
    }
    m_cadPlacementButton->setText(placed?tr("Release room placement"):tr("Place in room…"));
    m_cadPlacementButton->setVisible(canPlace);
    if (!body) return;

    auto *previous=m_features->currentItem();
    const int selected=previous?previous->data(0,Qt::UserRole).toInt():-3;
    const QSignalBlocker tree(m_features);
    m_features->clear();
    auto addRow=[&](const QString &name,const QString &value,int feature) {
        auto *entry=new QTreeWidgetItem(m_features,{name,value});
        entry->setToolTip(0,name+"\n"+value);
        entry->setData(0,Qt::UserRole,feature);
        if (feature==selected && feature!=-3) m_features->setCurrentItem(entry);
    };
    if (profile) {
        const auto sketch=cad.value("sketch").toObject();
        const auto summary=sketch.isEmpty()?tr("%1 corners").arg(cad.value("profile").toArray().size()):
            tr("%1 constraints").arg(sketch.value("constraints").toArray().size());
        addRow(tr("Sketch"),summary,-1);
        if (solid) addRow(tr("Extrude"),tr("%1 mm").arg(cad.value("height").toDouble()),-2);
        const auto holes=cad.value("holes").toArray();
        for (int i=0;i<holes.size();++i) {
            const auto hole=holes[i].toObject();
            const auto value=hole.value("suppressed").toBool()?tr("Suppressed"):QString("⌀%1").arg(hole.value("diameter").toDouble());
            addRow(tr("Through hole %1").arg(i+1),value,i);
        }
        m_featureEditButton->setVisible(m_features->currentItem()!=nullptr);
    } else {
        addRow(tr("Imported STEP"),tr("Solid"),-3);
        m_featureEditButton->hide();
    }
    m_features->setFixedHeight(std::clamp(m_features->topLevelItemCount(),1,5)*(m_features->fontMetrics().height()+4)+4);
    for (auto i=m_cadFields.constBegin();i!=m_cadFields.constEnd();++i) {
        const QSignalBlocker field(i.value());
        m_cadForm->setRowVisible(i.value(),profile && (i.key()!="height" || solid));
        i.value()->setReadOnly(cad.contains("sketch") && i.key()!="height");
        i.value()->setValue(cad.value(i.key()).toDouble());
    }
    const auto shape=evaluateCad(cad);
    if (shape && solid) {
        const auto size=shape->sizeMm;
        m_cadStats->setText(tr("%L1 × %L2 × %L3 mm\nVolume %L4 mm³\nValid solid")
            .arg(size.x(),0,'f',2).arg(size.z(),0,'f',2).arg(size.y(),0,'f',2).arg(shape->volumeMm3,0,'f',2)
            +(placed?tr("\nPlaced in this room"):""));
    } else m_cadStats->setText(tr("Closed profile"));
}
}
