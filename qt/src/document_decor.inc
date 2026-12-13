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
    const bool fixture=catalogLight(item) && item["behavior"].toObject()["mount"]=="wall";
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
        if(!fits(item) || objectFootprint(item).intersects(partitionWalls(shell)))continue;
        return item;
    }
    fail(error,tr("No clear span here. Choose another wall."));return {};
}
bool Document::layRug(QString *error) {
    auto item=selectedObject();if((item["kind"]!="rug" && !flatTextile(item)) || !item["hung"].toBool())return false;
    const auto depth=item["h"].toDouble();item["h"]=item["d"].toDouble();item["d"]=depth;
    const auto pose=item.take("floorPose").toObject();
    item.remove("hung");item["y"]=flatTextile(item)?0.:.004;
    if(pose.isEmpty()){
        const auto center=insideOutline(room()).boundingRect().center();
        item["x"]=center.x();item["z"]=center.y();item["angle"]=0;
    }else for(auto field:{"x","z","angle"})item.insert(field,pose.value(field).toDouble());
    return move(item) || fail(error,tr("The rug no longer fits at its original position."));
}
bool Document::addTablecloth(QString *error) {
    const auto table=selectedObject();const auto kind=table["kind"].toString();
    if(kind!="desk" && kind!="side_table" && kind!="table" && kind!="import")return false;
    auto cloth=candidate("rug",{});
    for(auto field:{"x","z","angle"})cloth.insert(field,table.value(field));
    for(auto field:{"w","d"})cloth.insert(field,table.value(field).toDouble()*.985);
    cloth["h"]=.004;cloth["name"]=tr("Tablecloth");cloth["textile"]="tablecloth";cloth["color"]="#dbccae";
    cloth=onSurface(cloth,selection());
    if(cloth.isEmpty())return fail(error,tr("A solid tabletop is required."));
    for(auto raw:objects()){
        const auto other=raw.toObject();
        if(other["textile"]=="tablecloth" && std::abs(other["y"].toDouble()-cloth["y"].toDouble())<.001
            && objectFootprint(other).intersects(objectFootprint(cloth)))return fail(error,tr("This surface is already covered."));
    }
    return place(cloth) || fail(error,tr("The tablecloth cannot be placed here."));
}
