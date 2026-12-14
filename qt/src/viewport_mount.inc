// SPDX-License-Identifier: MIT
// The mount is a *patch of real triangles*. A bounding-box face would
// miss recesses and openings; a smooth shading normal can point sideways.
namespace mount {
struct Foot {
    QPointF socket;     // relative to centre X and bottom Y
    QSizeF size;
    bool bracket=false;
    QVector<QRectF> bands={};
};
struct Triangle { QVector3D p[3]; };
QVector3D vertex(const Vertex &v) { return {v.x,v.y,v.z}; }

// Only the actual rear plate must fit. A lamp shade or the top of a tall
// pennant may extend well outside that plate. Do not auto-attach ordinary,
// unclassified furniture merely because it has a flat back.
Foot foot(const QJsonObject &item,const Vertex *mesh,int count,bool world){
    const auto w=item["w"].toDouble(),h=item["h"].toDouble(),d=item["d"].toDouble();
    const Foot whole{{0.,h*.5},{w,h}};
    if(!mesh || item["kind"]!="import")return whole;
    const double yaw=world?qDegreesToRadians(item["angle"].toDouble()):0.;
    const QVector3D origin=world?QVector3D(float(item["x"].toDouble()),float(item["y"].toDouble()),float(item["z"].toDouble())):QVector3D{};
    const QVector3D tangent(float(std::cos(yaw)),0,-float(std::sin(yaw)));
    const QVector3D along(-tangent.z(),0,tangent.x());
    // Conservative swept bounds by height. A projecting countertop can
    // pass behind an offset pole above its bracket, but not through it.
    constexpr int countY=32;
    QVector<QRectF> bands(countY);
    auto band=[&](double y){return std::clamp(int(y*countY/h),0,countY-1);};
    double left=w,right=-w,low=h,high=0,area=0;
    for(int k=0;k+2<count;k+=3){
        QPointF face[3];
        bool back=true;
        QRectF bounds;
        int first=countY-1,last=0;
        for(int i=0;i<3;++i){
            const auto p=vertex(mesh[k+i])-origin;
            const auto depth=QVector3D::dotProduct(p,along)+d*.5;
            if(std::abs(depth)>.0015)back=false;
            face[i]={QVector3D::dotProduct(p,tangent),p.y()};
            first=std::min(first,band(p.y()));last=std::max(last,band(p.y()));
            bounds|=QRectF(face[i].x()-.0001,depth-.0001,.0002,.0002);
        }
        for(int i=first;i<=last;i++)bands[i]|=bounds;
        if(!back)continue;
        const auto a=std::abs(cross(face[1]-face[0],face[2]-face[0]))*.5;
        if(a<1.e-10)continue;
        area+=a;
        for(auto p:face){
            left=std::min(left,p.x());right=std::max(right,p.x());
            low=std::min(low,p.y());high=std::max(high,p.y());
        }
    }
    const auto dx=right-left,dy=high-low;
    if(dx<.015 || dy<.015 || area<.25*dx*dy)return whole;
    return {{(right+left)*.5,(low+high)*.5},{dx,dy},
            std::max(dx,dy)<=.32 && (dx<w*.55 || dy<h*.55) && d<.65 && w<1.5 && h<2.5,bands};
}

// Clip the triangle instead of using its AABB: a diagonal bevel beside the
// footprint must not prevent mounting. This covers the entire gap travel.
bool obstructs(const Triangle &t,const QVector3D &lo,const QVector3D &hi){
    QVector3D poly[2][12];
    std::copy(std::begin(t.p),std::end(t.p),poly[0]);
    int n=3;
    for(int i=0;i<6 && n;i++){
        const int axis=i/2;
        const auto *a=poly[i%2];auto *b=poly[1-i%2];
        auto distance=[&](QVector3D p){return i%2?hi[axis]-p[axis]:p[axis]-lo[axis];};
        int next=0;
        for(int j=0;j<n;j++){
            const auto p=a[j],q=a[(j+1)%n];
            const auto dp=distance(p),dq=distance(q);
            if(dp>=0)b[next++]=p;
            if((dp>=0)!=(dq>=0))b[next++]=p+(q-p)*(dp/(dp-dq));
        }
        n=next;
    }
    return n!=0;
}

// A detailed flat panel can have thousands of coplanar triangles.
// Cancel equal, oppositely directed internal edges before testing the
// footprint. If no boundary enters it, the winding is constant throughout
// the plate. A covered centre therefore proves a covered patch. Exact
// edge keys never weld a small hole shut.
using Face=std::array<QPointF,3>;
bool continuous(const QVector<Face> &faces,const QRectF &patch){
    using Point=std::pair<double,double>;
    QHash<std::pair<Point,Point>,int> edges;
    bool covered=false;
    for(const auto &f:faces){
        bool contains=true;
        for(int i=0;i<3;i++){
            const auto a=f[i],b=f[(i+1)%3];
            const auto k=cross(a,b);
            if(k<0.)contains=false;
            if(std::max(a.x(),b.x())<=patch.left() || std::min(a.x(),b.x())>=patch.right() ||
               std::max(a.y(),b.y())<=patch.top() || std::min(a.y(),b.y())>=patch.bottom() ||
               std::abs(k)>=patch.width()*.5*std::abs(b.y()-a.y())+patch.height()*.5*std::abs(b.x()-a.x()))continue;
            const Point p{a.x(),a.y()},q{b.x(),b.y()};
            const bool forward=p<q;
            const auto key=forward?std::pair(p,q):std::pair(q,p);
            const auto balance=edges.value(key)+(forward?1:-1);
            if(balance)edges[key]=balance;else edges.remove(key);
        }
        covered|=contains;
    }
    return covered && edges.isEmpty();
}

bool backed(const Vertex *mesh,int count,QVector3D pin,QVector3D normal,const Foot &foot,
            const QJsonObject &item){
    const auto rx=foot.size.width()*.5,ry=foot.size.height()*.5;
    if(rx<.0075 || ry<.0075)return false;
    const QVector3D tangent(normal.z(),0,-normal.x());
    const auto half=item["w"].toDouble()*.5;
    const QVector3D lo(float(-half-foot.socket.x()+.0005),float(-foot.socket.y()+.0005),.0015f);
    const QVector3D hi(float(half-foot.socket.x()-.0005),float(item["h"].toDouble()-foot.socket.y()-.0005),
                       float(item["d"].toDouble()+.025));
    QVector<Face> faces;
    const QRectF back(-rx*.97,-ry*.97,rx*1.94,ry*1.94);
    // Check the backing depth as well as the front. A single plane, very
    // thin trim or an open aperture is not a place to fasten a bracket.
    std::array<double,9> depth;depth.fill(std::numeric_limits<double>::infinity());
    for(int k=0;k+2<count;k+=3){
        Triangle t;
        for(int i=0;i<3;i++){
            const auto p=vertex(mesh[k+i])-pin;
            t.p[i]={QVector3D::dotProduct(p,tangent),p.y(),QVector3D::dotProduct(p,normal)};
        }
        const auto a=t.p[0],b=t.p[1],c=t.p[2];
        const auto left=std::min({a.x(),b.x(),c.x()}),right=std::max({a.x(),b.x(),c.x()});
        const auto low=std::min({a.y(),b.y(),c.y()}),high=std::max({a.y(),b.y(),c.y()});
        if(right<lo.x() || left>hi.x() || high<lo.y() || low>hi.y())continue;
        const auto front=std::max({a.z(),b.z(),c.z()}),rear=std::min({a.z(),b.z(),c.z()});
        if(front>lo.z() && rear<=hi.z() && obstructs(t,lo,hi)){
            if(foot.bands.isEmpty())return false;
            const auto stride=item["h"].toDouble()/foot.bands.size();
            for(int j=0;j<foot.bands.size();j++){
                const auto &b=foot.bands[j];
                const auto bottom=j*stride-foot.socket.y();
                if(b.isEmpty() || low>bottom+stride || high<bottom)continue;
                const QVector3D start(float(b.left()-foot.socket.x()),float(bottom),std::max(lo.z(),float(b.top())));
                const QVector3D end(float(b.right()-foot.socket.x()),float(bottom+stride),float(b.bottom()+.025));
                if(front>=start.z() && rear<=end.z() && obstructs(t,start,end))return false;
            }
        }
        if(right<back.left() || left>back.right() || high<back.top() || low>back.bottom())continue;
        const auto p=a.toPointF(),q=b.toPointF(),r=c.toPointF();
        const auto det=cross(q-p,r-p);
        if(std::abs(det)<1.e-12)continue;
        if(front<=.0005f && rear>=-.0005f){
            // Normalize winding before taking a union, including split quads.
            faces.append(Face{p,det>0?q:r,det>0?r:q});
        }
        if(rear>=-.0005f)continue;
        for(int i=0;i<9;i++){
            const auto probe=QPointF((i%3-1)*rx*.85,(i/3-1)*ry*.85);
            const auto u=cross(probe-p,r-p)/det,v=cross(q-p,probe-p)/det;
            if(u<-.00001 || v<-.00001 || u+v>1.00001)continue;
            const auto d=-(a.z()+(b.z()-a.z())*u+(c.z()-a.z())*v);
            if(d>.0005)depth[i]=std::min(depth[i],d);
        }
    }
    for(const auto d:depth)if(!std::isfinite(d) || d<.004)return false;
    if(faces.size()>32 && continuous(faces,back))return true;
    if(faces.size()>2048)return false;
    QPainterPath region;region.setFillRule(Qt::WindingFill);
    for(const auto &f:faces){
        region.moveTo(f[0]);region.lineTo(f[1]);region.lineTo(f[2]);region.closeSubpath();
    }
    QPainterPath needed;needed.addRect(back);
    return needed.subtracted(region).isEmpty();
}
} // namespace mount

QRectF Viewport::mountPad(const QJsonObject &item){
    // The fixture geometry is constant throughout a single gesture.
    if(m_mountPad)return *m_mountPad;
    const auto id=item["id"].toString();
    const Vertex *mesh=m_carriedMesh.constData();
    int count=int(m_carriedMesh.size());
    if(!id.isEmpty())for(const auto &source:m_batches)if(source.object==id){
        mesh=m_vertices.constData()+source.first;count=source.count;break;
    }
    const auto foot=mount::foot(item,mesh,count,!id.isEmpty());
    QRectF pad;
    if(item["kind"]=="picture" || placementHint(item)=="wall" || foot.bracket || m_surfaceMove){
        pad.setSize(foot.size);pad.moveCenter(foot.socket);
    }
    m_mountPad=pad;
    m_mountBands=foot.bands;
    return pad;
}

// No value: not a side-mount request. An empty object means that we
// deliberately rejected the indicated face; never fall through to a floor.
std::optional<QJsonObject> Viewport::mountPreview(const std::optional<SurfaceHit> &hit,
                                                    const QJsonObject &item,QPointF screen) {
    if(!m_document.plannerPlacement())return std::nullopt;
    const auto ray=rayAt(screen);
    if(!ray)return std::nullopt;
    const bool direct=!m_grabbed.isEmpty() && !m_modalMove && item["hung"].toBool();
    const auto link=item["restsOn"].toObject();
    const auto angle=qDegreesToRadians(item["angle"].toDouble());
    if(direct && link.contains("face")){
        // Grab the pole, not just its bracket. The visible top can extend
        // above the cabinet, so project through the *grip* before picking
        // a new surface. A foreground obstacle still wins.
        const QVector3D normal(float(std::sin(angle)),0,float(std::cos(angle)));
        const auto denom=QVector3D::dotProduct(ray->direction,normal);
        if(denom<-.05f){
            const auto depth=QVector3D::dotProduct(m_grabPoint-ray->origin,normal)/denom;
            const auto next=ray->origin+ray->direction*depth;
            if(depth>0 && (!hit || QVector3D::dotProduct(hit->point-next,ray->direction)>-.002f)){
                const auto face=link["face"].toObject();
                const auto socket=point(face["socket"]);
                const auto pivot=position({item["x"].toDouble(),item["z"].toDouble()},float(item["y"].toDouble()+socket.y()));
                const auto pin=pivot+QVector3D(normal.z(),0,-normal.x())*float(socket.x())-
                    normal*float(item["d"].toDouble()*.5+face["gap"].toDouble())+(next-m_grabPoint);
                for(const auto &batch:m_batches)if(batch.object==link["id"] && !editorHidden(batch)){
                    const auto keep=mountAt(batch,item,pin,normal,true);
                    if(!keep.isEmpty())return keep;
                    break;
                }
            }
        }
    }
    if(!hit || hit->batch->object.isEmpty())return std::nullopt;
    const auto *tri=m_vertices.constData()+hit->triangle;
    const auto a=mount::vertex(tri[0]);
    auto normal=QVector3D::crossProduct(mount::vertex(tri[1])-a,mount::vertex(tri[2])-a);
    // QVector3D::normalized treats a cross product below 1e-5 as zero.
    // Fine triangles can be smaller than that. Match the picker instead.
    const auto area=normal.length();
    if(!(area>1.e-8f))return std::nullopt;
    normal*=1.f/area;
    if(std::abs(normal.y())>.01f)return std::nullopt;
    normal.setY(0);normal.normalize();
    if(QVector3D::dotProduct(normal,ray->direction)>0)normal=-normal;
    const auto pad=mountPad(item);
    if(pad.isEmpty())return std::nullopt;
    auto pin=hit->point;
    if(direct){
        const auto grip=QPointF::dotProduct(m_grabOffset,{std::cos(angle),-std::sin(angle)});
        pin+=QVector3D(normal.z(),0,-normal.x())*float(grip+pad.center().x());
        pin.setY(float(pin.y()+item["y"].toDouble()+pad.center().y()-m_grabPoint.y()));
    }
    return mountAt(*hit->batch,item,pin,normal);
}

QJsonObject Viewport::mountAt(const Batch &batch,const QJsonObject &item,QVector3D pin,
                              QVector3D normal,bool retained){
    const auto pad=mountPad(item);
    const mount::Foot foot{pad.center(),pad.size(),false,m_mountBands};
    QJsonObject host;
    for(const auto &raw:m_document.objects())if(raw.toObject()["id"]==batch.object){host=raw.toObject();break;}
    const QVector3D tangent(normal.z(),0,-normal.x());
    const auto clip=editorClip();
    auto supported=[&](QVector3D target){
        for(int x:{-1,1})for(int y:{-1,1}){
            const auto corner=target+tangent*float(x*foot.size.width()*.5)+QVector3D(0,float(y*foot.size.height()*.5),0);
            if(QVector3D::dotProduct(clip.toVector3D(),corner)>clip.w())return false;
        }
        return mount::backed(m_vertices.constData()+batch.first,batch.count,target,normal,foot,item);
    };
    bool snapped=false;
    if(!m_precision){
        // Quantize only in the face plane. Never introduce a normal gap
        // and never replace valid raw contact with a snapped-over edge.
        const auto step=preferenceNumber("snapping/furnitureStepMm",1,1000)/1000.;
        const auto centre=position({host.value("x").toDouble(),host.value("z").toDouble()},float(host.value("y").toDouble()));
        const auto along=QVector3D::dotProduct(pin-centre,tangent);
        auto candidate=pin+tangent*float(std::round(along/step)*step-along);
        candidate.setY(float(centre.y()+std::round((pin.y()-centre.y())/step)*step));
        if(supported(candidate)){pin=candidate;snapped=true;}
    }

    const auto old=item["restsOn"].toObject()["face"].toObject();
    const auto gap=m_mountGap.value_or(old["gap"].toDouble(.001));
    QJsonObject result;
    if(snapped || supported(pin))result=m_document.facePlacement(item,batch.object,{pin.x(),pin.z()},pin.y(),
                                                               {normal.x(),normal.z()},foot.socket,gap);
    if(retained && result.isEmpty())return {};
    m_mountGuide=MountGuide{pin,normal,foot.size};
    if(result.isEmpty())emit supportHint(tr("Choose a clear, solid mounting face."));
    else {
        m_supportName=host.value("name").toString();
        QString reason;
        emit supportHint(m_document.canPlace(result,&reason)?
            tr("Mount on %1 at %2 mm").arg(m_supportName).arg(qRound(pin.y()*1000)):reason);
    }
    return result;
}

// Exact coordinates share the picker geometry gate. In particular, typing
// a larger offset cannot silently jump a bracket across an open bay.
QPointF Viewport::mountAnchor(const QJsonObject &item){
    const auto face=item["restsOn"].toObject()["face"].toObject();
    if(face.isEmpty())return {};
    const auto axis=point(face["normal"]);
    return {QPointF::dotProduct(point(face["at"]),{axis.y(),-axis.x()}),
            item["y"].toDouble()+point(face["socket"]).y()};
}
QJsonObject Viewport::withMountAnchor(const QJsonObject &item,QPointF request) const {
    const auto link=item["restsOn"].toObject(),face=link["face"].toObject();
    const auto id=link["id"].toString();
    if(face.isEmpty() || !m_document.plannerPlacement())return {};
    const Batch *support=nullptr,*fixture=nullptr;
    for(const auto &batch:m_batches){
        if(batch.object==id)support=&batch;
        if(batch.object==item["id"])fixture=&batch;
    }
    if(!support || !fixture || !fixture->count || !support->count)return {};
    const auto *v=m_vertices.constData();
    const auto pad=mount::foot(item,v+fixture->first,fixture->count,true);
    const auto socket=point(face["socket"]);
    if(length(socket-pad.socket)>.0001)return {};
    const auto angle=qDegreesToRadians(item["angle"].toDouble());
    const QPointF normal(std::sin(angle),std::cos(angle)),tangent(normal.y(),-normal.x());
    const auto gap=face["gap"].toDouble();
    const auto at=QPointF(item["x"].toDouble(),item["z"].toDouble())-
        normal*(item["d"].toDouble()*.5+gap)+tangent*(socket.x()+request.x()-mountAnchor(item).x());
    if(!mount::backed(v+support->first,support->count,position(at,float(request.y())),position(normal),pad,item))return {};
    return m_document.facePlacement(item,id,at,request.y(),normal,socket,gap);
}

double Viewport::previewGap()const{
    if(m_preview.contains("wallAnchor"))return m_preview["wallAnchor"].toObject()["gap"].toDouble(.004);
    return m_preview["restsOn"].toObject()["face"].toObject()["gap"].toDouble();
}

void Viewport::paintMountGuide(QPainter &painter,bool valid)const{
    const auto &g=*m_mountGuide;
    const QVector3D tangent(g.normal.z(),0,-g.normal.x());
    const auto across=tangent*float(g.pad.width()*.5),up=QVector3D(0,float(g.pad.height()*.5),0);
    QPolygonF plate;
    for(auto v:{-across-up,across-up,across+up,-across+up})plate<<project(g.pin+v);
    const auto centre=project(g.pin);
    const auto n=project(g.pin+g.normal*.15f)-centre;
    const auto color=valid?QColor("#a8dfc6"):QColor("#ff826b");
    painter.save();painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color,1.4,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    painter.setBrush(QColor(color.red(),color.green(),color.blue(),32));
    painter.drawPolygon(plate);
    if(length(n)>2){
        const auto along=unit(n),side=perpendicular(along);
        const auto tip=centre+along*std::clamp(length(n),21.,44.);
        painter.drawLine(centre,tip);
        painter.drawPolyline(QPolygonF{tip-along*5.+side*3.,tip,tip-along*5.-side*3.});
    }
    painter.setBrush(QColor(32,32,32,216));painter.drawEllipse(centre,6,6);
    if(valid){painter.setBrush(color);painter.drawEllipse(centre,1.5,1.5);}
    else for(int k:{-1,1})painter.drawLine(centre-QPointF(2.5,k*2.5),centre+QPointF(2.5,k*2.5));
    painter.restore();
}
