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
    m_wallMode=mode;
    if(mode==Section && !m_cutSet){resetSection(m_cutAxis);return;}
    emit wallViewChanged();update();
}
void Viewport::setManualHide(int i,bool hide) {
    if(hide)m_manualWalls.insert(i);else m_manualWalls.remove(i);
    update();
}
void Viewport::setSectionView(int axis,double coordinate,bool reverse) {
    m_cutAxis=axis==1?1:0;m_cutOffset=coordinate;m_cutReverse=reverse;m_cutSet=true;
    setWallMode(Section);
}
void Viewport::resetSection(int axis) {
    const auto c=sectionBounds().center();
    setSectionView(axis,axis?c.y():c.x());
}
QVector4D Viewport::editorClip() const {
    if(m_wallMode!=Section)return {0,0,0,1};
    const float s=m_cutReverse?-1.f:1.f;
    return {m_cutAxis?0.f:s,0.f,m_cutAxis?s:0.f,float(s*m_cutOffset)};
}
QPointF Viewport::sectionHandle() const {
    auto c=sectionBounds().center();
    if(m_cutAxis)c.setY(m_cutOffset);else c.setX(m_cutOffset);
    const auto at=project(position(c,float(m_document.room()["height"].toDouble(1)*.44)));
    return {std::clamp(at.x(),20.,double(std::max(20,width()-20))),std::clamp(at.y(),58.,double(std::max(58,height()-24)))};
}
void Viewport::paintSection(QPainter &p) const {
    const auto b=sectionBounds();
    const float h=m_document.room()["height"].toDouble(1);
    const auto a=m_cutAxis?QPointF(b.left(),m_cutOffset):QPointF(m_cutOffset,b.top());
    const auto z=m_cutAxis?QPointF(b.right(),m_cutOffset):QPointF(m_cutOffset,b.bottom());
    QPolygonF box;
    for(auto v:{position(a,0),position(z,0),position(z,h),position(a,h)}) {
        auto pt=project(v);if(pt.x()<-90000){box.clear();break;}box<<pt;
    }
    p.save();p.setRenderHint(QPainter::Antialiasing,true);
    p.setPen(QPen(QColor(255,191,97),1.5,Qt::DashLine));p.setBrush(QColor(248,183,89,20));p.drawPolygon(box);
    auto pt=sectionHandle();p.setPen(QPen(QColor("#342e26"),1.5));p.setBrush(QColor("#ffbf61"));
    p.drawEllipse(pt,14,14);p.drawText(QRectF(pt.x()-14,pt.y()-14,28,28),Qt::AlignCenter,QStringLiteral("↔"));
    auto label=QString("%1  %2 mm").arg(m_cutAxis?"Z":"X").arg(qRound(m_cutOffset*1000));
    const int w=p.fontMetrics().horizontalAdvance(label)+14;
    QRectF tag(pt.x()+18+w<width()?pt.x()+18:pt.x()-18-w,pt.y()-11,w,22);
    p.setPen(Qt::NoPen);p.setBrush(QColor(35,36,38,230));p.drawRoundedRect(tag,3,3);
    p.setPen(Qt::white);p.drawText(tag,Qt::AlignCenter,label);p.restore();
}
void Viewport::dragSection(QPointF pt) {
    const auto b=sectionBounds();
    const auto delta=QPointF::dotProduct(pt-m_dragOrigin,m_cutScreenAxis)/QPointF::dotProduct(m_cutScreenAxis,m_cutScreenAxis);
    m_cutOffset=std::clamp(m_dragStart+delta,m_cutAxis?b.top():b.left(),m_cutAxis?b.bottom():b.right());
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
            add(path.intersected(floor),tr("Room %1 · %2 m²").arg(m_rooms.size()+1).arg(walllayers::pathArea(path),'f',1));
        }
        if(m_rooms.size()<2)m_rooms.clear();
    }
    emit wallViewChanged();
}
void Viewport::updateSightLines() {
    const auto previous=m_obstacles;
    m_obstacles.clear();
    if(m_wallMode!=ByAngle || m_focusRoom<0 || m_wallPainting)return;
    const auto room=m_document.room();
    const auto h=room["height"].toDouble();
    const int count=outline(room).size()+room["partitions"].toArray().size();
    for(int i=0;i<count;++i){
        const auto axis=wallAxis(room,i);
        const auto tolerance=previous.contains(i)?.035:-.01;
        for(auto at:m_rooms[m_focusRoom].targets){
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
    return m_manualWalls.contains(i) || (m_wallMode==ByAngle && m_focusRoom>=0 && m_obstacles.contains(i));
}
bool Viewport::editorHidden(const Batch &batch) const {
    const int wall=batch.door?batch.door->wall:batch.paintWall;
    if(wall>=0 && wallOmitted(wall))return true;
    return m_wallMode==ByAngle && (m_focusRoom<0 || m_wallPainting) && hidden(batch);
}
