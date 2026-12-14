// SPDX-License-Identifier: MIT
// Free camera is a viewport gesture, not an edit to Document or the undo stack.
namespace {
bool flyOwnsKey(int key) {
    switch(key) {
    case Qt::Key_W: case Qt::Key_A: case Qt::Key_S: case Qt::Key_D:
    case Qt::Key_Q: case Qt::Key_E: case Qt::Key_Shift:
    case Qt::Key_Left: case Qt::Key_Right: case Qt::Key_Up: case Qt::Key_Down:
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Escape: return true;
    default: return false;
    }
}
}
bool Viewport::startFlyCamera() {
    if(flyCameraActive())return true;
    if(!isVisible() || m_catalogueOnly || !m_grabbed.isEmpty() ||
       !m_carriedMesh.isEmpty() || m_turning || m_painting || m_dragCut)return false;
    setFocus(Qt::OtherFocusReason);
    clearGesture();
    m_flyRestore=workingCamera();
    m_flyKeys.clear();
    m_flySpeed=1.8;
    m_flyWarp=QGuiApplication::platformName()==QStringLiteral("xcb");
    m_orthographic=m_eyeLevel=false;
    m_insideCamera=true;
    m_insidePosition=m_eye;
    if((m_target-m_eye).lengthSquared()<.0025f)m_target=m_eye+QVector3D(0,0,-1);
    if(!m_flyTimer){
        m_flyTimer=new QTimer(this);
        m_flyTimer->setTimerType(Qt::PreciseTimer);
        connect(m_flyTimer,&QTimer::timeout,this,&Viewport::tickFlyCamera);
        m_flyHint=new QLabel(this);
        m_flyHint->setObjectName("free-camera-hint");
        m_flyHint->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_flyHint->setFocusPolicy(Qt::NoFocus);
        m_flyHint->setAlignment(Qt::AlignCenter);
        m_flyHint->setStyleSheet("QLabel { background: palette(base); color: palette(text);"
                                 " border: 1px solid palette(mid); border-radius: 4px; padding: 4px 7px; }");
    }
    // X11 supports a warp-generated mouse event with a known centre. Wayland
    // generally doesn't let clients move the pointer; use deltas/edge look there.
    if(m_flyWarp)grabMouse(QCursor(Qt::BlankCursor));
    else grabMouse();
    m_flyPointer=m_flyWarp?QPointF(rect().center()):QPointF(mapFromGlobal(QCursor::pos()));
    if(m_flyWarp)QCursor::setPos(mapToGlobal(rect().center()));
    refreshFlyHint();
    m_flyClock.start();
    m_flyTimer->start(16);
    emit flyCameraChanged(true);
    update();
    return true;
}
void Viewport::finishFlyCamera(bool accept) {
    if(!flyCameraActive())return;
    auto restore=std::move(m_flyRestore);
    m_flyRestore={};
    m_flyTimer->stop();
    m_flyHint->hide();
    m_flyKeys.clear();
    if(QWidget::mouseGrabber()==this)releaseMouse();
    if(!accept){
        restore();
    }else{
        // Normal camera handling already supports an exact interior eye pose.
        // Outside the room the regular perspective orbit stores the same eye
        // as target + radius * backward. No new document fields are needed.
        const auto room=m_document.room();
        const auto eye=m_insidePosition;
        const QPointF floor(eye.x(),eye.z());
        const bool interior=eye.y()>=.2f && eye.y()<=room["height"].toDouble() &&
            walllayers::offsetOutline(room,false,true).containsPoint(floor,Qt::OddEvenFill) &&
            !walllayers::solidFootprint(room,eye.y()).contains(floor);
        if(!interior){
            const auto back=(eye-m_target).normalized();
            m_yaw=std::atan2(back.x(),back.z());
            m_pitch=std::asin(std::clamp(back.y(),-1.f,1.f));
            const auto span=m_frameSpan>0?m_frameSpan:sceneSpan();
            m_target=eye-back*float(span*1.72*m_zoom);
            m_insideCamera=false;
        }
        m_eye=eye;
        update();
    }
    emit flyCameraChanged(false);
}
void Viewport::refreshFlyHint() {
    if(!flyCameraActive())return;
    m_flyHint->setText(tr("Fly  |  %1 m/s    Enter accept    Esc restore")
                       .arg(m_flySpeed,0,'f',1));
    m_flyHint->setMaximumWidth(std::max(1,width()-20));
    m_flyHint->setWordWrap(m_flyHint->sizeHint().width()>width()-20);
    m_flyHint->adjustSize();
    const int x=(width()-m_flyHint->width())/2;
    int y=12;
    if(const auto *wall=findChild<QWidget *>("wall-view-controls");wall && wall->isVisible() &&
       QRect(x,y,m_flyHint->width(),m_flyHint->height()).intersects(wall->geometry()))
        y=wall->geometry().bottom()+7;
    m_flyHint->move(x,y);
    m_flyHint->show();m_flyHint->raise();
}
void Viewport::tickFlyCamera() {
    if(!flyCameraActive())return;
    // Timer delivery can be delayed by software GL, but a key's held time
    // must still contribute movement. Clamp only larger stalls (e.g. suspend).
    const float elapsed=std::clamp(float(m_flyClock.restart())/1000.f,0.f,.125f);
    auto key=[this](int code){return m_flyKeys.contains(code)?1.f:0.f;};
    QPointF look(key(Qt::Key_Right)-key(Qt::Key_Left),key(Qt::Key_Down)-key(Qt::Key_Up));
    if(!m_flyWarp) {
        // At a Wayland edge, continue turning while the pointer rests
        // against it. Arrows also work if the compositor declines a grab.
        const auto p=m_flyPointer;
        if(rect().contains(p.toPoint())){
            if(p.x()<=3)look.rx()-=.35;else if(p.x()>=width()-4)look.rx()+=.35;
            if(p.y()<=3)look.ry()-=.35;else if(p.y()>=height()-4)look.ry()+=.35;
        }
    }
    if(!look.isNull())orbitBy(QPointF(look.x(),-look.y())*elapsed*160.);
    const auto forward=(m_target-m_insidePosition).normalized();
    const QVector3D worldUp(0,1,0);
    const auto right=QVector3D::crossProduct(forward,worldUp).normalized();
    const auto delta=forward*(key(Qt::Key_W)-key(Qt::Key_S))+
                     right*(key(Qt::Key_D)-key(Qt::Key_A))+
                     worldUp*(key(Qt::Key_E)-key(Qt::Key_Q));
    if(delta.lengthSquared()>0){
        const auto step=delta.normalized()*(m_flySpeed*elapsed*(key(Qt::Key_Shift)>0?3.f:1.f));
        const auto pos=m_insidePosition+step;
        if(std::abs(pos.x())<=980 && std::abs(pos.y())<=980 && std::abs(pos.z())<=980){
            m_insidePosition=pos;m_eye=pos;m_target+=step;update();
        }
    }
}
