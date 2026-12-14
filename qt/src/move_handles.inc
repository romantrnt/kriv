// SPDX-License-Identifier: MIT
// Screen geometry is shared by drawing and picking. Plane motion uses world
// ray intersections, with the same Y-up convention as the document.
struct MoveHandles {
    QPointF c,d[3];
    QPolygonF face[3];
    bool visible=false;
    MoveHandles(const Viewport &view,const QVector3D &pivot){
        c=view.project(pivot);
        if(!QRectF(view.rect()).contains(c))return;
        visible=true;
        for(int i=0;i<3;i++){
            auto p=pivot;p[i]+=.1f;
            const auto v=view.project(p)-c;
            if(length(v)>.25)d[i]=v/length(v);
        }
        for(int k=0;k<3;k++){
            auto a=d[(k+1)%3],b=d[(k+2)%3];
            if(std::abs(a.x()*b.y()-a.y()*b.x())<.19)continue;
            // Keep targets separated as a pair of axes foreshortens.
            auto mid=c+(a+b)*(36./std::max(.22,double(length(a+b))));
            face[k]<<mid-(a+b)*8<<mid+(a-b)*8<<mid+(a+b)*8<<mid+(b-a)*8;
        }
    }
    int hit(QPointF at) const {
        if(!visible)return -1;
        for(int k=0;k<3;k++)if(face[k].containsPoint(at,Qt::OddEvenFill))return k+3;
        for(int k=0;k<3;k++)if(!d[k].isNull()){
            const double along=QPointF::dotProduct(at-c,d[k]);
            if(along>=18 && along<=105 && length(at-c-along*d[k])<8)return k;
        }
        return -1;
    }
    void paint(QPainter &p,int active) const {
        if(!visible)return;
        p.save();p.setRenderHint(QPainter::Antialiasing);
        const QColor colors[]={QColor("#d4777b"),QColor("#85b77c"),QColor("#7c9ed8")};
        p.setPen(QPen(QColor(35,35,35,185),4));p.setBrush(Qt::NoBrush);p.drawEllipse(c,13,13);
        p.setPen(QPen(Qt::white,1.6));p.drawEllipse(c,13,13);
        for(int i=0;i<3;i++){
            if(d[i].isNull())continue;
            const QColor color=active==i?QColor("#ffde91"):colors[i];
            const QPointF side(-d[i].y(),d[i].x());
            p.setPen(QPen(QColor(28,28,28,125),5));p.drawLine(c+d[i]*15,c+d[i]*82);
            p.setPen(QPen(color,active==i?3.6:2.6));p.drawLine(c+d[i]*14,c+d[i]*83);
            p.setBrush(color);p.setPen(QPen(QColor(20,20,20,90),1));
            p.drawPolygon(QPolygonF{c+d[i]*100,c+d[i]*80+side*6,c+d[i]*80-side*6});
            if(face[i].isEmpty())continue;
            auto ink=active==i+3?QColor("#ffde91"):colors[i];
            p.setPen(QPen(ink,1.4));ink.setAlpha(145);p.setBrush(ink);p.drawPolygon(face[i]);
        }
        p.restore();
    }
};
bool Viewport::handlesAvailable() const {
    if(m_document.plannerPlacement() || m_wallPainting || m_catalogueOnly || m_interactionTool!=0 ||
       m_modalMove || m_document.selectedObject().isEmpty() || m_document.selectedObject()["hung"].toBool())return false;
    const auto clip=editorClip();
    return QVector4D::dotProduct(QVector4D(handlePivot(),-1.f),clip)<=0.f;
}
QVector3D Viewport::handlePivot() const {
    // A grab by the body has no active axis. Its mesh and guide already use
    // the transient pose. Never follow a different item dragged from Library.
    const bool movingSelection=m_moving && !m_preview.isEmpty() &&
        !m_grabbed.isEmpty() && m_grabbed==m_document.selection();
    const auto item=movingSelection?m_preview:m_document.selectedObject();
    return {float(item["x"].toDouble()),float(item["y"].toDouble()+item["h"].toDouble()*.5),float(item["z"].toDouble())};
}
bool Viewport::beginHandle(QPointF at){
    if(!handlesAvailable())return false;
    const auto pivot=handlePivot();
    const int part=MoveHandles(*this,pivot).hit(at);
    if(part<0)return false;
    clearGesture();m_handle=part;m_press=at;m_grabbed=m_document.selection();m_grabOriginal=m_document.selectedObject();
    m_grabPoint=pivot;m_moveAxis=part<3?part:-1;
    setCursor(Qt::ClosedHandCursor);update();return true;
}
void Viewport::dragHandle(QPointF at) {
    auto start=rayAt(m_press),now=rayAt(at);
    if(!start || !now)return;
    int k=m_handle%3;QVector3D axis;axis[k]=1;
    auto normal=axis;
    if(m_handle<3){
        normal=start->direction-axis*QVector3D::dotProduct(start->direction,axis);
        if(normal.length()<.01f)return;
        normal.normalize();
    }
    auto intersect=[&](const Ray &r,QVector3D &hit){
        const auto den=QVector3D::dotProduct(normal,r.direction);
        if(std::abs(den)<.0001f)return false;
        const auto t=QVector3D::dotProduct(m_grabPoint-r.origin,normal)/den;
        if(t<0 || t>400)return false;
        hit=r.origin+r.direction*t;return true;
    };
    QVector3D a,b;if(!intersect(*start,a)||!intersect(*now,b))return;
    m_preview=m_grabOriginal;
    for(int i=0;i<3;i++)if((m_handle<3)==(k==i)){
        const auto key=QString("xyz").mid(i,1);
        m_preview[key]=m_grabOriginal[key].toDouble()+double(b[i]-a[i]);
    }
    m_moving=true;update();
}
