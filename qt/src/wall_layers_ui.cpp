// SPDX-License-Identifier: MIT
#include "wall_layers_ui.hpp"
#include "wall_layers.hpp"
#include "document.hpp"
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QEvent>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
namespace kriv {
namespace {
class LayerEditor final:public QDialog {
public:
    LayerEditor(Document &document,int initialWall,QWidget *parent):QDialog(parent),doc(document) {
        setObjectName("wall-layer-editor");setWindowTitle("Wall layers");setAttribute(Qt::WA_DeleteOnClose);resize(730,450);
        auto *layout=new QVBoxLayout(this);auto *form=new QFormLayout;layout->addLayout(form);
        walls=new QComboBox(this);walls->setObjectName("layer-wall");sides=new QComboBox(this);sides->setObjectName("layer-side");form->addRow("Wall",walls);form->addRow("Side",sides);
        summary=new QLabel(this);summary->setObjectName("layer-summary");layout->addWidget(summary);
        table=new QTableWidget(0,5,this);table->setObjectName("wall-layer-table");
        table->setHorizontalHeaderLabels({"Layer","Thickness (mm)","Material","Colour","Roughness"});
        table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setSelectionMode(QAbstractItemView::SingleSelection);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);table->verticalHeader()->setVisible(false);layout->addWidget(table);
        auto *row=new QHBoxLayout;layout->addLayout(row);
        auto button=[&](const QString &label,const char *name){auto *b=new QPushButton(label,this);b->setObjectName(name);row->addWidget(b);return b;};
        auto *add=button("Add layer","layer-add"),*remove=button("Remove","layer-remove"),*up=button("Move up","layer-up"),*down=button("Move down","layer-down");
        connect(add,&QPushButton::clicked,this,[this]{if(table->rowCount()>=8){error->setText("A wall side supports up to 8 layers.");return;}append({{"id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"name","Cladding"},{"thickness",.0125},{"material",QJsonObject{{"name","Board"},{"color","#b99a77"},{"roughness",.8}}}});table->setCurrentCell(table->rowCount()-1,0);});
        connect(remove,&QPushButton::clicked,this,[this]{if(table->currentRow()>=0)table->removeRow(table->currentRow());});
        connect(up,&QPushButton::clicked,this,[this]{reorder(-1);});connect(down,&QPushButton::clicked,this,[this]{reorder(1);});
        auto *note=new QLabel("Rows run from the wall core outward. Room-side layers reduce finished dimensions. Plan cuts at 1000 mm.",this);note->setWordWrap(true);layout->addWidget(note);
        error=new QLabel(this);error->setObjectName("layer-error");error->setWordWrap(true);layout->addWidget(error);
        auto *end=new QHBoxLayout;layout->addLayout(end);end->addStretch();auto *apply=new QPushButton("Apply",this);apply->setObjectName("layer-apply");auto *close=new QPushButton("Close",this);close->setObjectName("layer-close");end->addWidget(apply);end->addWidget(close);
        connect(close,&QPushButton::clicked,this,&QDialog::close);
        connect(apply,&QPushButton::clicked,this,[this]{QString reason;if(!doc.setWallLayers(walls->currentData().toInt(),sides->currentIndex()==0,read(),&reason))error->setText(reason);else error->clear();});
        connect(walls,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{fillSides();reload();});connect(sides,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{reload();});
        connect(&doc,&Document::changed,this,[this]{refresh();});
        refresh();if(walls->count()>0)walls->setCurrentIndex(std::clamp(initialWall,0,walls->count()-1));
    }
protected:
    bool eventFilter(QObject *watched,QEvent *event) override {
        if(event->type()==QEvent::FocusIn) {
            auto *field=qobject_cast<QWidget *>(watched);
            for(int row=0;row<table->rowCount();++row)for(int column=0;column<table->columnCount();++column) {
                auto *cell=table->cellWidget(row,column);
                if(cell && (cell==field || cell->isAncestorOf(field)))table->setCurrentCell(row,column);
            }
        }
        return QDialog::eventFilter(watched,event);
    }
private:
    void fillSides(){const QSignalBlocker blocker(sides);const int selected=sides->currentIndex();sides->clear();const bool exterior=walls->currentData().toInt()<outline(doc.room()).size();sides->addItems(exterior?QStringList{"Room side","Outer side"}:QStringList{"Left side","Right side"});sides->setCurrentIndex(std::max(0,selected));}
    void refresh(){
        const int selected=walls->currentData().toInt();const QSignalBlocker blocker(walls);walls->clear();const int perimeter=outline(doc.room()).size();
        for(int i=0;i<perimeter+doc.room().value("partitions").toArray().size();++i)walls->addItem(i<perimeter?QString("Wall %1").arg(i+1):QString("Partition %1").arg(i-perimeter+1),i);
        const bool haveWalls=walls->count()>0;walls->setCurrentIndex(haveWalls?std::clamp(selected,0,walls->count()-1):-1);
        walls->setEnabled(haveWalls);sides->setEnabled(haveWalls);table->setEnabled(haveWalls);
        for(auto *button:findChildren<QPushButton *>())button->setEnabled(haveWalls || button->objectName()=="layer-close");
        if(!haveWalls){sides->clear();table->setRowCount(0);summary->setText("Draw or open a room to edit wall layers.");return;}
        fillSides();reload();
    }
    void append(const QJsonObject &layer){
        const int row=table->rowCount();table->insertRow(row);auto *name=new QLineEdit(layer.value("name").toString(),table);name->setMaxLength(64);name->setProperty("layer-id",layer.value("id").toString());table->setCellWidget(row,0,name);
        auto *thickness=new QDoubleSpinBox(table);thickness->setDecimals(2);thickness->setRange(.5,200);thickness->setValue(layer.value("thickness").toDouble()*1000);thickness->setKeyboardTracking(false);table->setCellWidget(row,1,thickness);
        const auto material=layer.value("material").toObject();auto *materialName=new QLineEdit(material.value("name").toString(),table);materialName->setMaxLength(64);table->setCellWidget(row,2,materialName);
        auto *colour=new QLineEdit(material.value("color").toString(),table);colour->setMaxLength(7);table->setCellWidget(row,3,colour);
        auto *roughness=new QDoubleSpinBox(table);roughness->setDecimals(2);roughness->setRange(0,1);roughness->setSingleStep(.1);roughness->setValue(material.value("roughness").toDouble());roughness->setKeyboardTracking(false);table->setCellWidget(row,4,roughness);
        table->setRowHeight(row,32);
        for(int column=0;column<table->columnCount();++column){auto *cell=table->cellWidget(row,column);cell->installEventFilter(this);for(auto *edit:cell->findChildren<QLineEdit *>())edit->installEventFilter(this);}
    }
    QJsonArray read(){
        QJsonArray result;
        for(int row=0;row<table->rowCount();++row){
            auto *name=qobject_cast<QLineEdit *>(table->cellWidget(row,0));auto *thickness=qobject_cast<QDoubleSpinBox *>(table->cellWidget(row,1));auto *material=qobject_cast<QLineEdit *>(table->cellWidget(row,2));auto *colour=qobject_cast<QLineEdit *>(table->cellWidget(row,3));auto *roughness=qobject_cast<QDoubleSpinBox *>(table->cellWidget(row,4));thickness->interpretText();roughness->interpretText();
            result.append(QJsonObject{{"id",name->property("layer-id").toString()},{"name",name->text().trimmed()},{"thickness",thickness->value()/1000},{"material",QJsonObject{{"name",material->text().trimmed()},{"color",colour->text()},{"roughness",roughness->value()}}}});
        }
        return result;
    }
    void reorder(int delta){const int row=table->currentRow(),target=row+delta;if(row<0 || target<0 || target>=table->rowCount())return;auto data=read();const QJsonValue value=data.at(row);data.removeAt(row);data.insert(target,value);table->setRowCount(0);for(const auto &v:data)append(v.toObject());table->setCurrentCell(target,0);}
    void reload(){if(walls->count()==0)return;table->setRowCount(0);for(const auto &v:walllayers::stack(doc.room(),walls->currentData().toInt(),sides->currentIndex()==0))append(v.toObject());if(table->rowCount()>0)table->setCurrentCell(0,0);summary->setText(QString("Core: %1 mm    Finished floor: %2 m²").arg(doc.room().value("thickness").toDouble()*1000,0,'f',1).arg(finishedArea(doc.room()),0,'f',3));}
    Document &doc;QComboBox *walls=nullptr,*sides=nullptr;QTableWidget *table=nullptr;QLabel *summary=nullptr,*error=nullptr;
};
}
void showWallLayers(Document &document,int wall,QWidget *parent){
    if(auto *editor=parent->findChild<QDialog *>("wall-layer-editor")){editor->show();editor->raise();editor->activateWindow();return;}
    auto *editor=new LayerEditor(document,wall,parent);editor->show();
}
}
