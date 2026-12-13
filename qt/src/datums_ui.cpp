#include "datums_ui.hpp"
#include "document.hpp"
#include <QCheckBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>
#include <functional>
namespace kriv {
namespace {
class DatumEditor final : public QDialog {
public:
 DatumEditor(Document &document,QWidget *parent):QDialog(parent),doc(document) {
  setObjectName("datums-editor");setWindowTitle("Construction axes and levels");setAttribute(Qt::WA_DeleteOnClose);resize(550,480);
  auto *layout=new QVBoxLayout(this);working=new QLabel(this);working->setObjectName("working-level-summary");layout->addWidget(working);
  auto *tabs=new QTabWidget(this);layout->addWidget(tabs);axisPane(tabs);levelPane(tabs);
  error=new QLabel(this);error->setObjectName("datum-error");error->setWordWrap(true);layout->addWidget(error);
  auto *close=new QPushButton("Close",this);layout->addWidget(close);connect(close,&QPushButton::clicked,this,&QDialog::close);
  connect(&doc,&Document::changed,this,[this]{refresh();});refresh();
 }
private:
 QDoubleSpinBox *number(QFormLayout *form,const QString &label,const char *name,bool angle=false) {
  auto *field=new QDoubleSpinBox(this);field->setObjectName(name);field->setDecimals(2);field->setRange(angle?-360:-1'000'000,angle?360:1'000'000);field->setSingleStep(angle?5:10);field->setSuffix(angle?"°":" mm");field->setKeyboardTracking(false);form->addRow(label,field);return field;
 }
 void axisPane(QTabWidget *tabs) {
  auto *body=new QWidget(tabs);tabs->addTab(body,"Axes");auto *layout=new QVBoxLayout(body);
  axes=new QListWidget(body);axes->setObjectName("datum-axes");layout->addWidget(axes);
  auto *form=new QFormLayout;layout->addLayout(form);axisName=new QLineEdit(body);axisName->setObjectName("axis-name");axisName->setMaxLength(32);form->addRow("Name",axisName);
  x=number(form,"Origin X","axis-x");z=number(form,"Origin Z","axis-z");angle=number(form,"Angle from +X toward +Z","axis-angle",true);
  visible=new QCheckBox("Visible and available for Plan snapping",body);visible->setObjectName("axis-visible");form->addRow(visible);
  auto *row=new QHBoxLayout;layout->addLayout(row);auto *add=new QPushButton("New axis",body);auto *apply=new QPushButton("Apply axis",body);auto *remove=new QPushButton("Delete axis",body);
  add->setObjectName("axis-new");apply->setObjectName("axis-apply");remove->setObjectName("axis-delete");for(auto *b:{add,apply,remove})row->addWidget(b);
  connect(axes,&QListWidget::currentRowChanged,this,[this](int){readAxis();});
  connect(add,&QPushButton::clicked,this,[this]{axes->setCurrentRow(-1);axisName->setText(uniqueName(doc.constructionAxes()));x->setValue(0);z->setValue(0);angle->setValue(90);visible->setChecked(true);axisName->setFocus();axisName->selectAll();});
  connect(apply,&QPushButton::clicked,this,[this]{
   for(auto *field:{x,z,angle}) { field->interpretText(); }
   QString reason;const auto name=axisName->text().trimmed();
   if(!doc.setConstructionAxis(current(axes),name,{x->value(),z->value()},angle->value(),visible->isChecked(),&reason))error->setText(reason);
   else {error->clear();selectNamed(axes,name);}
  });
  connect(remove,&QPushButton::clicked,this,[this]{QString reason;if(!doc.removeConstructionAxis(current(axes),&reason))error->setText(reason);else error->clear();});
 }
 void levelPane(QTabWidget *tabs) {
  auto *body=new QWidget(tabs);tabs->addTab(body,"Levels");auto *layout=new QVBoxLayout(body);
  levels=new QListWidget(body);levels->setObjectName("datum-levels");layout->addWidget(levels);auto *form=new QFormLayout;layout->addLayout(form);
  levelName=new QLineEdit(body);levelName->setObjectName("level-name");levelName->setMaxLength(32);form->addRow("Name",levelName);elevation=number(form,"Elevation above world zero","level-elevation");
  auto *row=new QHBoxLayout;layout->addLayout(row);auto *add=new QPushButton("New level",body);auto *apply=new QPushButton("Apply level",body);auto *remove=new QPushButton("Delete level",body);
  add->setObjectName("level-new");apply->setObjectName("level-apply");remove->setObjectName("level-delete");for(auto *b:{add,apply,remove})row->addWidget(b);
  auto *use=new QPushButton("Use selected working level",body);use->setObjectName("level-use");layout->addWidget(use);auto *world=new QPushButton("Use world plane at 0 mm",body);world->setObjectName("level-world");layout->addWidget(world);
  auto *note=new QLabel("The working level sets the elevation of new CAD profiles. Existing geometry and camera views do not move.",body);note->setWordWrap(true);layout->addWidget(note);
  connect(levels,&QListWidget::currentRowChanged,this,[this](int){readLevel();});
  connect(add,&QPushButton::clicked,this,[this]{levels->setCurrentRow(-1);levelName->setText(uniqueName(doc.elevationLevels(),"Level "));elevation->setValue(0);levelName->setFocus();levelName->selectAll();});
  connect(apply,&QPushButton::clicked,this,[this]{elevation->interpretText();QString reason;const auto name=levelName->text().trimmed();if(!doc.setElevationLevel(current(levels),name,elevation->value(),&reason))error->setText(reason);else{error->clear();selectNamed(levels,name);}});
  connect(remove,&QPushButton::clicked,this,[this]{QString reason;if(!doc.removeElevationLevel(current(levels),&reason))error->setText(reason);else error->clear();});
  connect(use,&QPushButton::clicked,this,[this]{QString reason;if(current(levels).isEmpty())error->setText("Select a level first.");else if(!doc.setWorkingLevel(current(levels),&reason))error->setText(reason);else error->clear();});
  connect(world,&QPushButton::clicked,this,[this]{QString reason;if(!doc.setWorkingLevel({},&reason))error->setText(reason);else error->clear();});
 }
 static QString current(QListWidget *list){return list->currentItem()?list->currentItem()->data(Qt::UserRole).toString():QString{};}
 static QString uniqueName(const QJsonArray &array,const QString &prefix={}){for(int i=1;i<=130;++i){const auto name=prefix+QString::number(i);bool found=false;for(const auto &v:array)if(v.toObject().value("name").toString()==name)found=true;if(!found)return name;}return "New";}
 static void selectNamed(QListWidget *list,const QString &name){for(int i=0;i<list->count();++i)if(list->item(i)->data(Qt::UserRole+1).toString()==name){list->setCurrentRow(i);return;}}
 void fill(QListWidget *list,const QJsonArray &array,bool isLevel){const auto id=current(list);QSignalBlocker block(list);list->clear();for(const auto &v:array){const auto d=v.toObject();auto label=d.value("name").toString();if(isLevel)label+=QString(" (%1 mm)").arg(d.value("elevation").toDouble()*1000,0,'f',2);auto *item=new QListWidgetItem(label,list);if(isLevel && d.value("id").toString()==doc.workingLevelId()){auto type=item->font();type.setBold(true);item->setFont(type);}item->setData(Qt::UserRole,d.value("id"));item->setData(Qt::UserRole+1,d.value("name"));if(d.value("id").toString()==id)list->setCurrentItem(item);}}
 void refresh(){
  const auto active=doc.workingLevelId();QString label="World plane (0 mm)";for(const auto &v:doc.elevationLevels()){const auto l=v.toObject();if(l.value("id").toString()==active)label=QString("Working level: %1 at %2 mm").arg(l.value("name").toString()).arg(l.value("elevation").toDouble()*1000,0,'f',2);}working->setText(label);
  fill(axes,doc.constructionAxes(),false);fill(levels,doc.elevationLevels(),true);readAxis();readLevel();
 }
 void readAxis(){const auto id=current(axes);for(const auto &v:doc.constructionAxes()){const auto a=v.toObject();if(a.value("id").toString()!=id)continue;axisName->setText(a.value("name").toString());const auto p=a.value("origin").toArray();x->setValue(p[0].toDouble()*1000);z->setValue(p[1].toDouble()*1000);angle->setValue(a.value("angle").toDouble());visible->setChecked(a.value("visible").toBool());return;}if(axisName->text().isEmpty()){axisName->setText(uniqueName(doc.constructionAxes()));visible->setChecked(true);angle->setValue(90);}}
 void readLevel(){const auto id=current(levels);for(const auto &v:doc.elevationLevels()){const auto l=v.toObject();if(l.value("id").toString()!=id)continue;levelName->setText(l.value("name").toString());elevation->setValue(l.value("elevation").toDouble()*1000);return;}if(levelName->text().isEmpty())levelName->setText("Ground floor");}
 Document &doc;QLabel *working=nullptr,*error=nullptr;QListWidget *axes=nullptr,*levels=nullptr;QLineEdit *axisName=nullptr,*levelName=nullptr;QDoubleSpinBox *x=nullptr,*z=nullptr,*angle=nullptr,*elevation=nullptr;QCheckBox *visible=nullptr;
};
}
void showDatumsEditor(Document &document,QWidget *parent){if(auto *existing=parent->findChild<QDialog *>("datums-editor")){existing->show();existing->raise();existing->activateWindow();return;}auto *editor=new DatumEditor(document,parent);editor->show();}
}
