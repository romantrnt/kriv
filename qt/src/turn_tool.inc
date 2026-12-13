// SPDX-License-Identifier: MIT
// A screen-space dial around the projected pivot. The mesh, normals and shadow
// rotate around world Y. The original document is touched only on release.
QPointF Viewport::turnPivot() const {
    const auto o=m_document.selectedObject();
    return project({float(o["x"].toDouble()),float(o["y"].toDouble()+o["h"].toDouble()*.5),float(o["z"].toDouble())});
}
static constexpr double dialRadius=72.;
void Viewport::paintDial(QPainter &p) {
    if(m_interactionTool!=3 || m_catalogueOnly || m_document.selectedObject().isEmpty())return;
    const auto c=turnPivot();
    const double degrees=(m_turning?m_preview:m_document.selectedObject())["angle"].toDouble();
    const bool ok=!m_turning || m_document.canPlace(m_preview);
    const QColor accent(ok?"#ffcc78":"#ff8069");
    p.save();p.setRenderHint(QPainter::Antialiasing);p.translate(c);
    p.setPen(QPen(QColor(18,18,18,160),10));p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(),dialRadius,dialRadius);
    p.setPen(QPen(accent,2));p.drawEllipse(QPointF(),dialRadius,dialRadius);
    for(int i=0;i<24;++i){
        p.drawLine(QPointF(0,-68),QPointF(0,i%6?-71:-78));p.rotate(15);
    }
    p.save();p.rotate(-degrees);p.setBrush(accent);p.drawEllipse(QPointF(dialRadius,0),6,6);p.restore();
    const auto label=QString::number(degrees,'f',1)+"°    "+(ok?tr("Shift snaps 15°"):tr("Blocked"));
    const int w=p.fontMetrics().horizontalAdvance(label)+22;
    QRectF caption(-w*.5,86,w,25);
    if(c.y()+112>height())caption.moveTop(-112);
    p.setPen(Qt::NoPen);p.setBrush(QColor(26,26,26,230));p.drawRoundedRect(caption,5,5);
    p.setPen(accent);p.drawText(caption,Qt::AlignCenter,label);p.restore();
}
bool Viewport::startTurn(QPointF pos) {
    if(m_document.selectedObject().isEmpty() || std::abs(length(pos-turnPivot())-dialRadius)>13)return false;
    clearGesture();m_turning=true;m_grabbed=m_document.selection();
    m_preview=m_grabOriginal=m_document.selectedObject();
    m_press=pos;m_turnCenter=turnPivot();setCursor(Qt::ClosedHandCursor);update();
    return true;
}
void Viewport::turnTo(QPointF pos,Qt::KeyboardModifiers mods) {
    if(length(pos-m_turnCenter)<6)return;
    auto angle=m_grabOriginal["angle"].toDouble()+QLineF(m_turnCenter,m_press).angleTo(QLineF(m_turnCenter,pos));
    if(mods&Qt::ShiftModifier)angle=15.*std::round(angle/15.);
    angle=std::fmod(std::fmod(angle,360.)+360.,360.);
    m_preview["angle"]=angle;m_moving=true;update();
}

// Floating command wheel within the active view. Also accessible with arrows
// and Enter. Commands run via existing actions, preserving both placement modes.
class TransformWheel final:public QWidget {
    QVector<QPair<QString,std::function<void()>>> choices;
    int active=-1;
    bool axes=false;
    int sector(QPointF pos) const {
        const QLineF ray(QPointF(width()/2,height()/2),pos);
        if(ray.length()<31 || ray.length()>width()/2-2)return -1;
        return int(std::fmod(120.-ray.angle()+360.,360.)/60.)%6;
    }
    void choose(int i){
        auto action=i>=0?choices[i].second:std::function<void()>{};
        hide();deleteLater();
        if(action)action();
    }
public:
    TransformWheel(Viewport *v,QAction *turn,QAction *exact,QAction *move,QWidget *canvas):QWidget(canvas?canvas:v){
        setObjectName("transform-wheel");setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        axes=!canvas;
        if(canvas){
            auto entry=[this,canvas](QString name,const char *id){
                auto *action=canvas->window()->findChild<QAction *>(id);
                choices.append({name,[action]{if(action && action->isEnabled())action->trigger();}});
            };
            if(canvas==v){
                auto *placement=window()->findChild<QAction *>("placement-policy");
                entry(placement && placement->isChecked()?Viewport::tr("Free"):Viewport::tr("Planner"),"placement-policy");
                entry(Viewport::tr("Section"),"section-plane");
                entry(Viewport::tr("Focus"),"focus-canvas");
                entry(Viewport::tr("Plan"),"view-plan");
                entry(Viewport::tr("Fit"),"frame-room");
                entry(Viewport::tr("Grid"),"show-grid");
            }else{
                entry(Viewport::tr("Room"),"tool-room");
                entry(Viewport::tr("Partition"),"tool-partition");
                entry(Viewport::tr("Door"),"insert-door");
                entry(Viewport::tr("3D view"),"return-to-3d");
                entry(Viewport::tr("Profile"),"draw-profile");
                entry(Viewport::tr("Select"),"tool-select");
            }
        }else choices={{Viewport::tr("Rotate"),[turn]{if(!turn->isChecked())turn->trigger();}},
                 {"X",[v,move]{move->trigger();v->startMove(0);}},
                 {"Y",[v,move]{move->trigger();v->startMove(1);}},
                 {Viewport::tr("Exact…"),[exact]{exact->trigger();}},
                 {"Z",[v,move]{move->trigger();v->startMove(2);}},
                 {Viewport::tr("Move"),[v,move]{move->trigger();v->startMove();}}};
        auto *host=parentWidget();
        int d=qMin(264,qMin(host->width(),host->height()));
        const auto c=host->mapFromGlobal(QCursor::pos());
        setGeometry(qBound(0,c.x()-d/2,host->width()-d),qBound(0,c.y()-d/2,host->height()-d),d,d);
        show();raise();setFocus();
    }
    void focusOutEvent(QFocusEvent *) override {hide();deleteLater();}
    void keyPressEvent(QKeyEvent *e) override {
        const auto k=e->key();
        if(k==Qt::Key_Escape)choose(-1);
        else if(k==Qt::Key_Return||k==Qt::Key_Enter)choose(active);
        else if(k==Qt::Key_Right||k==Qt::Key_Down)active=(active+1)%6;
        else if(k==Qt::Key_Left||k==Qt::Key_Up)active=(active+5)%6;
        else if(axes && k>=Qt::Key_X&&k<=Qt::Key_Z)choose(k==Qt::Key_Z?4:k-Qt::Key_X+1);
        else {QWidget::keyPressEvent(e);return;}
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {active=sector(e->position());update();}
    void mouseReleaseEvent(QMouseEvent *e) override {choose(e->button()==Qt::LeftButton?sector(e->position()):-1);}
    void mousePressEvent(QMouseEvent *e) override {e->accept();}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const double r=width()/2.-3;p.translate(width()/2,height()/2);
        for(int i=0;i<6;i++){
            p.setPen(QPen(QColor(70,70,70),1));
            p.setBrush(i==active?QColor("#ffd08a"):QColor(33,33,33,240));
            p.drawPie(QRectF(-r,-r,2*r,2*r),(60-60*i)*16,60*16);
            const auto at=QLineF::fromPolar(r*.65,90-60*i).p2();
            p.setPen(i==active?Qt::black:Qt::white);
            p.drawText(QRectF(at.x()-52,at.y()-12,104,24),Qt::AlignCenter,choices[i].first);
        }
        p.setPen(Qt::NoPen);p.setBrush(QColor("#444444"));p.drawEllipse(QPointF(),31,31);
        p.setPen(Qt::white);p.drawText(QRectF(-31,-31,62,62),Qt::AlignCenter,"Esc");
    }
};
void Viewport::openTransformWheel(QAction *turn,QAction *exact,QAction *move,QWidget *canvas) {
    auto *host=canvas?canvas:this;
    for(auto *w:host->findChildren<QWidget *>("transform-wheel"))if(w->isVisible()){
        w->close();w->deleteLater();host->setFocus();return;
    }
    clearGesture();new TransformWheel(this,turn,exact,move,canvas);
}
