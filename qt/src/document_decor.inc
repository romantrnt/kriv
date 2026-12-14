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
    const auto h=item["h"].toDouble(),w=item["w"].toDouble(),d=item["d"].toDouble();
    const auto height=shell["height"].toDouble();
    const auto normal=inwardNormal(shell,wall)*(reverse?-1:1);
    const double clearance=shell["thickness"].toDouble()*.5+walllayers::total(shell,wall,!reverse)+d*.5+.004;
    const auto along=unit(axis.p2()-axis.p1());
    if((height-h)*.5<.07 || w>axis.length()){
        fail(error,tr("The item is too large for this wall."));return {};
    }
    const double y=pointer?std::clamp(pointer->y()-h*.5,.04,height-h-.04):(height-h)*.5;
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
        for(const auto &o:openings) {
            const double sill=o.data["sill"].toDouble();
            if(y+h>sill-.04 && y<sill+o.data["height"].toDouble()+.04 &&
               std::abs(at-o.data["offset"].toDouble())<(o.data["width"].toDouble()+w)*.5+.04)blocked=true;
        }
        if(blocked)continue;
        const auto center=axis.p1()+along*at+normal*clearance;
        item["x"]=center.x();item["z"]=center.y();
        item["wallAnchor"]=QJsonObject{{"wall",wall},{"reverse",reverse},{"at",at}};
        if(!fits(item) || objectFootprint(item).intersects(partitionWalls(shell)))continue;
        return item;
    }
    fail(error,tr("No clear span here. Choose another wall."));return {};
}
bool Document::layRug(QString *error) {
    auto item=selectedObject();if((item["kind"]!="rug" && !flatTextile(item)) || !item["hung"].toBool())return false;
    const auto depth=item["h"].toDouble();item["h"]=item["d"].toDouble();item["d"]=depth;
    const auto pose=item.take("floorPose").toObject();
    item.remove("wallAnchor");item.remove("hung");item["y"]=flatTextile(item)?0.:.004;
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
std::optional<Deck> exposedDeck(const QJsonObject &support,const QJsonObject &assets,const QByteArray &source={},bool coverEdges=false) {
    if(support["kind"]!="import")return deck(support);
    if(!support.value("solid").toBool(true) || support["hung"].toBool() || support.contains("behavior"))return {};
    const auto bytes=source.isEmpty()?QByteArray::fromBase64(assets[support["asset"].toString()].toString().toLatin1()):source;
    const auto roots=readGlb(bytes);
    const int index=support["node"].toInt(-1);
    if(index<0 || index>=roots.size())return {};
    const auto &part=roots[index];
    const auto extent=part.maximum-part.minimum;
    if(extent.x()<.001 || extent.y()<.001 || extent.z()<.001)return {};
    const auto w=support["w"].toDouble(),h=support["h"].toDouble(),d=support["d"].toDouble();
    constexpr int N=80;
    std::array<float,N*N> depth{};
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
    // A cloth can cross a narrow bevel before it falls over the rim. Only
    // expand when the entire inner grid is planar and the rim is present;
    // a headboard, a central hole or a raised rail must still fail the fit.
    if(coverEdges && best.y>=support["y"].toDouble()+h-.0005 && count>=(N-2)*(N-2)){
        bool rim=true;
        for(int z=0;z<N && rim;++z)for(int x=0;x<N;++x){
            const bool end=x==0 || x==N-1,side=z==0 || z==N-1;
            if(end && side)continue; // rounded corner
            const auto y=depth[z*N+x];
            if(y<=.002f || h-y>((end || side) ? .012 : .004)){rim=false;break;}
        }
        if(rim)best.rect=QRectF(-w*.5,-d*.5,w,d);
    }
    return best;
}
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
    return (canPlace(pad,error) && place(pad)) || fail(error,tr("The mattress does not fit here."));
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
    return place(cloth) || fail(error,tr("The tablecloth cannot be placed here."));
}
