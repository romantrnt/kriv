// SPDX-License-Identifier: MIT
bool Document::attachPicture(const QByteArray &source,bool crop,QString *error) {
    auto item=selectedObject();
    if(item["kind"]!="picture")return fail(error,tr("Choose a picture frame first."));
    auto art=item["artwork"].toObject();
    if(!source.isEmpty()){
        const auto src=readArtwork(source);
        if(src.isNull())return fail(error,tr("Choose a valid PNG or JPEG up to 8 MB and 24 megapixels."));
        // Copy only pixels, never the source path, EXIF or location tags.
        QImage clean(src.size(),QImage::Format_RGB32);clean.fill(QColor("#f5f3ed"));
        {QPainter p(&clean);p.drawImage(0,0,src);}
        QByteArray png;QBuffer data(&png);data.open(QIODevice::WriteOnly);
        if(!clean.save(&data,"PNG") || png.size()>8000000)return fail(error,tr("Picture is too large."));
        art["png"]=QString::fromLatin1(png.toBase64());
    } else if(art.isEmpty())return false;
    art["crop"]=crop;item["artwork"]=art;
    auto list=objects();
    for(int i=0;i<list.size();++i)if(list.at(i).toObject()["id"]==item["id"]) {
        list[i]=item;auto next=data();next["objects"]=list;next["version"]=5;
        if(QJsonDocument(next).toJson(QJsonDocument::Indented).size()>40000000)return fail(error,tr("The document exceeds 40 MB."));
        edit(next,tr("Change picture"),selection());return true;
    }
    return false;
}
bool Document::hangSelection(int wall,bool reverse,QString *error) {
    const auto item=wallPlacement(selectedObject(),wall,reverse,error);
    return !item.isEmpty() && move(item);
}
QJsonObject Document::wallPlacement(QJsonObject item,int wall,bool reverse,QString *error,
                                    std::optional<QPointF> pointer) const {
    const auto shell=room();const auto axis=wallAxis(shell,wall);
    const auto kind=item.value("kind").toString();
    const bool rug=kind=="rug" || flatTextile(item);
    const bool fixture=canHangImport(item);
    if((!rug && !fixture && kind!="picture") || axis.isNull() || (reverse && wall<outline(shell).size()))return {};
    if(rug && !item["hung"].toBool()) {
        const auto depth=item["d"].toDouble();item["d"]=item["h"].toDouble();item["h"]=depth;
        item["floorPose"]=QJsonObject{{"x",item.value("x")},{"z",item.value("z")},{"angle",item.value("angle")}};
    }
    const auto span=wallSpan(item);
    const auto h=span.height(),w=span.width(),d=item["d"].toDouble();
    const auto roll=wallRoll(item);
    const auto height=shell["height"].toDouble();
    const auto normal=inwardNormal(shell,wall)*(reverse?-1:1);
    const auto gap=item.value("wallAnchor").toObject()["gap"].toDouble(.004);
    if(!(gap>=0. && gap<=.025))return {};
    const double clearance=shell["thickness"].toDouble()*.5+walllayers::total(shell,wall,!reverse)+d*.5+gap;
    const auto along=unit(axis.p2()-axis.p1());
    if((roll ? h>height+.000001 : (height-h)*.5<.07) || w>axis.length()){
        fail(error,tr("The item is too large for this wall."));return {};
    }
    // A valid turn can leave less than the usual 4 cm placement margin.
    // Preserve its pivot on subsequent wall edits rather than losing the pose.
    const auto margin=roll?0.:.04;
    const auto travel=std::max(0.,(height-h)*.5-margin);
    const double centreY=pointer?std::clamp(pointer->y(),height*.5-travel,height*.5+travel):height*.5;
    const double y=centreY-item["h"].toDouble()*.5;
    item["angle"]=qRadiansToDegrees(std::atan2(normal.x(),normal.y()));
    item.remove("restsOn");
    item["y"]=y;item["hung"]=true;
    // Try the centre, then slide to either side of an opening without rescaling.
    QVector<double> candidates{pointer?std::clamp(pointer->x(),w*.5,axis.length()-w*.5):axis.length()*.5};
    const auto openings=roomOpenings(shell,wall);
    if(!pointer)for(const auto &o:openings){
        const auto mid=o.data["offset"].toDouble(),sep=(o.data["width"].toDouble()+w)*.5+.06;
        candidates<<mid-sep<<mid+sep;
    }
    for(double at:candidates){
        if(at<w*.5 || at>axis.length()-w*.5)continue;
        bool blocked=false;
        // Turned decorations use their true silhouette in fits().
        if(!roll)for(const auto &o:openings) {
            const double sill=o.data["sill"].toDouble();
            if(y+h>sill-.04 && y<sill+o.data["height"].toDouble()+.04 &&
               std::abs(at-o.data["offset"].toDouble())<(o.data["width"].toDouble()+w)*.5+.04)blocked=true;
        }
        if(blocked)continue;
        const auto center=axis.p1()+along*at+normal*clearance;
        item["x"]=center.x();item["z"]=center.y();
        QJsonObject anchor{{"wall",wall},{"reverse",reverse},{"at",at}};
        if(gap!=.004)anchor["gap"]=gap;
        if(roll)anchor["roll"]=roll;
        item.remove("looseRoll");
        item["wallAnchor"]=anchor;
        if(!fits(item) || objectFootprint(item).intersects(partitionWalls(shell)))continue;
        return item;
    }
    fail(error,tr("No clear span here. Choose another wall."));return {};
}
bool Document::layRug(QString *error) {
    auto item=selectedObject();if((item["kind"]!="rug" && !flatTextile(item)) || !item["hung"].toBool())return false;
    const auto depth=item["h"].toDouble();item["h"]=item["d"].toDouble();item["d"]=depth;
    const auto pose=item.take("floorPose").toObject();
    item.remove("wallAnchor");item.remove("looseRoll");item.remove("hung");item["y"]=flatTextile(item)?0.:.004;
    if(pose.isEmpty()){
        const auto center=insideOutline(room()).boundingRect().center();
        item["x"]=center.x();item["z"]=center.y();item["angle"]=0;
    }else for(auto field:{"x","z","angle"})item.insert(field,pose.value(field).toDouble());
    return move(item) || fail(error,tr("The rug no longer fits at its original position."));
}
// Measure the broad, exposed patch of an imported tabletop or bed in its
// own coordinate system. Mesh names and catalogue language are irrelevant.
// Scan on an explicit fit or when the replacement target changes. A new
// asset is measured directly from the prepared bytes, before committing it.
namespace contact {
constexpr int sampleCount=80;
QVector<float> upperSkin(const QJsonObject &support,const QByteArray &bytes){
    const auto roots=readGlb(bytes);
    const int index=support["node"].toInt(-1);
    if(index<0 || index>=roots.size())return {};
    const auto &part=roots[index];
    const auto extent=part.maximum-part.minimum;
    if(extent.x()<.001 || extent.y()<.001 || extent.z()<.001)return {};
    const double h=support["h"].toDouble();
    constexpr int N=sampleCount;
    QVector<float> depth(N*N);
    auto project=[&](const Vertex &v){
        return QVector3D((v.x-part.minimum.x())/extent.x()*N,(v.y-part.minimum.y())/extent.y()*h,
                         (v.z-part.minimum.z())/extent.z()*N);
    };
    int budget=24'000'000;
    for(int t=0;t+2<part.mesh.size();t+=3){
        const auto a=project(part.mesh[t]),b=project(part.mesh[t+1]),c=project(part.mesh[t+2]);
        const auto ab=QPointF(b.x()-a.x(),b.z()-a.z()),ac=QPointF(c.x()-a.x(),c.z()-a.z());
        const auto det=cross(ab,ac);
        if(std::abs(det)<1.e-7)continue;
        const int minX=std::max(0,int(std::min({a.x(),b.x(),c.x()})));
        const int minZ=std::max(0,int(std::min({a.z(),b.z(),c.z()})));
        const int maxX=std::min(N-1,int(std::max({a.x(),b.x(),c.x()})));
        const int maxZ=std::min(N-1,int(std::max({a.z(),b.z(),c.z()})));
        budget-=(maxX-minX+1)*(maxZ-minZ+1);
        if(budget<0)return {};
        for(int z=minZ;z<=maxZ;++z)for(int x=minX;x<=maxX;++x){
            const auto delta=QPointF(x+.5-a.x(),z+.5-a.z());
            const auto u=cross(delta,ac)/det,v=cross(ab,delta)/det;
            if(u<-.000001 || v<-.000001 || u+v>1.000001)continue;
            const auto y=float(a.y()+u*(b.y()-a.y())+v*(c.y()-a.y()));
            depth[z*N+x]=std::max(depth[z*N+x],y);
        }
    }
    return depth;
}
std::optional<Deck> exposedDeck(const QJsonObject &support,const QJsonObject &assets,const QByteArray &source={},bool coverEdges=false) {
    if(support["kind"]!="import")return deck(support);
    if(!support.value("solid").toBool(true) || support["hung"].toBool() || support.contains("behavior"))return {};
    const auto bytes=source.isEmpty()?QByteArray::fromBase64(assets[support["asset"].toString()].toString().toLatin1()):source;
    const auto w=support["w"].toDouble(),h=support["h"].toDouble(),d=support["d"].toDouble();
    constexpr int N=sampleCount;
    const auto depth=upperSkin(support,bytes);
    if(depth.isEmpty())return {};
    // Largest contiguous flat rectangle. A high narrow back or four posts
    // cannot pull the whole textile up to their bounding box.
    int count=0;
    Deck best;
    std::array<float,N> low{},high{};
    for(int first=0;first<N;++first){
        low.fill(float(h)+1.f);high.fill(0.f);
        for(int last=first;last<N;++last){
            for(int x=0;x<N;++x){
                const auto y=depth[last*N+x];
                low[x]=std::min(low[x],y);high[x]=std::max(high[x],y);
            }
            for(int left=0;left<N;++left){
                if(low[left]<=.002f || (N-left)*(last-first+1)<=count)continue;
                float floor=low[left],peak=high[left];
                for(int right=left;right<N;++right){
                    floor=std::min(floor,low[right]);peak=std::max(peak,high[right]);
                    if(floor<=.002f || peak-floor>.004f)break;
                    const int area=(right-left+1)*(last-first+1);
                    if(area<=count)continue;
                    count=area;
                    best.rect=QRectF((double(left)/N-.5)*w,(double(first)/N-.5)*d,
                                     double(right-left+1)*w/N,double(last-first+1)*d/N);
                    best.y=support["y"].toDouble()+std::min(h,double(peak));
                }
            }
        }
    }
    if(count<N*N*.25 || best.rect.width()<.15 || best.rect.height()<.15)return {};
    // Only a cover can bridge a shallow bevel. Keep the original measured
    // rectangle for a bare load, a raised rail, or a gap in the top.
    if(coverEdges && best.y>=support["y"].toDouble()+h-.0005){
        bool oval=true,slab=true;
        int flat=0;
        for(int z=0;z<N;++z)for(int x=0;x<N;++x){
            const double gap=h-depth[z*N+x];
            const double u=std::abs((2*x+1.)/N-1.),v=std::abs((2*z+1.)/N-1.);
            const double rr=u*u+v*v;
            const bool level=depth[z*N+x]>.002f && gap<=.004;
            if(level)++flat;
            else if((u<.90 && v<.90) || std::min((1.-u)*w,(1.-v)*d)*.5>.032)slab=false;
            if((rr<.98 && !level) || (rr>1.02 && gap<std::min(.175,h*.38)))oval=false;
        }
        // An oval needs the whole inner disk and clear space for the hem.
        // A slightly skewed rectangular top has one continuous run of
        // support across every row AND every column, up to a 12 mm bevel.
        if(oval){
            best.round=true;
            best.rect=QRectF(-w*.5,-d*.5,w,d);
        }else if(slab && flat>=N*N*.88){
            for(int i=0;i<N && slab;++i)for(bool row:{false,true}){
                bool seen=false,ended=false;
                for(int j=0;j<N;++j){
                    const auto y=depth[row?i*N+j:j*N+i];
                    if(y<=.002f || h-y>.012){ended|=seen;continue;}
                    if(ended){slab=false;break;}
                    seen=true;
                }
                if(!seen)slab=false;
            }
            if(slab)best.rect=QRectF(-w*.5,-d*.5,w,d);
        }
    }
    return best;
}
}

// Plan sees the uppermost actual face at the proposed footprint, not the
// mesh's highest vertex. Reuse one bounded height field per GLB root and
// vertical scale; moving and turning do not require decoding a GLB again.
std::optional<double> Document::planContact(const QJsonObject &item,const QJsonObject &support) const {
    constexpr int N=contact::sampleCount;
    const auto asset=support["asset"].toString();
    const auto w=support["w"].toDouble(),d=support["d"].toDouble(),h=support["h"].toDouble();
    if(asset.isEmpty() || w<=0 || d<=0 || h<=0)return {};
    const auto key=asset+":"+QString::number(support["node"].toInt(-1))+":"+QString::number(h,'g',17);
    if(!m_planSurfaces.contains(key)){
        const auto bytes=QByteArray::fromBase64(data()["assets"].toObject()[asset].toString().toLatin1());
        m_planSurfaces.insert(key,new QVector<float>(contact::upperSkin(support,bytes)));
    }
    const auto *depth=m_planSurfaces.object(key);
    if(!depth || depth->isEmpty())return {};
    const auto angle=support["angle"].toDouble();
    const auto origin=contact::rotate(contact::centre(item)-contact::centre(support),-angle);
    const auto yaw=item["angle"].toDouble()-angle;
    const auto u=contact::rotate({.475*item["w"].toDouble(),0},yaw);
    const auto v=contact::rotate({0,.475*item["d"].toDouble()},yaw);
    const auto steps=[&](QPointF axis){
        return std::clamp(int(std::ceil(N*std::hypot(axis.x()/w,axis.y()/d)*1.5)),1,N);
    };
    const int nx=steps(u),nz=steps(v);
    double low=h,high=0.;
    for(int j=-nz;j<=nz;++j)for(int i=-nx;i<=nx;++i){
        const auto sample=origin+u*(double(i)/nx)+v*(double(j)/nz);
        const auto x=int((sample.x()/w+.5)*N),z=int((sample.y()/d+.5)*N);
        if(x<0 || z<0 || x>=N || z>=N)return {};
        const double y=depth->at(z*N+x);
        low=std::min(low,y);high=std::max(high,y);
        if(low<=.0001 || high-low>.004)return {};
    }
    return support["y"].toDouble()+std::min(h,high);
}

// Insert or take out a fitted layer as one undoable edit. Only direct loads
// on the same plane change parent; their descendants move vertically once.
// Free placement and unrelated shelves must never follow a fitted layer.
bool Document::changeCover(QJsonObject layer,bool adding) {
    if(!m_plannerPlacement)return adding && place(layer);
    const auto original=objects();
    if(layer.isEmpty() || (adding && original.size()>=300))return false;
    const auto host=contact::find(original,contact::parent(layer));
    if(host.isEmpty())return false;
    if(adding)layer["id"]=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto layerId=layer.value("id").toString();
    const auto from=adding?host["id"].toString():layerId;
    const auto &to=adding?layer:host;
    const auto base=layer.value("y").toDouble(),top=base+layer.value("h").toDouble();
    const auto footprint=objectFootprint(layer);
    const auto cloth=layer.value("textile")=="tablecloth";
    std::optional<contact::Deck> deck;
    QMultiHash<QString,int> contents;
    for(int i=0;i<original.size();++i){
        const auto parent=contact::parent(original.at(i).toObject());
        if(!parent.isEmpty())contents.insert(parent,i);
    }
    if(!adding){
        if(!contents.contains(from))return false;
        // A moved cover on an imported model is not proof that its entire
        // footprint still rests on the measured plane.
        deck=contact::exposedDeck(host,data()["assets"].toObject(),{},cloth);
        if(!deck || std::abs(deck->y-base)>.0041)return false;
    }
    auto items=original;
    QSet<QString> moved;
    for(const auto index:contents.values(from)){
        const auto child=original.at(index).toObject();
        if(contact::onFace(child))continue;
        if(adding && (std::abs(child["y"].toDouble()-base)>.0041 ||
                      !footprint.intersects(objectFootprint(child))))continue;
        if(child["textile"]=="tablecloth" || child["kind"]=="mattress")return false;
        auto landed=contact::resolve(child,to,adding?top:deck->y,0.);
        if(landed.isEmpty() || (!adding && !contact::fit(landed,to,*deck,0.)))return false;
        const auto lift=landed.value("y").toDouble()-child["y"].toDouble();
        QList<int> queue{index};
        for(int i=0;i<queue.size();++i){
            const auto pos=queue.at(i);
            auto item=i==0?landed:original.at(pos).toObject();
            const auto key=item.value("id").toString();
            if(moved.contains(key) || item.contains("wallAnchor"))return false;
            if(i)item["y"]=item.value("y").toDouble()+lift;
            items[pos]=item;
            moved.insert(key);
            queue.append(contents.values(key));
        }
    }
    if(adding){
        items.append(layer);
        // A cloth is normally non-solid, but adding it must not bury an
        // unrelated object underneath or pass through a wall.
        auto envelope=layer;envelope["solid"]=true;
        if(!fitsAgainst(envelope,items,nullptr))return false;
    }else{
        for(int i=0;i<items.size();++i)
            if(items.at(i).toObject()["id"]==layerId){items.removeAt(i);break;}
    }
    if(!contact::validLinks(items))return false;
    auto next=data();
    next["objects"]=items;
    // A linked mechanism cannot be moved by only one of its parts.
    const auto motions=next.value("motions").toArray();
    for(const auto &raw:motions){
        const auto m=raw.toObject();
        for(const auto key:{"id","parentId","requires"}){
            const auto id=m[key].toString();
            if(id==layerId || (m["type"]!="light" && moved.contains(id)))return false;
        }
    }
    for(const auto &raw:items){
        const auto item=raw.toObject();
        const auto id=item["id"].toString();
        if(!moved.contains(id))continue;
        const auto old=contact::find(original,id);
        if(!fitsAgainst(item,items,nullptr))return false;
        // A thin load can clear a blocker at both ends but cross it on
        // the way. Check the vertical sweep from the lower contact plane.
        const auto travel=std::abs(item["y"].toDouble()-old["y"].toDouble());
        if(travel>item["h"].toDouble()){
            auto sweep=adding?old:item;
            sweep["h"]=item["h"].toDouble()+travel;
            if(!fitsAgainst(sweep,adding?original:items,nullptr))return false;
        }
        if(!motions.isEmpty() && !carryMotions(true,next,old,item))return false;
    }
    edit(next,adding?"Place "+layer.value("name").toString():"Delete selection",adding?layerId:QString{});
    return true;
}

bool Document::addMattress(QString *error) {
    const auto bed=selectedObject();
    if(bed["kind"]!="bed" && bed["kind"]!="import")return fail(error,tr("Select a bed first."));
    const auto surface=contact::exposedDeck(bed,data()["assets"].toObject());
    if(!surface || std::min(surface->rect.width(),surface->rect.height())<.45 ||
       std::max(surface->rect.width(),surface->rect.height())<.95)
        return fail(error,tr("No clear sleeping surface was found."));
    for(const auto &raw:objects()){
        const auto other=raw.toObject();
        if(other["kind"]=="mattress" && contact::parent(other)==selection())
            return fail(error,tr("This bed already has a mattress."));
    }
    const auto at=contact::centre(bed)+contact::rotate(surface->rect.center(),bed["angle"].toDouble());
    QJsonObject pad{{"kind","mattress"},{"id",""},{"name",tr("Mattress")},{"color","#e9e3d6"},
        {"x",at.x()},{"z",at.y()},{"y",surface->y},{"angle",bed["angle"]},
        {"w",surface->rect.width()-.025},{"d",surface->rect.height()-.025},{"h",.16},
        {"solid",true},{"on",false}};
    pad=onSurface(pad,selection(),surface->y);
    return changeCover(pad,true) || fail(error,tr("The mattress does not fit here."));
}
bool Document::addTablecloth(QString *error) {
    const auto table=selectedObject();const auto kind=table["kind"].toString();
    if(kind!="desk" && kind!="side_table" && kind!="table" && kind!="import")
        return fail(error,tr("Select a table first."));
    const auto surface=contact::exposedDeck(table,data()["assets"].toObject(),{},true);
    if(!surface)return fail(error,tr("A clear, level tabletop is required."));
    const auto at=contact::centre(table)+contact::rotate(surface->rect.center(),table["angle"].toDouble());
    auto cloth=candidate("rug",at,true);
    cloth["angle"]=table["angle"];
    cloth["w"]=surface->rect.width()*.985;cloth["d"]=surface->rect.height()*.985;
    cloth["h"]=.004;cloth["name"]=tr("Tablecloth");cloth["textile"]="tablecloth";cloth["color"]="#dbccae";
    cloth["drape"]=surface->round?"round":"straight";
    cloth=onSurface(cloth,selection(),surface->y);
    if(cloth.isEmpty())return fail(error,tr("A solid tabletop is required."));
    for(auto raw:objects()){
        const auto other=raw.toObject();
        if(other["textile"]=="tablecloth" && std::abs(other["y"].toDouble()-cloth["y"].toDouble())<.001
            && objectFootprint(other).intersects(objectFootprint(cloth)))return fail(error,tr("This surface is already covered."));
    }
    return changeCover(cloth,true) || fail(error,tr("The tablecloth cannot be placed here."));
}
