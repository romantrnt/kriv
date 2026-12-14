// SPDX-License-Identifier: MIT
#include "viewport_mount.inc"
// Real triangle contact matters on shelves, cushions, imported beds and
// hollow props. A top-of-bounds test alone places items on empty air.
// Sample the centre and both axes of the load-bearing footprint. Ignore
// geometry below the deck and reject an obstruction above it (e.g. a shelf).
bool Viewport::surfaceContact(const QJsonObject &item,const Batch &batch) const {
    const auto y=float(item["y"].toDouble());
    const auto top=y+float(item["h"].toDouble());
    const auto centre=QPointF(item["x"].toDouble(),item["z"].toDouble());
    const auto corners=footprint(item);
    if(corners.size()!=4)return true; // custom CAD profiles use their own footprint gate
    const auto mid=(corners[0]+corners[2])*.5;
    std::array<QPointF,9> points{centre};
    for(int i=0;i<4;++i) {
        // Avoid bevels along the outer few millimetres of a drawn surface.
        points[1+i]=mid+(corners[i]-mid)*.95;
        points[5+i]=mid+((corners[i]+corners[(i+1)%4])*.5-mid)*.95;
    }
    const auto bounds=corners.boundingRect().adjusted(-.001,-.001,.001,.001);
    unsigned found=0;
    const auto *v=m_vertices.constData();
    for(int k=batch.first;k+2<batch.first+batch.count;k+=3){
        const auto &a=v[k],&b=v[k+1],&c=v[k+2];
        if(std::max({a.y,b.y,c.y})<y-.002f || std::min({a.y,b.y,c.y})>top+.002f ||
           std::max({a.x,b.x,c.x})<bounds.left() || std::min({a.x,b.x,c.x})>bounds.right() ||
           std::max({a.z,b.z,c.z})<bounds.top() || std::min({a.z,b.z,c.z})>bounds.bottom())continue;
        const auto ab=QPointF(b.x-a.x,b.z-a.z),ac=QPointF(c.x-a.x,c.z-a.z);
        const auto determinant=cross(ab,ac);
        if(std::abs(determinant)<1.e-12)continue;
        for(int i=0;i<9;++i) {
            const auto delta=points[i]-QPointF(a.x,a.z);
            const auto u=cross(delta,ac)/determinant,vv=cross(ab,delta)/determinant;
            if(u<-.00005 || vv<-.00005 || u+vv>1.00005)continue;
            const auto hitY=a.y+(b.y-a.y)*u+(c.y-a.y)*vv;
            if(hitY>y+.003 && hitY<top-.001)return false;
            if(std::abs(hitY-y)<=.0025 && (a.ny+b.ny+c.ny)>.5f)found|=1u<<i;
        }
        if(found==511 && batch.maximum.y()<=y+.003f)return true;
    }
    return found==511;
}
QJsonObject Viewport::surfacePreview(QJsonObject item,QPointF screen) {
    m_supportName.clear();m_mountGuide.reset();
    if(item.isEmpty())return {};
    // Pick what is visible, not a cutaway for the previous drag sample.
    if(!m_grabbed.isEmpty()){m_hoverSubject.clear();updateSightLines();}
    const auto mount=placementHint(item);
    const bool textile=rugTextile(item);
    const bool frame=item.value("kind")=="picture";
    const bool direct=!m_grabbed.isEmpty() && !m_modalMove;
    const auto id=item.value("id").toString();
    std::optional<SurfaceHit> hit;
    const bool floorRug=textile && !item.value("hung").toBool();
    if((mount=="wall" || frame || textile || canHangImport(item)) && (!floorRug || m_hangRug)){
        hit=pick(screen,id);
        if(!textile && (frame || canHangImport(item))){
            if(auto side=mountPreview(hit,item,screen))return *side;
        }
        if(hit && hit->batch->paintWall>=0 && hit->batch->paintSides.value(hit->triangle)!=0 &&
           (textile || !mountPad(item).isEmpty())){
            const auto wall=hit->batch->paintWall;
            const auto axis=wallAxis(m_document.room(),wall);
            const auto along=unit(axis.p2()-axis.p1());
            const auto sign=hit->batch->paintSides.value(hit->triangle);
            const bool reverse=QPointF::dotProduct(perpendicular(along),inwardNormal(m_document.room(),wall))*sign<0;
            double distance=QPointF::dotProduct(QPointF(hit->point.x(),hit->point.z())-axis.p1(),along);
            double height=hit->point.y();
            const auto pad=textile?QRectF{}:mountPad(item);
            const auto n=inwardNormal(m_document.room(),wall)*(reverse?-1.:1.);
            const QPointF tangent(n.y(),-n.x());
            if(direct && item.value("hung").toBool()){
                // Preserve the actual picked point across perpendicular faces.
                const auto a=qDegreesToRadians(item.value("angle").toDouble());
                const auto dx=QPointF::dotProduct(m_grabOffset,{std::cos(a),-std::sin(a)});
                distance+=dx*QPointF::dotProduct(along,tangent);
                height+=item.value("y").toDouble()+item.value("h").toDouble()*.5-m_grabPoint.y();
            }else if(!pad.isEmpty()){
                distance-=pad.center().x()*QPointF::dotProduct(along,tangent);
                height+=item.value("h").toDouble()*.5-pad.center().y();
            }
            if(!m_precision){
                const auto step=preferenceNumber("snapping/furnitureStepMm",1,1000)/1000.;
                distance=std::round(distance/step)*step;
                height=std::round(height/step)*step;
            }
            QString error;
            auto mounted=m_document.wallPlacement(item,wall,reverse,&error,QPointF(distance,height));
            if(!pad.isEmpty()){
                if(m_mountGap && !mounted.isEmpty())mounted=m_document.mountGap(mounted,*m_mountGap);
                auto pin=hit->point;
                if(!mounted.isEmpty()){
                    const auto gap=mounted.value("wallAnchor").toObject()["gap"].toDouble(.004);
                    const auto at=QPointF(mounted.value("x").toDouble(),mounted.value("z").toDouble())+
                        tangent*pad.center().x()-n*(mounted.value("d").toDouble()*.5+gap);
                    pin=position(at,float(mounted.value("y").toDouble()+pad.center().y()));
                }
                m_mountGuide=MountGuide{pin,position(n),pad.size()};
            }
            if(mounted.isEmpty())emit notice(error.isEmpty()?tr("Point at the visible face of a wall."):error);
            else {
                if(id.isEmpty())mounted.remove("floorPose");
                m_supportName=tr("Wall %1").arg(wall+1);
            }
            return mounted;
        }
        if(mount=="wall" && item.value("kind")=="import" && !item.contains("behavior") &&
           hit && m_vertices.at(hit->triangle).ny>.97f){
            // An ordinary GLB can be taken off a face with the same drag.
            // Declared wall fixtures retain their mount constraint.
            item.remove("hung");item.remove("wallAnchor");item.remove("restsOn");
        }else if(mount=="wall" && (!textile || !hit || !hit->batch->object.isEmpty() || std::abs(hit->point.y())>.002f)){
            emit notice(tr("Point at the visible face of a wall."));return {};
        }
        if(textile && item.value("hung").toBool()){
            const double depth=item["h"].toDouble();
            item["h"]=item["d"].toDouble();item["d"]=depth;item.remove("hung");
            item.remove("wallAnchor");item.remove("looseRoll");
            item["angle"]=item.take("floorPose").toObject()["angle"].toDouble();
            if(auto at=floorPoint(screen)) {
                m_supportName=tr("Floor");
                return m_document.onSurface(m_document.atPosition(item,*at,m_precision),{});
            }
            return {};
        }
    }
    if(mount=="ceiling" && m_wallMode==ByAngle && !outline(m_document.room()).isEmpty()){
        if(const auto at=floorPoint(screen)){
            item.remove("restsOn");item["y"]=m_document.room()["height"].toDouble()-item["h"].toDouble();
            m_supportName=tr("Ceiling");return m_document.atPosition(item,*at+m_grabOffset,m_precision);
        }
        return {};
    }
    // A floor lamp held by its shade should follow the grip, not the
    // floor a metre behind it. A real horizontal support still wins.
    bool floorLamp=direct && item["kind"]=="lamp" && !item.contains("restsOn") && item["y"].toDouble()<.01;
    if(floorLamp){
        hit=pick(screen,id);
        if(hit && !hit->batch->object.isEmpty() && m_vertices.at(hit->triangle).ny>.97f)floorLamp=false;
    }
    if(!m_surfaceMove && (floorRug || ((movesOnFloor(item) || floorLamp || textile) && m_wallMode==ByAngle))){
        // The grip can be above a low wall, but never slip through it to a
        // valid far floor. Only test wall batches, not every furniture mesh.
        const auto barrier=pick(screen,{},PickLayer::Walls);
        if(floorRug && barrier && barrier->batch->paintWall>=0){
            if(m_hangRug){emit notice(tr("Point at the visible face of a wall."));return {};}
            // Aim at the foot of the visible face, not at the ray's floor
            // intersection behind it. Keep the tangential grip and original
            // yaw; besideWall slides the whole footprint up to the finish.
            const auto wall=barrier->batch->paintWall;
            const auto axis=wallAxis(m_document.room(),wall);
            const auto tangent=unit(axis.p2()-axis.p1());
            const QPointF face(barrier->point.x(),barrier->point.z());
            const auto at=face+tangent*QPointF::dotProduct(m_grabOffset,tangent);
            item=m_document.atPosition(m_document.onSurface(item,{}),at,m_precision);
            const auto eye=m_orthographic?viewDirection():m_eye-barrier->point;
            const auto side=axis.p1()+tangent*QPointF::dotProduct(face-axis.p1(),tangent)
                           +QPointF(eye.x(),eye.z())*.001;
            m_supportName=tr("Floor");
            return m_document.besideWall(item,m_precision,nullptr,side);
        }
        if(barrier && barrier->point.y()>(direct?m_grabPoint.y():0.)+.002){
            emit notice(tr("Point at the floor or a horizontal surface."));return {};
        }
        if(auto p=floorPoint(screen)){
            auto at=*p;
            item=m_document.onSurface(item,{});m_supportName=tr("Floor");
            if(direct)if(auto grip=floorPoint(screen,m_grabPoint.y()))at=*grip;
            item=m_document.atPosition(item,at+m_grabOffset,m_precision);
            if(!barrier && length(at-*p)>.12 && !m_document.canPlace(item)){
                const auto floor=m_document.atPosition(item,*p+m_grabOffset,m_precision);
                if(m_document.canPlace(floor))item=floor;
            }
            return m_document.besideWall(item,m_precision,floorRug?nullptr:&m_supportName,at);
        }
        return {};
    }
    if(!hit)hit=pick(screen,id);
    // Preserve an existing grip even when the ray falls over the lip or down
    // onto the floor. Never attract objects through a section cut or a wall.
    const auto oldId=item.value("restsOn").toObject()["id"].toString();
    auto report=[&](const QJsonObject &result,const QString &support){
        m_supportName=tr("Floor");
        for(const auto &raw:m_document.objects())if(raw.toObject()["id"].toString()==support){
            m_supportName=raw.toObject()["name"].toString();break;
        }
        QString reason;
        emit supportHint(m_document.canPlace(result,&reason)?
            tr("%1, %2 mm").arg(m_supportName).arg(qRound(result["y"].toDouble()*1000)):reason);
        return result;
    };
    if(direct && !oldId.isEmpty()){
        if(const auto grip=floorPoint(screen,m_grabPoint.y())){
            // Looking through the back of an open shelf must not release
            // the load. A nearer wall or object still blocks the grip.
            const auto ray=rayAt(screen);
            const bool visible=ray && (!hit || hit->batch->object==oldId ||
                QVector3D::dotProduct(hit->point-position(*grip,m_grabPoint.y()),ray->direction)>-.002f);
            const auto anchored=m_document.onSurface(m_document.atPosition(item,*grip+m_grabOffset,m_precision),oldId,m_support,.05);
            if(visible && !anchored.isEmpty()){
                const QVector3D target(float(anchored["x"].toDouble()),m_support,float(anchored["z"].toDouble()));
                const auto clip=editorClip();
                if(QVector3D::dotProduct(clip.toVector3D(),target)<=clip.w()){
                    for(const auto &batch:m_batches)if(batch.object==oldId && !editorHidden(batch) && surfaceContact(anchored,batch))
                        return report(anchored,oldId);
                }
            }
        }
    }
    if(m_wallMode==ByAngle && item.value("kind")=="import" && !item.contains("behavior") &&
       !item.value("hung").toBool() && direct && item.value("y").toDouble()<.01 &&
       (!hit || hit->batch->object.isEmpty())){
        if(const auto grip=floorPoint(screen,m_grabPoint.y())){
            m_supportName=tr("Floor");item=m_document.onSurface(item,{});
            return m_document.besideWall(m_document.atPosition(item,*grip+m_grabOffset,m_precision),m_precision,&m_supportName);
        }
    }
    if(!hit){emit notice(tr("Point at the floor or a horizontal surface."));return {};}
    const auto &v=m_vertices[hit->triangle];
    if(v.ny<.97f || (hit->batch->object.isEmpty() && std::abs(hit->point.y())>.002f)){
        emit notice(tr("Point at the floor or a horizontal surface."));return {};
    }
    auto support=hit->batch->object;
    auto level=hit->point.y();
    // A floor rug is not a solid volume or an elevated shelf.
    for(const auto &raw:m_document.objects())if(raw.toObject()["id"]==support){
        const auto base=raw.toObject();
        if((base["kind"]=="rug" || flatTextile(base)) && base["textile"]!="tablecloth" &&
            !base["hung"].toBool() && base["y"].toDouble()<.01){support.clear();level=0;}
        break;
    }
    const auto at=QPointF(hit->point.x(),hit->point.z())+m_grabOffset;
    item=m_document.atPosition(item,at,m_precision);
    const auto result=m_document.onSurface(item,support,level,.05);
    if(result.isEmpty() || (!support.isEmpty() && !surfaceContact(result,*hit->batch))){
        emit notice(tr("The whole footprint must fit on the surface."));return {};
    }
    return report(result,support);
}
