// SPDX-License-Identifier: MIT
// Two matching placements define a pitch. Keep their world-space delta,
// not the current snap increment or a multiple of the item's nominal width.
namespace row {
bool eligible(const QJsonObject &item){
    if(item.isEmpty() || isCad(item) || item["kind"]=="procedural" || item["kind"]=="rug" ||
       item["kind"]=="mattress" || item.contains("textile") || item.contains("restsOn") ||
       !item.value("solid").toBool(true) || flatTextile(item))return false;
    if(item.value("hung").toBool())return item.contains("wallAnchor") &&
        (item["kind"]=="picture" || canHangImport(item));
    return item["kind"]!="picture" && !item.contains("wallAnchor") && std::abs(item["y"].toDouble())<.0001 &&
           placementHint(item)!="wall" && placementHint(item)!="ceiling";
}
bool mate(const QJsonObject &a,const QJsonObject &b){
    if(a["id"]==b["id"] || !eligible(b) || contact::profile(a)!=contact::profile(b) ||
       std::abs(std::remainder(wallRoll(a)-wallRoll(b),360.))>.0001 ||
       std::abs(std::remainder(a["angle"].toDouble()-b["angle"].toDouble(),360.))>.0001)return false;
    const auto x=a["wallAnchor"].toObject(),y=b["wallAnchor"].toObject();
    return x["wall"]==y["wall"] && x["reverse"].toBool()==y["reverse"].toBool() &&
           std::abs(x["gap"].toDouble(.004)-y["gap"].toDouble(.004))<.00001 &&
           std::abs(a["y"].toDouble()-b["y"].toDouble())<.025;
}
// Do not leap over a post, a thin partition or the empty space reserved
// for an opening door just because the destination itself happens to fit.
QPainterPath sweep(const QJsonObject &seed,QPointF step){
    const auto base=footprint(seed,-.00005);
    auto path=polygonPath(base);
    for(int i=0;i<4;++i){
        const auto a=base[i],b=base[(i+1)%4];
        if(std::abs(cross(b-a,step))<1.e-10)continue;
        path=path.united(polygonPath({a,b,b+step,a+step}));
    }
    return path.united(polygonPath(base).translated(step));
}
} // namespace row

FurnitureRow Document::furnitureRow() const{
    FurnitureRow plan;
    if(!plannerPlacement() || outline(room()).isEmpty())return plan;
    const auto seed=selectedObject();
    if(!row::eligible(seed))return plan;
    const auto scene=objects();
    const auto source=selection();
    QSet<QString> linked;
    for(const auto &raw:data()["motions"].toArray()){
        const auto m=raw.toObject();
        for(const auto k:{"id","parentId","requires"})linked.insert(m[k].toString());
    }
    if(linked.contains(source))return plan;
    const auto here=contact::centre(seed);
    double pitch=std::numeric_limits<double>::infinity();
    QJsonObject previous;
    bool ambiguous=false;
    for(const auto &raw:scene){
        const auto other=raw.toObject();
        if(contact::parent(other)==source)return {};
        if(linked.contains(other["id"].toString()) || !row::mate(seed,other))continue;
        const auto delta=here-contact::centre(other);
        const auto distance=length(delta);
        if(distance<.005)continue;
        if(distance<pitch-.0001){
            previous=other;pitch=distance;plan.step=delta;ambiguous=false;
        }else if(std::abs(distance-pitch)<=.0001)ambiguous=true;
    }
    if(previous.isEmpty() || ambiguous || !fits(seed) || !fits(previous))return {};
    const auto shell=room(),anchor=seed["wallAnchor"].toObject();
    const auto wall=anchor["wall"].toInt(-1);
    const auto along=anchor["at"].toDouble()-previous["wallAnchor"].toObject()["at"].toDouble();
    if(wall>=0 && std::abs(std::abs(along)-pitch)>.0001)return {};
    const auto extent=wallSpan(seed);
    const auto base=wallBase(seed,extent.height()),top=base+extent.height();
    const auto floor=finishedFloorFootprint(shell);
    const auto sweep=row::sweep(seed,plan.step);
    QPainterPath swing;
    QVector<QPair<double,double>> openings;
    for(const auto &o:roomOpenings(shell)){
        const auto sill=o.data["sill"].toDouble();
        if(base>=sill+o.data["height"].toDouble()+.04 || top<=sill-.04)continue;
        if(wall==o.ref.wall){
            const auto mid=o.data["offset"].toDouble(),r=.5*(o.data["width"].toDouble()+extent.width())+.04;
            openings.append({mid-r,mid+r});
        }
        if(!o.ref.window){
            QPointF hinge;
            const auto closed=doorTip(shell,o,0.,&hinge);
            QPolygonF fan{hinge,closed};
            for(int angle=3;angle<=90;angle+=3)fan.append(doorTip(shell,o,angle));
            swing=swing.united(polygonPath(fan));
        }
    }
    QVector<QPair<QPainterPath,QString>> obstacles;
    for(const auto &raw:scene){
        const auto other=raw.toObject();
        if(other["id"]==source || other["id"]==previous["id"] || !other.value("solid").toBool(true))continue;
        const auto h=wallSpan(other).height(),y=wallBase(other,h);
        if(base>=y+h-.0001 || top<=y+.0001)continue;
        obstacles.append({objectFootprint(other),other["name"].toString()});
    }
    // The selected pair must itself belong to one uninterrupted run.
    // Stop before the first conflict, never skip a position in the row.
    for(int i=0;i<=12;i++){
        const auto span=sweep.translated(plan.step*(i-1));
        const auto at=anchor["at"].toDouble()+along*i;
        if(!floor.contains(span))plan.limit=tr("Wall or room edge");
        if(plan.limit.isEmpty() && swing.intersects(span))plan.limit=tr("Door swing");
        for(const auto &gap:openings)
            if(std::min(at,at-along)<gap.second && std::max(at,at-along)>gap.first)plan.limit=tr("Wall opening");
        if(plan.limit.isEmpty())for(const auto &obstacle:obstacles){
            if(obstacle.first.intersects(span)){
                plan.limit=tr("Blocked by %1").arg(obstacle.second);
                break;
            }
        }
        if(!plan.limit.isEmpty())break;
        if(i==0){plan.seed=seed;continue;}
        if(scene.size()+i>300){plan.limit=tr("Object limit");break;}
        auto next=seed;
        next["id"]=QString{};
        const auto centre=here+plan.step*i;
        if(wall>=0){
            next=wallPlacement(next,wall,anchor["reverse"].toBool(),&plan.limit,QPointF(at,(base+top)*.5));
            if(next.isEmpty() || length(contact::centre(next)-centre)>.00001){
                plan.limit=tr("Wall or room edge");break;
            }
        }else next=atPosition(next,centre,true);
        if(!fits(next,&plan.limit))break;
        plan.copies.append(next);
    }
    return plan;
}

bool Document::placeRow(const FurnitureRow &preview,int count,QString *reason){
    if(count<1 || count>preview.copies.size() || preview.seed!=selectedObject() || !plannerPlacement())
        return fail(reason,tr("The row has changed. Preview it again."));
    const auto checked=furnitureRow();
    if(checked.copies.size()<count || checked.copies.first(count)!=preview.copies.first(count))
        return fail(reason,tr("The row has changed. Preview it again."));
    auto scene=objects();
    QString last;
    for(int i=0;i<count;++i){
        auto item=checked.copies.at(i);
        last=QUuid::createUuid().toString(QUuid::WithoutBraces);
        item["id"]=last;
        if(!fitsAgainst(item,scene,reason))return false;
        scene.append(item);
    }
    auto next=data();next["objects"]=scene;
    if(QJsonDocument(next).toJson(QJsonDocument::Indented).size()>40'000'000)
        return fail(reason,tr("The document exceeds 40 MB."));
    edit(next,tr("Continue row"),last);
    return true;
}
