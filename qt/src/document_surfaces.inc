// SPDX-License-Identifier: MIT
// A support is a relationship, not a second copy of a world transform.
// The x/z/angle and y fields remain sufficient for older .kriv readers.
namespace contact {
using Poses=QHash<QString,QJsonObject>;

QString parent(const QJsonObject &item) {
    return item.value("restsOn").toObject().value("id").toString();
}
QPointF centre(const QJsonObject &item) {
    return {item["x"].toDouble(),item["z"].toDouble()};
}
QPointF rotate(QPointF p,double degrees) {
    const auto angle=qDegreesToRadians(degrees),c=std::cos(angle),s=std::sin(angle);
    return {p.x()*c+p.y()*s,p.y()*c-p.x()*s};
}
QJsonObject find(const QJsonArray &items,const QString &id) {
    if(!id.isEmpty())for(const auto &raw:items)if(raw.toObject()["id"]==id)return raw.toObject();
    return {};
}
// A wall-mounted object faces local +Z. A furniture mount stores its
// contact point and outward normal in the carrier's coordinates. The
// socket may be off-centre (a bracket near the foot of a long pole).
bool onFace(const QJsonObject &item) {
    return item["restsOn"].toObject().contains("face");
}
QJsonArray profile(const QJsonObject &item) {
    return {item["kind"].toString(),item["w"].toDouble(),item["h"].toDouble(),
            item["d"].toDouble(),item["asset"].toString(),item["node"].toInt(-1)};
}
bool acceptsMount(const QJsonObject &host){
    const auto kind=host["kind"].toString();
    return host.value("solid").toBool(true) && !host["hung"].toBool() &&
           (kind=="cabinet" || kind=="shelf" || kind=="desk" || kind=="table" || kind=="bed" ||
            (kind=="import" && !catalogLight(host) && !flatTextile(host)));
}
QJsonObject facePose(QJsonObject item,const QJsonObject &host){
    const auto link=item.value("restsOn").toObject(),face=link["face"].toObject();
    if(!acceptsMount(host) || !item.value("hung").toBool() || item.contains("wallAnchor") ||
       (item.value("kind")!="picture" && !canHangImport(item)) ||
       face["carrier"]!=profile(host) || face["fixture"]!=profile(item))return {};
    for(const auto key:{"at","normal","socket"}){
        const auto p=face[key].toArray();
        if(p.size()!=2 || !p.at(0).isDouble() || !p.at(1).isDouble())return {};
    }
    const auto at=point(face["at"]),axis=point(face["normal"]),socket=point(face["socket"]);
    const auto gap=face["gap"].toDouble(-1.),level=link["level"].toDouble(-1.);
    if(std::abs(length(axis)-1.)>.0001 || !(gap>=0. && gap<=.025) || !(level>0 && level<1.) ||
       std::abs(at.x())>host["w"].toDouble()*.5+.003 || std::abs(at.y())>host["d"].toDouble()*.5+.003 ||
       std::abs(socket.x())>item.value("w").toDouble()*.5+.0001 ||
       socket.y()<0 || socket.y()>item.value("h").toDouble()+.0001)return {};
    const auto angle=host["angle"].toDouble();
    const auto n=rotate(axis,angle);
    const auto p=centre(host)+rotate(at,angle)+n*(item.value("d").toDouble()*.5+gap)-
                 QPointF(n.y(),-n.x())*socket.x();
    item["x"]=p.x();item["z"]=p.y();
    item["y"]=host["y"].toDouble()+level*host["h"].toDouble()-socket.y();
    item["angle"]=qRadiansToDegrees(std::atan2(n.x(),n.y()));
    return item;
}
bool validFace(const QJsonObject &item,const QJsonObject &host) {
    const auto resolved=facePose(item,host);
    return !resolved.isEmpty() && length(centre(resolved)-centre(item))<.0001 &&
           std::abs(item["y"].toDouble()-resolved["y"].toDouble())<.0001 &&
           std::abs(std::remainder(item["angle"].toDouble()-resolved["angle"].toDouble(),360.))<.0001;
}
bool validLinks(const QJsonArray &items) {
    QHash<QString,QString> links;
    QSet<QString> ids;
    for(const auto &raw:items){
        const auto item=raw.toObject();
        const auto id=item.value("id").toString();
        ids.insert(id);
        if(!item.contains("restsOn"))continue;
        const auto level=item["restsOn"].toObject()["level"].toDouble(-1);
        if(parent(item).isEmpty() || !std::isfinite(level) || level<=0 || level>1)return false;
        if(onFace(item) && !validFace(item,find(items,parent(item))))return false;
        links.insert(id,parent(item));
    }
    for(auto i=links.cbegin();i!=links.cend();++i) {
        QString cursor=i.value();
        for(int depth=0;!cursor.isEmpty();++depth){
            if(!ids.contains(cursor) || depth>=links.size())return false;
            cursor=links.value(cursor);
        }
    }
    return true;
}
bool related(const QJsonObject &child,const QJsonObject &support,const QJsonArray &items) {
    const auto id=support["id"].toString();
    if(id.isEmpty())return false;
    auto cursor=parent(child);
    for(int n=0;!cursor.isEmpty() && n<=items.size();++n){
        if(cursor==id)return true;
        cursor=parent(find(items,cursor));
    }
    return false;
}
bool changed(const QJsonObject &before,const QJsonObject &after) {
    for(auto key:{"x","y","z","angle","w","h","d","kind","asset","node","restsOn","wallAnchor"})
        if(before[key]!=after[key])return true;
    return false;
}
bool floorOnly(const QJsonObject &item) {
    const auto kind=item.value("kind").toString();
    return placementHint(item)=="floor" || (kind=="rug" && item.value("textile")!="tablecloth") ||
        kind=="chair" || kind=="armchair" || kind=="sofa" || kind=="bed" || kind=="table" ||
        kind=="desk" || kind=="shelf" || kind=="cabinet" || kind=="side_table" || kind=="stool";
}
// Deck extents are local to the support. Never substitute its highest point
// (e.g. the headboard) for the horizontal face picked in the viewport.
struct Deck {
    QRectF rect;
    double y=0;
    bool round=false;
};
Deck deck(const QJsonObject &support,std::optional<double> contact={}) {
    const double w=support["w"].toDouble(),d=support["d"].toDouble(),
                 h=support["h"].toDouble(),bottom=support["y"].toDouble();
    const auto kind=support["kind"].toString();
    Deck result{{-w*.5,-d*.5,w,d},bottom+h,kind=="side_table" || kind=="stool" || support["drape"]=="round"};
    if(kind=="bed"){
        // Same dimensions as the built-in bed's padded surface and back.
        const double rear=std::max(-.475*d,-.46*d+.055);
        result.rect={-.465*w,rear,.93*w,.475*d-rear};
        result.y=bottom+.34+.16*h;
    }else if(contact){
        result.y=std::abs(*contact-bottom-h)<.0002?bottom+h:*contact;
    }
    return result;
}
// A rectangular item's projections on the local support axes give an exact
// containment test even for equal sizes and arbitrarily rotated rectangles.
// The 3D picker additionally checks mesh contact for non-box surfaces.
bool fit(QJsonObject &item,const QJsonObject &support,const Deck &deck,double reach) {
    const auto angle=support["angle"].toDouble();
    const auto here=rotate(centre(item)-centre(support),-angle);
    const auto angleDelta=qDegreesToRadians(item["angle"].toDouble()-angle);
    const auto c=std::abs(std::cos(angleDelta)),s=std::abs(std::sin(angleDelta));
    const auto halfW=item["w"].toDouble()*.5,halfD=item["d"].toDouble()*.5;
    const auto extentX=halfW*c+halfD*s,extentZ=halfD*c+halfW*s;
    const auto roomX=deck.rect.width()*.5-extentX,roomZ=deck.rect.height()*.5-extentZ;
    constexpr double epsilon=1.e-6;
    if(roomX < -epsilon || roomZ < -epsilon)return false;
    const auto centreOfDeck=deck.rect.center();
    const auto delta=here-centreOfDeck;
    auto at=QPointF(std::clamp(delta.x(),-std::max(0.,roomX),std::max(0.,roomX)),
                    std::clamp(delta.y(),-std::max(0.,roomZ),std::max(0.,roomZ)));
    if(deck.round && item.value("textile")!="tablecloth"){
        const auto inEllipse=[&](QPointF p) {
            for(double sx:{-halfW,halfW})for(double sz:{-halfD,halfD}) {
                const auto corner=p+rotate({sx,sz},item["angle"].toDouble()-angle);
                if(std::hypot(2*corner.x()/deck.rect.width(),2*corner.y()/deck.rect.height())>1.+epsilon)return false;
            }
            return true;
        };
        if(!inEllipse(at)){
            if(!inEllipse({}))return false;
            double low=0,high=1;
            for(int i=0;i<16;++i){
                const auto mid=(low+high)*.5;
                if(inEllipse(at*mid))low=mid;else high=mid;
            }
            at*=low;
        }
    }
    const auto displacement=length(at-delta);
    if(displacement>reach+epsilon)return false;
    if(displacement>epsilon){
        const auto target=centre(support)+rotate(centreOfDeck+at,angle);
        item["x"]=target.x();item["z"]=target.y();
    }
    return (!isCad(support) && support["kind"]!="procedural" && !isCad(item) && item.value("kind")!="procedural") ||
        objectFootprint(item).subtracted(objectFootprint(support)).isEmpty();
}

QJsonObject resolve(QJsonObject item,const QJsonObject &support,std::optional<double> height,double reach) {
    if(support.isEmpty() || support["id"]==item.value("id") || (support["hung"].toBool() && support["kind"]!="import") ||
       (!support.value("solid").toBool(true) && support["textile"]!="tablecloth") ||
       item.value("hung").toBool() || (item.value("textile")=="tablecloth" && support["textile"]=="tablecloth"))return {};
    const auto surface=deck(support,height);
    const auto h=support["h"].toDouble();
    if(!(h>0))return {};
    const auto level=(surface.y-support["y"].toDouble())/h;
    if(level<=0 || level>1.000001 || !fit(item,support,surface,reach))return {};
    item["y"]=surface.y;
    item["restsOn"]=QJsonObject{{"id",support["id"]},{"level",std::min(1.,level)}};
    return item;
}
double heightOn(const QJsonObject &item,const QJsonObject &support) {
    if(support["kind"]=="bed")return deck(support).y;
    return support["y"].toDouble()+item["restsOn"].toObject()["level"].toDouble()*support["h"].toDouble();
}
bool fitsAnchor(const QJsonObject &item,const QJsonObject &support) {
    if(onFace(item))return validFace(item,support);
    if(support.isEmpty() || item.value("id")==support["id"] || (support["hung"].toBool() && support["kind"]!="import") ||
       (!support.value("solid").toBool(true) && support["textile"]!="tablecloth"))return false;
    const auto y=heightOn(item,support);
    auto copy=item;
    return std::abs(y-item["y"].toDouble())<.0001 && fit(copy,support,deck(support,y),0.);
}
} // namespace contact

QJsonObject Document::facePlacement(QJsonObject item,const QString &hostId,QPointF at,double height,
                                    QPointF normal,QPointF socket,double gap) const {
    if(!m_plannerPlacement || hostId.isEmpty() || hostId==item.value("id") || length(normal)<.999)return {};
    const auto list=objects();
    const auto host=contact::find(list,hostId);
    if(!contact::acceptsMount(host) || contact::related(host,item,list))return {};
    for(const auto &raw:data()["motions"].toArray()){
        const auto motion=raw.toObject();
        if(motion["type"]!="light" && (motion["id"]==hostId || motion["parentId"]==hostId ||
           motion["requires"]==hostId || (!item.value("id").toString().isEmpty() && motion["id"]==item.value("id"))))return {};
    }
    const auto angle=-host["angle"].toDouble();
    const auto local=contact::rotate(at-contact::centre(host),angle);
    const auto out=contact::rotate(unit(normal),angle);
    const auto level=(height-host["y"].toDouble())/host["h"].toDouble();
    const QJsonObject face{{"at",jsonPoint(local)},{"normal",jsonPoint(out)},{"socket",jsonPoint(socket)},
                           {"gap",gap},{"carrier",contact::profile(host)},{"fixture",contact::profile(item)}};
    item.remove("wallAnchor");item["hung"]=true;
    item["restsOn"]=QJsonObject{{"id",hostId},{"level",level},{"face",face}};
    return contact::facePose(item,host);
}
QJsonObject Document::mountGap(QJsonObject item,double metres) const {
    if(!m_plannerPlacement || !(metres>=0 && metres<=.025))return {};
    if(item.contains("wallAnchor") && item.value("hung").toBool()){
        auto wall=item.value("wallAnchor").toObject();
        const auto axis=wall["wall"].toInt(-1);
        if(wallAxis(room(),axis).isNull())return {};
        const auto normal=inwardNormal(room(),axis)*(wall["reverse"].toBool()?-1.:1.);
        const auto at=contact::centre(item)+normal*(metres-wall.value("gap").toDouble(.004));
        item["x"]=at.x();item["z"]=at.y();
        if(metres==.004)wall.remove("gap");else wall["gap"]=metres;
        item["wallAnchor"]=wall;
        return item;
    }
    if(!contact::onFace(item))return {};
    auto link=item.value("restsOn").toObject(),face=link.value("face").toObject();
    face["gap"]=metres;link["face"]=face;item["restsOn"]=link;
    return contact::facePose(item,contact::find(objects(),contact::parent(item)));
}

QJsonObject Document::onSurface(QJsonObject item,const QString &supportId,
                                std::optional<double> contactY,double edgeReach) const {
    if(item.isEmpty())return {};
    if(supportId.isEmpty()){
        item.remove("restsOn");
        item["y"]=item.value("kind")=="rug" && item.value("textile")!="tablecloth"?.004:0.;
        return item;
    }
    const auto list=objects();
    const auto support=contact::find(list,supportId);
    if(contact::related(support,item,list))return {};
    return contact::resolve(item,support,contactY,edgeReach);
}
QJsonObject Document::onHighestSurface(QJsonObject item) const {
    if(item.isEmpty() || item.value("hung").toBool() || placementHint(item)=="ceiling")return item;
    auto best=onSurface(item,{});
    if(contact::floorOnly(item))return best;
    const auto list=objects();
    for(const auto &raw:list){
        const auto support=raw.toObject();
        const auto ceiling=support["y"].toDouble()+support["h"].toDouble();
        if(ceiling<=best["y"].toDouble() || contact::related(support,item,list))continue;
        std::optional<double> level;
        if(contact::parent(item)==support["id"].toString())level=contact::heightOn(item,support);
        // Cull by the oriented bounds first; do not decode off-pointer meshes.
        auto result=contact::resolve(item,support,level,0.);
        if(result.isEmpty())continue;
        if(support["kind"]=="import"){
            const auto measured=planContact(item,support);
            if(!measured)continue;
            if(!level || std::abs(*level-*measured)>.004)
                result=contact::resolve(item,support,measured,0.);
        }
        if(!result.isEmpty() && result["y"].toDouble()>best["y"].toDouble())best=result;
    }
    return best;
}

// Build the entire preview without mutating the project. A support tree moves
// rigidly; only a change in deck height changes a child's relative elevation.
QHash<QString,QJsonObject> Document::placementGroup(QJsonObject item) const {
    return carriedPoses(std::move(item),{});
}
QHash<QString,QJsonObject> Document::carriedPoses(QJsonObject item,std::optional<double> newLevel) const {
    contact::Poses poses;
    const auto root=item.value("id").toString();
    if(root.isEmpty())return poses;
    const auto list=objects();
    const auto source=contact::find(list,root);
    if(source.isEmpty() || (!newLevel && !contact::changed(source,item)))return poses;
    const auto yaw=item["angle"].toDouble()-source["angle"].toDouble();
    QMultiHash<QString,QString> children;
    contact::Poses original;
    for(const auto &raw:list){
        const auto o=raw.toObject();
        const auto id=o["id"].toString(),parent=contact::parent(o);
        if(!parent.isEmpty())children.insert(parent,id);
        original.insert(id,o);
    }
    if(!m_plannerPlacement){
        item.remove("restsOn");
        if(item.value("wallAnchor")==source.value("wallAnchor"))item.remove("wallAnchor");
        poses.insert(root,item);
        for(const auto &key:children.values(root)){
            auto child=original.value(key);
            child.remove("restsOn");poses.insert(key,child);
        }
        return poses;
    }
    if(item.contains("restsOn") && !contact::onFace(item)){
        const auto support=original.value(contact::parent(item));
        // Direct numerical elevation edits and constrained-axis gestures
        // intentionally leave a plane. Only detach on a real lift/drop.
        if(std::abs(item["y"].toDouble()-contact::heightOn(item,support))>.0001)
            item.remove("restsOn");
    }
    poses.insert(root,item);
    QStringList queue{root};
    for(int i=0;i<queue.size();++i){
        const QString parent=queue[i];
        const auto before=original.value(parent),after=poses.value(parent);
        for(const auto &key:children.values(parent)){
            if(poses.contains(key))continue;
            auto child=original.value(key);
            if(contact::onFace(child)){
                // Preserve the validated plate. A resized or replaced
                // carrier must be re-picked rather than guessed.
                const auto mounted=contact::facePose(child,after);
                poses.insert(key,mounted.isEmpty()?child:mounted);
                queue.append(key);continue;
            }
            const auto world=contact::centre(after)+contact::rotate(contact::centre(child)-contact::centre(before),yaw);
            child["x"]=world.x();child["z"]=world.y();
            child["angle"]=child["angle"].toDouble()+yaw;
            if(child.value("textile")=="tablecloth" && child.contains("drape") &&
               (before["w"]!=after["w"] || before["d"]!=after["d"] || before["kind"]!=after["kind"]) &&
               (after["kind"]=="table" || after["kind"]=="desk" || after["kind"]=="side_table")){
                child["w"]=after["w"].toDouble()*.985;child["d"]=after["d"].toDouble()*.985;
                child["x"]=after["x"];child["z"]=after["z"];child["angle"]=after["angle"];
                child["drape"]=after["kind"]=="side_table"?"round":"straight";
            }
            if(parent==root && newLevel){
                auto link=child["restsOn"].toObject();
                link["level"]=*newLevel;
                child["restsOn"]=link;
            }
            child["y"]=contact::heightOn(child,after);
            poses.insert(key,child);queue.append(key);
        }
    }
    return poses;
}
// Use finished faces (including finishes), not centre lines. Snapping is
// translational only: a close wall must never turn a user's furniture.
QJsonObject Document::besideWall(QJsonObject item,bool precision,QString *label,
                                 std::optional<QPointF> rugGrip) const {
    if(!m_plannerPlacement || item.isEmpty() || item["y"].toDouble()>.01 ||
       item.value("hung").toBool() || item.contains("restsOn") || isCad(item))return item;
    const auto shell=room();
    const auto perimeter=outline(shell).size();
    const auto n=perimeter+shell["partitions"].toArray().size();
    if(!n)return item;
    const bool rug=rugTextile(item);
    const auto reach=precision?.006:std::clamp(preferenceNumber("snapping/furnitureStepMm",1,1000)*.0006,.012,.065);
    int first=-1;
    QPointF firstNormal;
    // Two orthogonal contacts cover a corner; do not bounce between a pair
    // of nearly parallel surfaces or cross a visible doorway.
    for(int pass=0;pass<2;++pass){
        double closest=reach;
        QPointF adjustment,chosenNormal;
        int chosen=-1;
        const auto corners=footprint(item);
        for(int wall=0;wall<n;++wall){
            if(first==wall)continue;
            const auto axis=wallAxis(shell,wall);
            if(axis.length()<.001)continue;
            const auto tangent=unit(axis.p2()-axis.p1());
            const auto middle=contact::centre(item)-axis.p1();
            const auto along=QPointF::dotProduct(middle,tangent);
            if(along<0 || along>axis.length())continue;
            auto normal=inwardNormal(shell,wall);
            if(first>=0 && std::abs(QPointF::dotProduct(firstNormal,normal))>.05)continue;
            // With a corner grip the tentative centre can already be on the
            // far side. Resolve contact from the visible grip, before grid
            // snapping or the grab offset can change the side of the wall.
            const auto side=rug && rugGrip ? *rugGrip-axis.p1() : middle;
            const bool reverse=QPointF::dotProduct(side,normal)<0;
            if(reverse && wall<perimeter)continue;
            if(reverse)normal=-normal;
            const auto depth=shell["thickness"].toDouble()*.5+walllayers::total(shell,wall,!reverse);
            double distance=1000.;
            for(auto p:corners)distance=std::min(distance,QPointF::dotProduct(p-axis.p1(),normal));
            const auto shift=depth+.001-distance;
            // A flat rug has no solid body for the furniture collision
            // solver. Keep it on this side as its leading edge meets the
            // wall; do not attract it across open floor or through doors.
            if(std::abs(shift)>closest && !(rug && shift>0.))continue;
            bool opening=false;
            for(const auto &o:roomOpenings(shell,wall)){
                if(o.data["sill"].toDouble()>=item["h"].toDouble())continue;
                if(std::abs(o.data["offset"].toDouble()-along)<o.data["width"].toDouble()*.5)opening=true;
            }
            if(opening)continue;
            closest=std::min(closest,std::abs(shift));adjustment=normal*shift;chosenNormal=normal;chosen=wall;
        }
        if(chosen<0)break;
        const auto p=contact::centre(item)+adjustment;
        item["x"]=p.x();item["z"]=p.y();
        if(label)*label=first<0?tr("Wall %1").arg(chosen+1):tr("Corner %1 / %2").arg(first+1).arg(chosen+1);
        first=chosen;firstNormal=chosenNormal;
    }
    return item;
}
