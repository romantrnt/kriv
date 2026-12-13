#include "window.hpp"
#include "cad.hpp"
#include "sketch.hpp"
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <algorithm>
#include <array>
#include <functional>
#include <cmath>

namespace kriv {
namespace {
constexpr std::array types{"horizontal","vertical","length","parallel","perpendicular","equal","fix"};
const std::array<QString,7> labels{"Horizontal","Vertical","Length","Parallel","Perpendicular","Equal length","Fix vertex"};

QString number(double value) {
    return QString::number(value,'f',3).remove(QRegularExpression("\\.?0+$"));
}

class SketchCanvas final : public QWidget {
public:
    explicit SketchCanvas(QWidget *parent):QWidget(parent) {
        setMinimumSize(205,220);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        setAccessibleName("Solved profile preview");
    }
    QPolygonF profile;
    int first=-1,second=-1;
    bool vertices=false;
    std::function<void(int)> picked;
private:
    QPolygonF screenProfile() const {
        const auto bounds=profile.boundingRect();
        if (bounds.width()<=0 || bounds.height()<=0) return {};
        const auto scale=std::min((width()-62)/bounds.width(),(height()-78)/bounds.height());
        QPolygonF screen;
        for (const auto &p : profile) screen.append(QPointF(rect().center())+(p-bounds.center())*scale);
        return screen;
    }
    void paintEvent(QPaintEvent *) override {
        const auto screen=screenProfile();
        if (screen.isEmpty()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(),palette().base());
        p.setPen(QPen(palette().mid().color(),1));
        p.drawRect(rect().adjusted(0,0,-1,-1));
        const auto accent=palette().highlight().color();
        const auto low=palette().text().color();
        p.setBrush(QColor(accent.red(),accent.green(),accent.blue(),35));
        p.setPen(QPen(low,1.2));
        p.drawPolygon(screen);
        const auto centre=screen.boundingRect().center();
        double winding=0;
        for (int i=0;i<screen.size();++i) {
            const auto a=screen[i],b=screen[(i+1)%screen.size()];
            winding+=a.x()*b.y()-b.x()*a.y();
        }
        for (int i=0;i<screen.size();++i) {
            const auto a=screen[i],b=screen[(i+1)%screen.size()];
            const auto mid=(a+b)/2;
            const auto label=vertices?a:mid;
            const auto span=b-a;
            const QPointF normal=vertices?label-centre:QPointF(span.y(),-span.x())*(winding<0?-1:1);
            const auto distance=QLineF({},normal).length();
            const QPointF offset=distance>0?normal*(13/distance):QPointF(0,-13);
            const bool active=i==first || (i==second && !vertices);
            p.setPen(QPen(active?accent:low,active?2.6:1.0));
            p.setBrush(active?accent:low);
            if (vertices) p.drawEllipse(a,active?4:2.5,active?4:2.5);
            else if (active) p.drawLine(a,b);
            const auto box=QRectF(label+offset-QPointF(20,9),QSizeF(40,18));
            p.drawText(box,Qt::AlignCenter,QString(vertices?"V%1":"E%1").arg(i+1));
        }
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (!picked || event->button()!=Qt::LeftButton) return;
        const auto screen=screenProfile();
        qreal best=15;
        int index=-1;
        for (int i=0;i<screen.size();++i) {
            const auto a=screen[i],span=screen[(i+1)%screen.size()]-a;
            const auto delta=event->position()-a;
            const auto norm=QPointF::dotProduct(span,span);
            const auto t=vertices || norm==0?0:std::clamp(QPointF::dotProduct(span,delta)/norm,0.0,1.0);
            const auto distance=QLineF(event->position(),a+t*span).length();
            if (distance<best) { best=distance; index=i; }
        }
        if (index>=0) picked(index);
    }
};

QDoubleSpinBox *coordinate(QWidget *parent,const char *name) {
    auto *field=new QDoubleSpinBox(parent);
    field->setObjectName(name);
    field->setRange(-60000,60000);
    field->setDecimals(6);
    field->setSuffix(" mm");
    field->setKeyboardTracking(false);
    return field;
}
int typeOf(const QJsonObject &constraint) {
    const auto type=constraint.value("type").toString();
    const auto match=std::find_if(types.begin(),types.end(),[&](auto name){return type==name;});
    return static_cast<int>(match-types.begin());
}
bool paired(int kind) { return kind>=3 && kind<=5; }
}

void Window::editSketchConstraints() {
    const auto item=m_document.selectedObject();
    const auto cad=item.value("cad").toObject();
    if (!isCad(item) || !cad.contains("profile")) return;
    const auto sketch=cad.value("sketch").toObject();
    const auto seed=sketch.isEmpty()?profileMm(cad):readSketchPoints(sketch.value("points").toArray());
    auto constraints=sketch.value("constraints").toArray();
    const auto original=constraints;

    QDialog dialog(this);
    dialog.setObjectName("sketch-constraints-dialog");
    dialog.setWindowTitle("Sketch constraints — "+item.value("name").toString());
    auto *outer=new QVBoxLayout(&dialog);
    auto *columns=new QHBoxLayout;
    outer->addLayout(columns,1);
    auto *canvas=new SketchCanvas(&dialog);
    canvas->profile=seed;
    columns->addWidget(canvas,1);
    auto *controls=new QVBoxLayout;
    columns->addLayout(controls,1);
    auto *table=new QTableWidget(0,3,&dialog);
    table->setObjectName("sketch-constraints");
    table->setHorizontalHeaderLabels({"Constraint","Geometry","Value"});
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height()+7);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setMinimumHeight(100);
    controls->addWidget(table,1);

    auto *formPanel=new QWidget(&dialog);
    auto *form=new QFormLayout(formPanel);
    form->setContentsMargins(0,0,0,0);
    form->setFormAlignment(Qt::AlignTop);
    controls->addWidget(formPanel);
    auto *kind=new QComboBox(&dialog);
    kind->setObjectName("constraint-kind");
    for (const auto &label : labels) kind->addItem(label);
    auto *first=new QComboBox(&dialog);
    auto *second=new QComboBox(&dialog);
    first->setObjectName("constraint-first");
    second->setObjectName("constraint-second");
    for (int i=0;i<seed.size();++i) {
        first->addItem(QString("E%1").arg(i+1));
        second->addItem(QString("E%1").arg(i+1));
    }
    second->setCurrentIndex(1);
    auto *value=coordinate(&dialog,"constraint-value");
    auto *vertical=coordinate(&dialog,"constraint-y");
    form->addRow("Constraint",kind);
    form->addRow("Geometry",first);
    form->addRow("Second edge",second);
    form->addRow("Length",value);
    form->addRow("Y",vertical);
    // Keep the table geometry stable between the mouse press and release.
    // Selecting a different kind shows a different number of parameter rows.
    formPanel->ensurePolished();
    formPanel->setFixedHeight(form->sizeHint().height());

    auto *rowButtons=new QHBoxLayout;
    controls->addLayout(rowButtons);
    auto *add=new QPushButton("Add",&dialog);
    auto *update=new QPushButton("Update row",&dialog);
    auto *remove=new QPushButton("Remove",&dialog);
    add->setObjectName("constraint-add");
    update->setObjectName("constraint-update");
    remove->setObjectName("constraint-remove");
    for (auto *button : {add,update,remove}) {
        button->setAutoDefault(false);
        rowButtons->addWidget(button);
    }

    auto *status=new QLabel(&dialog);
    status->setObjectName("constraint-status");
    status->setWordWrap(true);
    outer->addWidget(status);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);
    auto *apply=buttons->button(QDialogButtonBox::Ok);
    apply->setText("Apply");
    apply->setObjectName("constraint-apply");
    outer->addWidget(buttons);

    auto refreshSelection=[&] {
        const int type=kind->currentIndex();
        canvas->vertices=type==6;
        canvas->first=first->currentIndex();
        canvas->second=paired(type)?second->currentIndex():-1;
        canvas->update();
        const auto prefix=type==6?"V":"E";
        for (int i=0;i<seed.size();++i) first->setItemText(i,QString("%1%2").arg(prefix).arg(i+1));
        form->setRowVisible(second,paired(type));
        form->setRowVisible(value,type==2 || type==6);
        form->setRowVisible(vertical,type==6);
        qobject_cast<QLabel *>(form->labelForField(value))->setText(type==6?"X":"Length");
    };
    auto useGeometry=[&] {
        const auto &points=canvas->profile;
        const auto i=first->currentIndex();
        if (kind->currentIndex()==2) value->setValue(QLineF(points[i],points[(i+1)%points.size()]).length());
        if (kind->currentIndex()==6) {
            value->setValue(points[i].x());
            vertical->setValue(points[i].y());
        }
    };
    auto fromForm=[&]() {
        const auto type=kind->currentIndex();
        QJsonObject c{{"type",types[type]},{"a",first->currentIndex()}};
        if (paired(type)) c.insert("b",second->currentIndex());
        if (type==2 || type==6) c.insert("x",value->value());
        if (type==6) c.insert("y",vertical->value());
        return c;
    };
    bool canApply=false;
    QString solverStatus;
    auto refreshApply=[&] {
        const auto index=table->currentRow();
        bool pending=false;
        if (index>=0) {
            const auto saved=constraints[index].toObject(),fields=fromForm();
            pending=saved.value("type")!=fields.value("type") || saved.value("a")!=fields.value("a") ||
                saved.value("b")!=fields.value("b") ||
                std::abs(saved.value("x").toDouble()-fields.value("x").toDouble())>5.01e-7 ||
                std::abs(saved.value("y").toDouble()-fields.value("y").toDouble())>5.01e-7;
        }
        apply->setEnabled(canApply && !pending);
        status->setText(pending?"Update the row to preview the new value.":solverStatus);
    };
    auto loadRow=[&](int row) {
        update->setEnabled(row>=0);
        remove->setEnabled(row>=0);
        if (row>=0) {
            const auto c=constraints[row].toObject();
            const auto t=typeOf(c);
            kind->setCurrentIndex(t);
            first->setCurrentIndex(c.value("a").toInt());
            if (paired(t)) second->setCurrentIndex(c.value("b").toInt());
            value->setValue(c.value("x").toDouble());
            vertical->setValue(c.value("y").toDouble());
        } else {
            kind->setCurrentIndex(0);
            first->setCurrentIndex(0);
            second->setCurrentIndex(1);
            value->setValue(0);
            vertical->setValue(0);
        }
        refreshSelection();
        refreshApply();
        QTimer::singleShot(0,table,[table]{
            if (auto *selection=table->currentItem()) table->scrollToItem(selection);
        });
    };
    auto refresh=[&](int current) {
        const QSignalBlocker blocker(table);
        table->setRowCount(constraints.size());
        for (int i=0;i<constraints.size();++i) {
            const auto c=constraints[i].toObject();
            const auto t=typeOf(c);
            if (t>=int(types.size())) continue;
            const auto a=c.value("a").toInt()+1,b=c.value("b").toInt()+1;
            const auto geometry=t==6?QString("V%1").arg(a):paired(t)?QString("E%1, E%2").arg(a).arg(b):QString("E%1").arg(a);
            QString dimension;
            if (t==2) dimension=number(c.value("x").toDouble())+" mm";
            if (t==6) dimension=number(c.value("x").toDouble())+", "+number(c.value("y").toDouble());
            for (int col=0;col<3;++col) {
                const std::array cells{labels[t],geometry,dimension};
                table->setItem(i,col,new QTableWidgetItem(cells[col]));
            }
        }
        table->setCurrentCell(current,current<0?-1:0);
        QString error;
        const auto solved=solveSketch(seed,constraints,&error);
        canApply=solved.has_value();
        if (solved) {
            canvas->profile=solved->points;
            canvas->update();
            solverStatus=solved->degreesOfFreedom==0?"Fully constrained · 0 DOF":
                QString("%1 degrees of freedom").arg(solved->degreesOfFreedom);
        } else solverStatus=error;
        loadRow(current);
    };
    connect(kind,&QComboBox::currentIndexChanged,&dialog,[&]{refreshSelection();useGeometry();refreshApply();});
    connect(first,&QComboBox::currentIndexChanged,&dialog,[&]{refreshSelection();useGeometry();refreshApply();});
    connect(second,&QComboBox::currentIndexChanged,&dialog,[&]{refreshSelection();refreshApply();});
    connect(value,&QDoubleSpinBox::valueChanged,&dialog,refreshApply);
    connect(vertical,&QDoubleSpinBox::valueChanged,&dialog,refreshApply);
    canvas->picked=[&](int index) {
        if (paired(kind->currentIndex()) && QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier))
            second->setCurrentIndex(index);
        else first->setCurrentIndex(index);
    };
    connect(table,&QTableWidget::currentCellChanged,&dialog,loadRow);
    auto interpretFields=[&] {
        value->interpretText();
        vertical->interpretText();
    };
    connect(add,&QPushButton::clicked,&dialog,[&]{
        interpretFields();
        constraints.append(fromForm());
        refresh(constraints.size()-1);
    });
    connect(update,&QPushButton::clicked,&dialog,[&]{
        interpretFields();
        const auto row=table->currentRow();
        if (row<0) return;
        constraints.replace(row,fromForm());
        refresh(row);
    });
    connect(remove,&QPushButton::clicked,&dialog,[&]{
        const auto row=table->currentRow();
        if (row<0) return;
        constraints.removeAt(row);
        refresh(std::min(row,static_cast<int>(constraints.size())-1));
    });
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
        interpretFields();
        refreshApply();
        if (!apply->isEnabled()) return;
        if (constraints!=original) {
            QString error;
            if (!m_document.editSketch(item.value("id").toString(),constraints,&error)) {
                status->setText(error);
                return;
            }
            statusBar()->showMessage("Sketch solved and downstream features rebuilt.",5000);
        }
        dialog.accept();
    });
    canvas->setToolTip("Click an edge or vertex to select it. Shift-click selects the second edge.");
    refresh(-1);
    dialog.resize(655,425);
    dialog.exec();
}
}
