#include "window.hpp"
#include "user_settings.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStatusBar>

namespace kriv {
namespace {
QDoubleSpinBox *field(QFormLayout *layout,const QString &label,const char *name,
                      double value,double maximum,QString suffix=" mm") {
    auto *input=new QDoubleSpinBox;
    input->setObjectName(name);
    input->setDecimals(1);
    input->setRange(0,maximum);
    input->setSuffix(suffix);
    input->setSingleStep(suffix==" mm"?10:5);
    input->setValue(value);
    input->setKeyboardTracking(false);
    layout->addRow(label,input);
    return input;
}
}

void Window::editOpening(OpeningRef ref,const QJsonObject &current) {
    QDialog dialog(this);
    dialog.setObjectName("opening-editor");
    dialog.setWindowTitle(ref.window?"Window opening":"Door opening");
    auto *form=new QFormLayout(&dialog);
    const auto run=wallAxis(m_document.room(),ref.wall).length()*1000;
    auto *width=field(form,"Width","opening-width",current.value("width").toDouble()*1000,run);
    auto *offset=field(form,"Centre from wall start","opening-offset",current.value("offset").toDouble()*1000,run);
    auto *height=field(form,"Height","opening-height",current.value("height").toDouble()*1000,6000);
    QDoubleSpinBox *sill=nullptr,*angle=nullptr;
    QCheckBox *right=nullptr,*out=nullptr;
    if (ref.window) {
        sill=field(form,"Sill","opening-sill",current.value("sill").toDouble()*1000,6000);
    } else {
        angle=field(form,"Leaf position","opening-angle",current.value("angle").toDouble(),90,"°");
        right=new QCheckBox("Hinge at far end",&dialog);
        right->setChecked(current.value("rightHinge").toBool());
        out=new QCheckBox("Open to the other side",&dialog);
        out->setChecked(current.value("outward").toBool());
        form->addRow(right);
        form->addRow(out);
    }
    auto *feedback=new QLabel(&dialog);
    feedback->setWordWrap(true);
    form->addRow(feedback);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Apply|QDialogButtonBox::Cancel,&dialog);
    auto *apply=buttons->button(QDialogButtonBox::Apply);
    apply->setDefault(true);
    form->addRow(buttons);
    if (ref.index>=0) {
        auto *remove=buttons->addButton("Remove opening",QDialogButtonBox::DestructiveRole);
        connect(remove,&QPushButton::clicked,&dialog,[&] {
            QString error;
            if (m_document.setOpening(ref,{},&error)) dialog.accept();
            else feedback->setText(error);
        });
    }
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(apply,&QPushButton::clicked,&dialog,[&] {
        auto opening=current;
        for (auto *input : {width,offset,height,sill,angle}) if (input) input->interpretText();
        opening.insert("width",width->value()/1000);
        opening.insert("offset",offset->value()/1000);
        opening.insert("height",height->value()/1000);
        if (sill) opening.insert("sill",sill->value()/1000);
        else {
            opening.insert("angle",angle->value());
            opening.insert("rightHinge",right->isChecked());
            opening.insert("outward",out->isChecked());
        }
        QString error;
        if (!m_document.setOpening(ref,opening,&error)) { feedback->setText(error); return; }
        dialog.accept();
    });
    dialog.exec();
}
void Window::importFurniture() {
    const auto path=QFileDialog::getOpenFileName(this,"Import furniture",{},"Binary glTF (*.glb)");
    if (path.isEmpty()) return;
    QFile source(path);
    if (!source.open(QIODevice::ReadOnly) || source.size()>20'000'000) {
        QMessageBox::warning(this,"Import furniture","Choose a readable GLB up to 20 MB.");
        return;
    }
    const auto bytes=source.readAll();
    QString error;
    const auto roots=readGlb(bytes,&error);
    if (roots.isEmpty()) { QMessageBox::warning(this,"Import furniture",error); return; }
    QDialog editor(this);
    editor.setWindowTitle("Import embedded furniture");
    auto *form=new QFormLayout(&editor);
    auto *selected=new QComboBox(&editor);
    for (int i=0;i<roots.size();++i)
        if (!roots[i].architecture && !roots[i].mesh.isEmpty()) selected->addItem(roots[i].name,i);
    if (!selected->count()) {
        QMessageBox::information(this,"Import furniture","This GLB contains no furniture mesh roots.");
        return;
    }
    form->addRow("Mesh",selected);
    auto *scale=new QDoubleSpinBox(&editor);
    scale->setDecimals(3);
    scale->setRange(.001,1000);
    scale->setValue(1.0);
    form->addRow("Metres per source unit",scale);
    auto *info=new QLabel(&editor);
    info->setWordWrap(true);
    form->addRow(info);
    auto refresh=[&] {
        const auto &root=roots[selected->currentData().toInt()];
        const auto size=(root.maximum-root.minimum)*scale->value();
        auto description=QString("%1 × %2 × %3 m").arg(size.x(),0,'f',2).arg(size.z(),0,'f',2).arg(size.y(),0,'f',2);
        if (!root.materialNotices.isEmpty()) description+="\n"+root.materialNotices.join('\n');
        info->setText(description);
    };
    connect(scale,&QDoubleSpinBox::valueChanged,&editor,refresh);
    connect(selected,&QComboBox::currentIndexChanged,&editor,refresh);
    refresh();
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&editor);
    buttons->button(QDialogButtonBox::Ok)->setText("Embed and place");
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&editor,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&editor,[&] {
        if (m_document.addImported(bytes,selected->currentData().toInt(),scale->value(),&error)) editor.accept();
        else info->setText(error);
    });
    editor.exec();
}
void Window::exportBlender() {
    auto path=QFileDialog::getSaveFileName(this,"Export Blender scene",m_document.name()+".glb","Binary glTF (*.glb)");
    if (path.isEmpty()) return;
    if (!path.endsWith(".glb",Qt::CaseInsensitive)) path+=".glb";
    QString error;
    if (!m_viewport->exportBlender(path,&error)) { QMessageBox::warning(this,"Export Blender scene",error); return; }
    statusBar()->showMessage("Exported "+QFileInfo(path).fileName(),8000);
}
void Window::showDoorSweep() {
    setViewMode(ViewMode::Plan);
    const auto room=m_document.room();
    const auto openings=roomOpenings(room);
    RoomOpening door{};
    for (const auto &entry : openings) {
        if (entry.ref.window) continue;
        if (door.data.isEmpty() || entry.ref.wall==m_plan->selectedWall()) door=entry;
        if (entry.ref.wall==m_plan->selectedWall()) break;
    }
    const auto result=checkDoor(room,m_document.objects(),door);
    m_plan->showDoorCheck(result);
    if (!result.exists) statusBar()->showMessage("Add a door before checking its swing.",6500);
    else if (result.blockedBy.isEmpty()) statusBar()->showMessage("Door swing clear to 90°.",10000);
    else statusBar()->showMessage(QString("Door first touches %1 at %2°.").arg(result.blockedBy).arg(result.degrees),10000);
}
void Window::showWalkable() {
    setViewMode(ViewMode::Plan);
    bool ok=false;
    const auto mm=QInputDialog::getInt(this,"Check passage","Clear width in mm",800,350,2500,50,&ok);
    if (!ok) return;
    const auto result=checkPassage(m_document.room(),m_document.objects(),mm/1000.0);
    m_plan->showPassage(result);
    statusBar()->showMessage(result.entry
        ? QString("%1 of %2 clear floor cells reachable from a door at %3 mm.").arg(result.reachable.size()).arg(result.free).arg(mm)
        : QString("No exterior door connects to a %1 mm passage.").arg(mm),10000);
}
void Window::editSection() {
    if(viewMode()==ViewMode::Plan)setViewMode(m_last3D);
    QDialog dialog(this);
    dialog.setWindowTitle("Section plane");
    auto *form=new QFormLayout(&dialog);
    auto *show=new QCheckBox("Enable section",&dialog);
    show->setChecked(m_viewport->wallMode()==Viewport::Section);
    form->addRow(show);
    auto *axis=new QComboBox(&dialog);
    axis->addItems({"X","Z"});
    axis->setCurrentIndex(m_viewport->sectionAxis());
    form->addRow("Cut axis",axis);
    auto *offset=field(form,"Cut coordinate","section-offset",0,30000);
    offset->setMinimum(-30000);
    offset->setValue(m_viewport->sectionOffset()*1000);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (dialog.exec()==QDialog::Accepted) {
        if(show->isChecked())m_viewport->setSectionView(axis->currentIndex(),offset->value()/1000,m_viewport->sectionReversed());
        else m_viewport->setWallMode(Viewport::ByAngle);
    }
}
void Window::transformFurniture() {
    auto item=m_document.selectedObject();
    if (item.isEmpty()) {
        statusBar()->showMessage(tr("Select an object to set its exact transform."),6500);
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(item.value("name").toString());
    auto *form=new QFormLayout(&dialog);
    dialog.setObjectName("exact-transform-dialog");
    auto *x=field(form,"X","transform-x",0,1);
    auto *z=field(form,"Z","transform-z",0,1);
    auto *y=field(form,tr("Elevation"),"transform-y",0,1);
    auto *turn=field(form,tr("Rotation"),"transform-angle",0,360,"°");
    turn->setMinimum(-360);
    const double scale=displayUnitScale();
    setupTransformInput(x,item["x"].toDouble());
    setupTransformInput(y,item["y"].toDouble());
    setupTransformInput(z,item["z"].toDouble());
    turn->setValue(item["angle"].toDouble());
    const double x0=x->value(),y0=y->value(),z0=z->value(),angle0=turn->value();
    auto *reason=new QLabel(&dialog);
    reason->setWordWrap(true);
    form->addRow(reason);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Apply|QDialogButtonBox::Cancel,&dialog);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Apply),&QPushButton::clicked,&dialog,[&] {
        for (auto *value : {x,y,z,turn}) value->interpretText();
        // Never write rounded display values back to untouched axes.
        auto candidate=item;
        if (x->value()!=x0) candidate.insert("x",x->value()/scale);
        if (y->value()!=y0) candidate.insert("y",y->value()/scale);
        if (z->value()!=z0) candidate.insert("z",z->value()/scale);
        if (turn->value()!=angle0) candidate.insert("angle",turn->value());
        if (candidate==item) { dialog.accept(); return; }
        QString error;
        if (!m_document.canPlace(candidate,&error)) { reason->setText(error); return; }
        if (!m_document.move(candidate)) {
            reason->setText(tr("Cannot move the object and its linked parts."));
            return;
        }
        dialog.accept();
    });
    dialog.exec();
}
void Window::assignMeasurement() {
    setViewMode(ViewMode::Plan);
    const auto target=m_plan->selectedWall();
    const auto room=m_document.room();
    if (target<0 || target>=outline(room).size()) {
        statusBar()->showMessage("Select an exterior wall to assign a measurement.",6500);
        return;
    }
    QDialog dialog(this);
    dialog.setObjectName("measurement-editor");
    dialog.setWindowTitle(QString("Finished measurement for wall %1").arg(target+1));
    auto *form=new QFormLayout(&dialog);
    auto *input=field(form,"Reading","measurement-reading",insideEdge(room,target).length()*1000,60000);
    input->setMinimum(200);
    auto *status=new QLabel(&dialog);
    status->setWordWrap(true);
    status->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    status->setMinimumWidth(320);
    status->setFixedHeight(status->fontMetrics().lineSpacing()*3+4);
    auto showStatus=[status](const QString &text) {
        status->setText(text);
        status->setToolTip(text);
    };
    showStatus("Enter a reading and preview the wall before applying.");
    form->addRow(status);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Apply|QDialogButtonBox::Cancel,&dialog);
    auto *preview=buttons->addButton("Preview",QDialogButtonBox::ActionRole);
    auto *apply=buttons->button(QDialogButtonBox::Apply);
    apply->setEnabled(false);
    preview->setDefault(true);
    form->addRow(buttons);
    QJsonObject candidate;
    double previewed=0;
    auto invalidate=[&] {
        candidate={};
        m_plan->showRoomPreview({});
        apply->setEnabled(false);
        showStatus("Preview this reading to apply it.");
    };
    connect(input,&QDoubleSpinBox::valueChanged,&dialog,invalidate);
    if (auto *text=input->findChild<QLineEdit *>()) connect(text,&QLineEdit::textEdited,&dialog,invalidate);
    connect(preview,&QPushButton::clicked,&dialog,[&] {
        input->interpretText();
        QString error;
        previewed=input->value();
        candidate=m_document.previewLength(target,previewed/1000,&error);
        m_plan->showRoomPreview(candidate);
        apply->setEnabled(!candidate.isEmpty());
        showStatus(candidate.isEmpty()?error:QString("Wall %1: %2 to %3 mm")
            .arg(target+1).arg(insideEdge(room,target).length()*1000,0,'f',1).arg(previewed,0,'f',1));
    });
    connect(apply,&QPushButton::clicked,&dialog,[&] {
        input->interpretText();
        if (candidate.isEmpty() || previewed!=input->value() || room!=m_document.room()) return;
        QString error;
        if (!m_document.resizeWall(target,previewed/1000,&error)) { showStatus(error); return; }
        dialog.accept();
    });
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    dialog.exec();
    m_plan->showRoomPreview({});
}
}
