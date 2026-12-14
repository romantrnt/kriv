// SPDX-License-Identifier: MIT
// Editor-only state. Neither the camera exported for Cycles nor the drawing
// consults this state. The legacy persisted section initializes a view once.
QRectF Viewport::sectionBounds() const {
    auto bounds=outline(m_document.room()).boundingRect();
    for(const auto &batch:m_batches)
        bounds|=QRectF(QPointF(batch.minimum.x(),batch.minimum.z()),QPointF(batch.maximum.x(),batch.maximum.z())).normalized();
    return bounds.isEmpty()?QRectF(-1,-1,2,2):bounds;
}
void Viewport::setWallMode(WallMode mode) {
    clearGesture();
    if(mode==Section && m_wallMode!=Section) m_beforeSection=m_wallMode;
    m_wallMode=mode;
    if(mode==Section && !m_cutSet){resetSection(m_cutAxis);return;}
    emit wallViewChanged();update();
}
void Viewport::showSectionHandles(bool show) {
    if(m_showCutHandles==show)return;
    if(m_dragCut)clearGesture();
    m_showCutHandles=show;
    update();emit wallViewChanged();
}
void Viewport::setManualHide(int i,bool hide) {
    if(hide)m_manualWalls.insert(i);else m_manualWalls.remove(i);
    update();
}
void Viewport::setSectionView(int axis,double coordinate,bool reverse) {
    m_cutAxis=std::clamp(axis,0,2);m_cutYaw=axis==1?90:0;m_cutTilt=axis==2?90:0;
    m_cutOffset=coordinate;m_cutReverse=reverse;m_cutSet=true;
    setWallMode(Section);
}
QVector3D Viewport::cutCentre() const {
    if(m_batches.isEmpty())return {};
    auto low=m_batches.first().minimum,high=m_batches.first().maximum;
    for(const auto &batch:m_batches)for(int i=0;i<3;++i){
        low[i]=std::min(low[i],batch.minimum[i]);high[i]=std::max(high[i],batch.maximum[i]);
    }
    return (low+high)*.5f;
}
// Place a camera-facing cut just in front of the *actual* selected mesh.
// A rotated AABB can extend through a wall in a tight room. Projecting the
// vertices once keeps the entire item visible without exposing that wall.
// The plane then lives in world space, not on the item or on the camera.
bool Viewport::sectionAtSelection() {
    const auto id=m_document.selection();
    const auto n=viewDirection();
    if(id.isEmpty() || n.isNull() || m_dragCut || holdingItem() || m_painting)return false;
    float nearFace=-std::numeric_limits<float>::infinity();
    const auto &mesh=std::as_const(m_vertices);
    for(const auto &batch:std::as_const(m_batches)) {
        if(batch.object!=id)continue;
        for(int i=batch.first;i<batch.first+batch.count;++i) {
            const auto &v=mesh[i];
            nearFace=std::max(nearFace,QVector3D::dotProduct({v.x,v.y,v.z},n));
        }
    }
    if(!std::isfinite(nearFace))return false;
    const auto dx=std::abs(n.x()),dy=std::abs(n.y()),dz=std::abs(n.z());
    m_cutAxis=dy>=std::max(dx,dz)?2:(dz>dx?1:0);
    m_cutYaw=qRadiansToDegrees(std::atan2(double(n.z()),double(n.x())));
    m_cutTilt=qRadiansToDegrees(std::atan2(double(n.y()),std::hypot(double(n.x()),double(n.z()))));
    m_cutOffset=double(nearFace)+.002;
    m_cutSet=true;m_cutReverse=false;m_showCutHandles=false;
    setWallMode(Section);
    return true;
}
void Viewport::resetSection(int axis) {
    const auto c=cutCentre();
    setSectionView(axis,axis==2?c.y():axis?c.z():c.x());
}
QVector3D Viewport::cutNormal() const {
    const auto a=qDegreesToRadians(m_cutYaw),b=qDegreesToRadians(m_cutTilt);
    return QVector3D(std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b)).normalized();
}
QVector3D Viewport::cutPivot() const {
    const auto c=cutCentre(),n=cutNormal();
    return c+n*float(m_cutOffset-QVector3D::dotProduct(c,n));
}
void Viewport::rotateSection(double yaw,double tilt) {
    const auto pivot=cutPivot();
    m_cutYaw=yaw;m_cutTilt=tilt;m_cutOffset=QVector3D::dotProduct(pivot,cutNormal());
    update();emit wallViewChanged();
}
void Viewport::flipSection(){m_cutReverse=!m_cutReverse;update();emit wallViewChanged();}
void Viewport::shiftSection(double v){m_cutOffset=v;update();emit wallViewChanged();}
QVector4D Viewport::editorClip() const {
    if(m_wallMode!=Section)return {0,0,0,1};
    const float s=m_cutReverse?-1.f:1.f;
    return QVector4D(cutNormal()*s,float(s*m_cutOffset));
}
QPointF Viewport::sectionHandle() const {
    const auto at=project(cutPivot());
    return {std::clamp(at.x(),20.,double(std::max(20,width()-20))),std::clamp(at.y(),65.,double(std::max(65,height()-24)))};
}
QPointF Viewport::normalScreen() const {
    const auto origin=cutPivot();
    auto vector=(project(origin+cutNormal()*.01f)-project(origin))*100.;
    if(QPointF::dotProduct(vector,vector)<36)vector={width()/std::max(.2,sceneSpan()),0};
    return vector;
}
QPainterPath Viewport::sectionArc(bool tilt) const {
    const auto at=sectionHandle();
    QPainterPath arc;
    // Disjoint screen-space handles remain usable in a head-on axis view.
    if(tilt)arc.arcMoveTo(QRectF(at-QPointF(50,50),QSizeF(100,100)),122);
    else arc.arcMoveTo(QRectF(at-QPointF(39,39),QSizeF(78,78)),23);
    if(tilt)arc.arcTo(QRectF(at-QPointF(50,50),QSizeF(100,100)),122,116);
    else arc.arcTo(QRectF(at-QPointF(39,39),QSizeF(78,78)),23,98);
    return arc;
}
void Viewport::paintSection(QPainter &p) const {
    const auto pivot=cutPivot(),n=cutNormal();
    const auto a=qDegreesToRadians(m_cutYaw);
    const QVector3D across(-std::sin(a),0,std::cos(a));
    const auto up=QVector3D::crossProduct(across,n);
    const auto half=float(sceneSpan()*.39);
    const auto h=std::min(half,float(std::max(.04,m_document.room()["height"].toDouble(2.7)*.55)));
    QPolygonF box;
    for(auto v:{pivot-across*half-up*h,pivot+across*half-up*h,pivot+across*half+up*h,pivot-across*half+up*h}){
        auto pt=project(v);if(pt.x()<-90000){box.clear();break;}box<<pt;
    }
    p.save();p.setRenderHint(QPainter::Antialiasing,true);
    p.setPen(QPen(QColor(255,191,97),1.2));p.setBrush(QColor(248,183,89,24));p.drawPolygon(box);
    const auto pt=sectionHandle();auto dir=normalScreen();dir*=(m_cutReverse?-1.:1.)/std::sqrt(QPointF::dotProduct(dir,dir));
    const auto end=pt+dir*66,side=QPointF(-dir.y(),dir.x());
    p.setPen(QPen(QColor("#342e26"),5,Qt::SolidLine,Qt::RoundCap));p.drawLine(pt,end);
    p.setPen(QPen(QColor("#ffbf61"),3));p.drawLine(pt,end);
    p.setBrush(QColor("#ffbf61"));p.drawPolygon(QPolygonF{end+dir*7,end-dir*6+side*5,end-dir*6-side*5});
    p.setPen(QPen(QColor("#342e26"),1.5));p.drawEllipse(pt,8,8);
    p.setBrush(Qt::NoBrush);
    for(bool tilt:{false,true}){
        const auto path=sectionArc(tilt);
        p.setPen(QPen(QColor(32,32,33,190),6,Qt::SolidLine,Qt::RoundCap));p.drawPath(path);
        p.setPen(QPen(tilt?QColor("#b1d5ef"):QColor("#efad92"),3,Qt::SolidLine,Qt::RoundCap));p.drawPath(path);
        p.drawEllipse(path.pointAtPercent(.5),3,3);
    }
    const auto label=QString("%1°   %2°     %3").arg(m_cutYaw,0,'f',1).arg(m_cutTilt,0,'f',1).arg(displayLength(m_cutOffset));
    const int w=p.fontMetrics().horizontalAdvance(label)+14;
    QRectF tag(std::clamp(pt.x()-w*.5,2.,double(std::max(2,width()-w-2))),pt.y()+93<height()?pt.y()+71:pt.y()-85,w,22);
    p.setPen(Qt::NoPen);p.setBrush(QColor(35,36,38,230));p.drawRoundedRect(tag,3,3);
    p.setPen(Qt::white);p.drawText(tag,Qt::AlignCenter,label);p.restore();
}
bool Viewport::startSectionGesture(QPointF at) {
    const auto anchor=sectionHandle();QPainterPathStroker stroke;stroke.setWidth(17);
    const auto axis=normalScreen();auto to=axis*((m_cutReverse?-1.:1.)*74./std::sqrt(QPointF::dotProduct(axis,axis)));
    QPainterPath shaft;shaft.moveTo(anchor);shaft.lineTo(anchor+to);
    const int handle=stroke.createStroke(sectionArc(false)).contains(at)?2:
        stroke.createStroke(sectionArc(true)).contains(at)?3:
        (stroke.createStroke(shaft).contains(at) || QLineF(at,anchor).length()<=13)?1:0;
    if(!handle)return false;
    clearGesture();m_dragCut=handle;m_dragStart=m_cutOffset;m_dragOrigin=at;
    m_startPivot=cutPivot();m_startYaw=m_cutYaw;m_startTilt=m_cutTilt;m_cutScreenAxis=axis;
    setCursor(Qt::ClosedHandCursor);return true;
}
void Viewport::dragSection(QPointF pt) {
    const auto shift=pt-m_dragOrigin;
    if(m_dragCut==1) {
        const auto delta=QPointF::dotProduct(shift,m_cutScreenAxis)/QPointF::dotProduct(m_cutScreenAxis,m_cutScreenAxis);
        m_cutOffset=m_dragStart+delta;
    } else {
        auto angle=m_dragCut==2?m_startYaw+shift.x()*.5:m_startTilt-shift.y()*.5;
        if(QApplication::keyboardModifiers()&Qt::ShiftModifier)angle=std::round(angle/15)*15;
        if(m_dragCut==2)m_cutYaw=std::remainder(angle,360.);else m_cutTilt=std::clamp(angle,-90.,90.);
        m_cutOffset=QVector3D::dotProduct(cutNormal(),m_startPivot);
    }
    update();
}
QStringList Viewport::focusRooms() const {
    QStringList names;for(const auto &r:m_rooms)names<<r.title;return names;
}
void Viewport::focusRoom(int i) {
    m_focusRoom=(i>=0 && i<m_rooms.size())?i:-1;
    setWallMode(ByAngle);
}
void Viewport::syncRoomView(bool replaced) {
    auto room=m_document.room();
    // Close only explicit door gaps while finding connected floor regions.
    // No inference from imported meshes. Keep islands and holes out of targets.
    auto parts=room["partitions"].toArray();
    for(int i=0;i<parts.size();++i){auto p=parts.at(i).toObject();p.remove("door");parts[i]=p;}
    room["partitions"]=parts;
    QJsonObject key;
    for(auto k:{"points","partitions","areaZones","thickness","wallLayers"})key.insert(k,room.value(k));
    if(!replaced && m_layoutKey==key)return;
    m_layoutKey=key;m_focusRoom=-1;m_manualWalls.clear();m_obstacles.clear();m_rooms.clear();
    if(replaced) {
        m_cutSet=false;m_wallMode=ByAngle;
        const auto prior=room["section"].toObject();
        if(prior["enabled"].toBool())setSectionView(prior["axis"].toInt(),prior["offset"].toDouble());
    }
    const auto floor=finishedFloorFootprint(room);
    auto add=[&](const QPainterPath &shape,QString title){
        auto bounds=shape.boundingRect();RoomFocus r;r.title=title;
        for(int y=0;y<7;++y)for(int x=0;x<7;++x) {
            auto at=bounds.topLeft()+QPointF(bounds.width()*(x+.5)/7,bounds.height()*(y+.5)/7);
            if(shape.contains(at) && floor.contains(at))r.targets.append(at);
        }
        if(!r.targets.isEmpty())m_rooms.append(r);
    };
    for(auto value:room["areaZones"].toArray()){
        const auto zone=value.toObject();QPolygonF polygon;
        for(auto xy:zone["points"].toArray())polygon.append(point(xy));
        add(polygonPath(polygon).intersected(floor),zone["name"].toString());
    }
    if(m_rooms.isEmpty() && !parts.isEmpty()){
        for(auto poly:floor.toSubpathPolygons()) {
            const auto path=polygonPath(poly);
            add(path.intersected(floor),tr("Room %1 (%2 m²)").arg(m_rooms.size()+1).arg(walllayers::pathArea(path),0,'f',1));
        }
        if(m_rooms.size()<2)m_rooms.clear();
    }
    emit wallViewChanged();
}
void Viewport::updateSightLines() {
    const auto previous=m_obstacles;
    m_obstacles.clear();
    if(m_wallMode!=ByAngle || m_wallPainting)return;
    QVector<QPointF> targets;
    if(m_focusRoom>=0)targets=m_rooms[m_focusRoom].targets;
    // Only an actual selection or hover can reveal an obstruction. A
    // projected floor point behind a wall is not a request to hide it.
    if(m_seeThrough && m_document.plannerPlacement() && !m_insideCamera){
        if(m_focusRoom<0 && m_carriedMesh.isEmpty()){
            const auto id=m_hoverSubject.isEmpty()?m_document.selection():m_hoverSubject;
            for(auto raw:m_document.objects()){
                const auto object=raw.toObject();
                if(object["id"]==id && !isCad(object) && !object["hung"].toBool()){
                    targets.append(QPointF(object["x"].toDouble(),object["z"].toDouble()));break;
                }
            }
        }
    }
    if(targets.isEmpty())return;
    const auto room=m_document.room();
    const auto h=room["height"].toDouble();
    const int count=outline(room).size()+room["partitions"].toArray().size();
    for(int i=0;i<count;++i){
        const auto axis=wallAxis(room,i);
        const auto tolerance=previous.contains(i)?.035:-.01;
        for(auto at:targets){
            const auto target=position(at,.15f);
            const auto eye=m_orthographic?target+viewDirection()*100.f:m_eye;
            const QLineF ray(at,{eye.x(),eye.z()});QPointF hit;
            if(ray.length()<.001 || ray.intersects(axis,&hit)!=QLineF::BoundedIntersection)continue;
            const auto t=QLineF(at,hit).length()/ray.length();
            const auto y=target.y()+t*(eye.y()-target.y());
            if(t>.00001 && t<.99999 && y>=0 && y<h+tolerance){m_obstacles.insert(i);break;}
        }
    }
}
bool Viewport::wallOmitted(int i) const {
    if(m_wallMode==AllWalls)return false;
    return m_manualWalls.contains(i) || (m_wallMode==ByAngle && m_obstacles.contains(i));
}
bool Viewport::editorHidden(const Batch &batch) const {
    const int wall=batch.door?batch.door->wall:batch.paintWall;
    if(wall>=0 && wallOmitted(wall))return true;
    return m_wallMode==ByAngle && (m_focusRoom<0 || m_wallPainting) && hidden(batch);
}
