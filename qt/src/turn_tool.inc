// SPDX-License-Identifier: MIT
// A screen-space dial around the projected pivot. The mesh, normals and shadow
// turn about world Y or the mounted decoration normal. Commit on release.
QPointF Viewport::turnPivot() const {
    return project(handlePivot());
}
static constexpr double dialRadius=72.;
void Viewport::paintDial(QPainter &p) {
    if(m_interactionTool!=3 || m_catalogueOnly || m_document.selectedObject().isEmpty())return;
    const auto c=turnPivot();
    const double degrees=toolRotation(m_turning?m_preview:m_document.selectedObject(),m_document.plannerPlacement());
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
    auto angle=toolRotation(m_grabOriginal,m_document.plannerPlacement())+QLineF(m_turnCenter,m_press).angleTo(QLineF(m_turnCenter,pos));
    if(mods&Qt::ShiftModifier)angle=15.*std::round(angle/15.);
    angle=std::fmod(std::fmod(angle,360.)+360.,360.);
    setToolRotation(m_preview,m_document.plannerPlacement(),angle);m_moving=true;update();
}

// Floating command wheel within the active view. Also accessible with arrows
// and Enter. Commands run via existing actions, preserving both placement modes.
class TransformWheel final:public QWidget {
    QVector<QPair<QString,std::function<void()>>> choices;
    QVector<QIcon> icons;
    int active=-1;
    RadialMotion motion{this};
    QVariantAnimation reveal;
    qreal progress=1.;
    void highlight(int index) {
        if(active==index)return;
        active=index;
        motion.highlight(index,int(choices.size()));
        update();
    }
    bool axes=false;
    QRectF supplement(int index) const {
        return {width()*.5-73.,index==6?1.:height()-36.,146.,35.};
    }
    int sector(QPointF pos) const {
        for(int i=6;i<choices.size();++i)if(supplement(i).contains(pos))return i;
        const QLineF ray(QPointF(width()/2,height()/2),pos);
        if(ray.length()<31 || ray.length()>width()/2-2)return -1;
        return int(std::fmod(120.-ray.angle()+360.,360.)/60.)%6;
    }
    void choose(int i){
        auto action=i>=0?choices[i].second:std::function<void()>{};
        // Explicit dismissal belongs to the canvas. Otherwise Qt advances
        // focus to the first dock control, swallowing the next scene shortcut.
        // Do not do this on focusOut: a click into a field must keep focus.
        auto *host=parentWidget();
        hide();deleteLater();
        if(host && host->isVisible())host->setFocus(Qt::OtherFocusReason);
        if(action)action();
    }
public:
    TransformWheel(Viewport *v,QAction *turn,QAction *exact,QAction *move,QWidget *canvas,RadialHold *hold):QWidget(canvas?canvas:v){
        setObjectName("transform-wheel");setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        axes=!canvas;
        if(canvas){
            auto entry=[this,canvas](QString name,const char *id){
                auto *action=canvas->window()->findChild<QAction *>(id);
                icons.append(action?action->icon():QIcon());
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
                 {Viewport::tr("Exact…"),[exact]{exact->trigger();}},
                 {"Z",[v,move]{move->trigger();v->startMove(2);}},
                 {Viewport::tr("Move"),[v,move]{move->trigger();v->startMove();}},
                 {"Y",[v,move]{move->trigger();v->startMove(1);}}};
        auto *host=parentWidget();
        if(axes) icons={turn->icon(),QIcon(),exact->icon(),QIcon(),move->icon(),QIcon()};
        // Keep six equal sectors. Additional commands sit outside the dial
        // only for mobile furniture, never on top of the three axis targets.
        const bool furniture=axes && v->wheelFurniture() && host->height()>=316 && host->width()>=232;
        if(furniture){
            choices.append({Viewport::tr("Turn 90°"),[v,move]{move->trigger();v->startFurniturePreview(true);}});
            choices.append({Viewport::tr("On surface"),[v,move]{move->trigger();v->startFurniturePreview(false);}});
            icons<<outlineIcon("rotate-3d")<<outlineIcon("box-align-bottom");
        }
        const int margin=furniture?82:0;
        int d=qMin(304,qMin(host->width(),host->height()-margin));
        const auto c=host->mapFromGlobal(hold?hold->anchor():QCursor::pos());
        setGeometry(qBound(0,c.x()-d/2,host->width()-d),qBound(0,c.y()-(d+margin)/2,host->height()-d-margin),d,d+margin);
        if(!qApp->property("krivReduceMotion").toBool() &&
           style()->styleHint(QStyle::SH_Widget_Animation_Duration,nullptr,this)>0) {
            progress=0.;
            reveal.setDuration(110);reveal.setEasingCurve(QEasingCurve::OutCubic);
            reveal.setStartValue(0.);reveal.setEndValue(1.);
            connect(&reveal,&QVariantAnimation::valueChanged,this,[this](const QVariant &v){
                progress=v.toReal();update();
            });
            reveal.start();
        }
        show();raise();setFocus();
        if(hold)hold->shown(this,[this](bool select) {
            // A clamped wheel can open under a sector at a canvas edge.
            // Only accept a sector actually highlighted by a deliberate move.
            const int under=sector(mapFromGlobal(QCursor::pos()));
            choose(select && active==under?under:-1);
        });
    }
    void focusOutEvent(QFocusEvent *) override {hide();deleteLater();}
    void keyPressEvent(QKeyEvent *e) override {
        const auto k=e->key();
        if(k==Qt::Key_Escape)choose(-1);
        else if(k==Qt::Key_Return||k==Qt::Key_Enter)choose(active);
        else if(k==Qt::Key_Right||k==Qt::Key_Down)highlight((active+1)%int(choices.size()));
        else if(k==Qt::Key_Left||k==Qt::Key_Up)highlight(active<=0?int(choices.size())-1:active-1);
        else if(const int axis=moveAxisForKey(k);axes && axis>=0 && !e->modifiers())choose(axis==0?1:axis==1?5:3);
        else {QWidget::keyPressEvent(e);return;}
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {highlight(sector(e->position()));}
    void leaveEvent(QEvent *) override {highlight(-1);}
    void mouseReleaseEvent(QMouseEvent *e) override {choose(e->button()==Qt::LeftButton?sector(e->position()):-1);}
    void mousePressEvent(QMouseEvent *e) override {e->accept();}
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const double r=width()/2.-10;
        if(progress<1.) {
            p.setOpacity(.12+.88*progress);
            const auto scale=.94+.06*progress;
            p.translate(width()/2,height()/2);p.scale(scale,scale);p.translate(-width()/2,-height()/2);
        }
        const bool dark=palette().color(QPalette::Window).lightness()<128;
        const QColor ink=palette().color(QPalette::WindowText);
        QColor base=palette().color(QPalette::Window);base.setAlpha(246);
        const QColor accent(dark?"#edbd84":"#8b5429");
        const bool compact=r<118.;
        p.save();
        for(int i=6;i<choices.size();++i) {
            const auto box=supplement(i).adjusted(-4*motion.lift(i),0,4*motion.lift(i),0);
            p.setPen(QPen(i==active?accent:palette().color(QPalette::Mid),1));
            p.setBrush(i==active?(dark?QColor("#61472c"):QColor("#ffe8cb")):base);
            p.drawRoundedRect(box,8,8);
            icons[i].paint(&p,QRect(int(box.left()+10),int(box.top()+7),20,20));
            p.setPen(i==active?accent:ink);
            p.drawText(box.adjusted(32,0,-3,0),Qt::AlignCenter,choices[i].first);
        }
        p.restore();p.translate(width()/2,height()/2);
        for(int i=0;i<6;i++){
            const bool hot=i==active;
            p.setPen(QPen(hot?accent:palette().color(QPalette::Mid),hot?2.:.8));
            p.setBrush(hot?(dark?QColor("#61472c"):QColor("#ffe8cb")):base);
            // Grow along the bisector. The sector decision uses only
            // the unanimated polar coordinates above, including on release.
            const double extent=r+8.*motion.lift(i);
            p.drawPie(QRectF(-extent,-extent,2*extent,2*extent),(60-60*i)*16,60*16);
            const auto at=QLineF::fromPolar(r*.68+6.*motion.lift(i),90-60*i).p2();
            const int axis=axes?(i==1?0:i==5?1:i==3?2:-1):-1;
            const bool icon=!compact && (axis>=0 || !icons[i].isNull());
            if(axis>=0) {
                // Match the navigator dots and maintain legibility on either theme.
                const QColor colors[]={QColor("#d4777b"),QColor("#85b77c"),QColor("#7c9ed8")};
                p.setPen(hot?QPen(ink,2):QPen(Qt::NoPen));p.setBrush(colors[axis]);
                const int radius=compact?12:15;
                p.drawEllipse(at,radius,radius);
                auto font=this->font();font.setBold(true);p.setFont(font);
                p.setPen(QColor("#202226"));p.drawText(QRectF(at.x()-14,at.y()-12,28,24),Qt::AlignCenter,choices[i].first);
                continue;
            }else if(icon)icons[i].paint(&p,QRect(int(at.x())-11,int(at.y())-23,22,22));
            auto font=this->font();font.setWeight(hot?QFont::Bold:QFont::DemiBold);p.setFont(font);
            p.setPen(hot?accent:ink);
            const int width=int(r*.59);
            p.drawText(QRectF(at.x()-width/2,at.y()+(icon?0:-12),width,24),Qt::AlignCenter,
                p.fontMetrics().elidedText(choices[i].first,Qt::ElideRight,width));
        }
        p.setPen(QPen(palette().color(QPalette::Mid),1));p.setBrush(palette().color(QPalette::Base));
        p.drawEllipse(QPointF(),31,31);p.setPen(ink);
        p.drawText(QRectF(-31,-31,62,62),Qt::AlignCenter,"Esc");
    }
};
void Viewport::openTransformWheel(QAction *turn,QAction *exact,QAction *move,QWidget *canvas,RadialHold *hold) {
    auto *host=canvas?canvas:this;
    for(auto *w:host->findChildren<QWidget *>("transform-wheel"))if(w->isVisible()){
        w->close();w->deleteLater();host->setFocus();return;
    }
    clearGesture();new TransformWheel(this,turn,exact,move,canvas,hold);
}
