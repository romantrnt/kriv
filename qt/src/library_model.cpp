// SPDX-License-Identifier: MIT
#include "library_model.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QLockFile>
#include <QQuaternion>
#include <QSaveFile>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace kriv {

std::optional<PreparedFurniture> prepareLibraryAsset(const Document &document,const LibraryAsset &asset,QString &error) {
    QFile file(asset.file);
    if (!file.open(QIODevice::ReadOnly)) { error=file.errorString(); return {}; }
    constexpr qint64 limit=20'000'000;
    if (file.size()>limit) { error="The selected GLB exceeds 20 MB."; return {}; }
    const auto bytes=file.read(limit+1);
    if (file.error()!=QFileDevice::NoError) { error=file.errorString(); return {}; }
    auto value=document.prepareFurniture(bytes,asset.root,asset.metresPerUnit,asset.name,&error);
    if (!value) return {};
    if(!asset.sha256.isEmpty() && asset.sha256!=value->item["asset"].toString()){
        error=QCoreApplication::translate("LibraryStudio","This model does not match its catalogue checksum.");return {};
    }
    value->item["catalogId"]=asset.id;
    if(!asset.behavior.isEmpty()){
        auto &object=value->item;
        object["behavior"]=asset.behavior;
        if(asset.behavior["type"]=="textile")object["catalogSize"]=QJsonArray{object.value("w"),object.value("h"),object.value("d")};
        if(catalogLight(object))object["on"]=asset.behavior["defaultOn"];
        else object["on"]=false;
        if(flatTextile(object)){
            object["solid"]=false;
            if(asset.behavior["placement"]=="wall")object["hung"]=true;
        }
    }
    if(!asset.light.isEmpty()){
        auto settings=asset.light;
        value->item["on"]=settings.take("on").toBool(true);
        if(settings.isEmpty())settings["height"]=1.08;
        value->item["attachedLight"]=settings;
    }
    return value;
}

namespace studio {
namespace {
QString tr(const char *s){return QCoreApplication::translate("LibraryStudio",s);}
QString hash(const QByteArray &bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
QVector3D pos(const Vertex &v) {return {v.x,v.y,v.z};}
QVector3D low(QVector3D a,QVector3D b){return {std::min(a.x(),b.x()),std::min(a.y(),b.y()),std::min(a.z(),b.z())};}
QVector3D high(QVector3D a,QVector3D b){return {std::max(a.x(),b.x()),std::max(a.y(),b.y()),std::max(a.z(),b.z())};}
Geometry finish(QVector<Vertex> vertices) {
    auto min=pos(vertices.constFirst()),max=min;
    for(const auto &v:std::as_const(vertices)){min=low(min,pos(v));max=high(max,pos(v));}
    return {std::move(vertices),(min+max)*.5f,max-min};
}
// The primitives are part of the native model format. Their dimensions and
// local pivot never depend on the current camera, insertion point or units.
Geometry primitive(int sides) {
    QVector<Vertex> mesh;
    const auto triangle=[&](QVector3D a,QVector3D b,QVector3D c) {
        const auto n=QVector3D::normal(a,b,c);
        for(const auto p:{a,b,c})
            mesh.append({p.x(),p.y(),p.z(),n.x(),n.y(),n.z(),.51f,.42f,.30f,5});
    };
    const auto at=[sides](int i) {
        const double t=(sides==4?.125:0.)*2*std::acos(-1.)+i*2*std::acos(-1.)/sides;
        const auto radius=sides==4?std::sqrt(.5):.5;
        return QVector3D(float(std::cos(t)*radius),-.5f,float(std::sin(t)*radius));
    };
    const QVector3D up(0,1,0);
    for(int i=0;i<sides;++i){
        const auto a=at(i),b=at(i+1);
        triangle(a,a+up,b);triangle(b,a+up,b+up);
        triangle(a,b,up*-.5f);triangle(b+up,a+up,up*.5f);
    }
    return finish(std::move(mesh));
}

struct Corner {
    float x,y,z;
    int appearance;
    bool operator==(const Corner &) const=default;
    friend size_t qHash(const Corner &p,size_t seed=0) {
        return qHashMulti(seed,p.x,p.y,p.z,p.appearance);
    }
};
// Weld identical positions across UV/normal seams, but not across surface
// boundaries. Deterministic first-triangle order is part of the v1 recipe.
// Dense scans can contain thousands of fragments: keep the largest islands
// independent and group the tiny remainder, without dropping a triangle.
QVector<int> components(const QVector<Vertex> &mesh) {
    QVector<int> group(mesh.size()/3);
    std::iota(group.begin(),group.end(),0);
    const auto root=[&group](int i){
        while(group[i]!=i){group[i]=group[group[i]];i=group[i];}
        return i;
    };
    QHash<Corner,int> joined;
    for(int i=0;i<mesh.size();++i){
        const auto &v=mesh[i];
        const Corner key{v.x,v.y,v.z,v.appearance};
        const auto it=joined.constFind(key);
        if(it==joined.cend())joined.insert(key,i/3);
        else {
            const auto a=root(i/3),b=root(*it);
            if(a!=b)group[std::max(a,b)]=std::min(a,b);
        }
    }
    QVector<int> counts(group.size(),0),ids;
    for(int i=0;i<group.size();++i)if(!counts[group[i]=root(i)]++)ids.append(group[i]);
    constexpr int keep=255;
    if(ids.size()>keep+1) {
        std::stable_sort(ids.begin(),ids.end(),[&](int a,int b){return counts[a]>counts[b];});
        ids.resize(keep);
        std::sort(ids.begin(),ids.end());
    }
    counts.fill(ids.size());
    for(int i=0;i<ids.size();++i)counts[ids[i]]=i;
    for(auto &id:group)id=counts[id];
    return group;
}

// The portable GLB writer batches triangles by material slot. Keep an
// addressed shade in its own slot so a shared finish on the stem will
// not be folded into it. Only explicit run filters need this treatment.
QVector<int> isolateDiffusers(GlbRoot &part,const QJsonObject &behavior) {
    const auto emitters=behavior["emitters"].toArray();
    const int initial=part.materials.size();
    QVector<int> assigned;
    for(int i=0;i<emitters.size();++i) {
        const auto mask=emitters.at(i).toObject()["diffuser"].toObject();
        int remaining=mask["materialOccurrence"].toInt(-1);
        if(remaining<0)continue;
        if(assigned.isEmpty())assigned.fill(-1,emitters.size());
        for(int j=0;j<part.mesh.size();) {
            const int start=j,slot=part.mesh.at(j).appearance;
            do {j+=3;} while(j<part.mesh.size() && part.mesh.at(j).appearance==slot);
            if(slot<0 || part.materials.at(slot).name!=mask["material"].toString())continue;
            if(remaining--!=0)continue;
            if(slot>=initial)assigned[i]=slot; // multiple sources can share one cap
            else {
                const auto finish=part.materials.at(slot);
                assigned[i]=part.materials.size();
                part.materials.append(finish);
                for(int k=start;k<j;++k)part.mesh[k].appearance=assigned[i];
            }
            break;
        }
    }
    return assigned;
}

// encodeGlb emits the used slots in increasing order. Hidden or repainted
// parts no longer occupy a slot; never redirect their glow to a sibling.
QJsonObject copyFixture(QJsonObject behavior,const QVector<int> &assigned,const Evaluation &result) {
    if(assigned.isEmpty())return behavior;
    QSet<int> visible;
    for(int i=0;i<result.mesh.size();i+=3)visible.insert(result.mesh.at(i).appearance);
    auto emitters=behavior["emitters"].toArray();
    for(int i=0;i<assigned.size();++i) {
        auto emitter=emitters.at(i).toObject();
        auto mask=emitter["diffuser"].toObject();
        if(!mask.contains("materialOccurrence"))continue;
        const int slot=assigned.at(i);
        if(slot<0 || !visible.contains(slot))emitter.remove("diffuser");
        else {
            int occurrence=0;
            for(int j=0;j<slot;++j)
                if(visible.contains(j) && result.materials.at(j).name==mask["material"].toString())++occurrence;
            mask["materialOccurrence"]=occurrence;emitter["diffuser"]=mask;
        }
        emitters[i]=emitter;
    }
    behavior["emitters"]=emitters;
    return behavior;
}

QJsonArray xyz(QVector3D v){return {v.x(),v.y(),v.z()};}
QJsonObject encode(const Transform &t) {
    QJsonObject o{{"offset",xyz(t.translation)},{"degrees",xyz(t.rotation)},{"scale",xyz(t.scale)}};
    if(t.finish.isValid())o.insert("finish",t.finish.name());
    return o;
}
bool decodeTransform(const QJsonObject &o,Transform &t) {
    const auto read=[](QJsonArray a,QVector3D &v,double min,double max) {
        if(a.size()!=3)return false;
        for(int i=0;i<3;i++){
            if(!a[i].isDouble())return false;
            const auto d=a[i].toDouble();
            if(!std::isfinite(d) || d<min || d>max)return false;
            v[i]=float(d);
        }
        return true;
    };
    if(o.contains("finish")){
        t.finish=QColor(o["finish"].toString());
        if(!t.finish.isValid() || t.finish.alpha()!=255)return false;
    }
    return read(o["offset"].toArray(),t.translation,-30,30) &&
           read(o["degrees"].toArray(),t.rotation,-3600,3600) &&
           read(o["scale"].toArray(),t.scale,.000001,1.e6);
}
bool writeBytes(const QString &path,const QByteArray &data,QString &error) {
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit()){
        error=file.errorString();return false;
    }
    return true;
}
}

QString Model::manifestPath() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath("models/library.json");
}

std::optional<Model> Model::decode(QByteArray bytes,int root,double unit,
                                   const QJsonObject &behavior,QString &error) {
    if(!std::isfinite(unit) || unit<.001 || unit>1000){error=tr("Invalid source scale.");return {};}
    auto roots=readGlb(bytes,&error);
    if(roots.isEmpty())return {};
    if(root<0 || root>=roots.size() || roots[root].architecture || roots[root].mesh.isEmpty()){
        error=tr("Select a furniture mesh.");return {};
    }
    auto &original=roots[root];
    Model model;
    model.source=std::move(bytes);
    model.rootIndex=root;
    model.scale=unit;
    model.behavior=behavior;
    model.sourceSize=(original.maximum-original.minimum)*float(unit);
    const auto centre=original.minimum+(original.maximum-original.minimum)*.5f;
    for(int axis=0;axis<3;++axis)
        if(!std::isfinite(model.sourceSize[axis]) || model.sourceSize[axis]>30){
            error=tr("The model exceeds 30 m.");return {};
        }
    const auto groups=components(original.mesh);
    model.diffuserSlots=isolateDiffusers(original,behavior);
    model.materials=original.materials;
    QVector<QVector<Vertex>> chunks(*std::max_element(groups.begin(),groups.end())+1);
    for(int i=0;i<original.mesh.size();++i){
        auto v=original.mesh[i];
        const auto p=(pos(v)-centre)*float(unit);
        v.x=p.x();v.y=p.y();v.z=p.z();
        chunks[groups[i/3]].append(v);
    }
    model.sources={primitive(4),primitive(32)};
    for(int i=0;i<chunks.size();++i){
        const auto appearance=chunks[i].constFirst().appearance;
        auto label=appearance>=0?model.materials.at(appearance).name.trimmed():QString();
        if(label.isEmpty() || label=="Matte surfaces")label=tr("Part");
        const auto name=QStringLiteral("%1 %2").arg(label.left(60)).arg(i+1,2,10,QChar('0'));
        model.state.pieces.append({int(model.sources.size()),name,{},true});
        model.sources.append(finish(std::move(chunks[i])));
    }
    return model;
}

bool Model::restore(const QJsonObject &native,QString &error) {
    // Validate the whole recipe, including invisible parts, before evaluating.
    // Never substitute a flattened GLB if the user asked to reopen an edit.
    auto reject=[&]{error=tr("This model's edit history is invalid.");return false;};
    const auto entries=native["pieces"].toArray();
    if(native.contains("widthGuides")){
        widthGuides=native["widthGuides"].toInt(-1);
        if(widthGuides<0 || widthGuides>maxWidthGuides)return reject();
    }
    Assembly result;
    if(entries.isEmpty() || entries.size()>maxPieces ||
       !decodeTransform(native["whole"].toObject(),result.world) ||
       !result.world.translation.isNull())return reject();
    qint64 budget=0;
    for(const auto &entry:entries){
        const auto o=entry.toObject();
        Piece p{o["source"].toInt(-1),o["name"].toString(),{},o["visible"].toBool()};
        if(p.source<0 || p.source>=sources.size() || p.name.trimmed().isEmpty() || p.name.size()>100 ||
           !o["visible"].isBool() || !decodeTransform(o["transform"].toObject(),p.transform))return reject();
        if(o.contains("keepWidth") && !o["keepWidth"].isBool())return reject();
        p.keepWidth=o["keepWidth"].toBool();
        budget+=sources.at(p.source).vertices.size();
        if(budget>1'200'000)return reject();
        result.pieces.append(p);
    }
    state=std::move(result);
    return true;
}

std::optional<Model> Model::open(const LibraryAsset &asset,const QByteArray &bytes,
                                 bool personal,QString &error) {
    if(!asset.sha256.isEmpty() && asset.sha256!=hash(bytes)){
        error=tr("This model does not match its catalogue checksum.");return {};
    }
    QJsonObject native;
    QByteArray original=bytes;
    int root=asset.root;
    double unit=asset.metresPerUnit;
    if(personal) {
        const auto dir=QFileInfo(manifestPath()).absoluteDir();
        if(QUuid(asset.id).isNull() || QUuid(asset.id).toString(QUuid::WithoutBraces)!=asset.id ||
           QFileInfo(asset.file).canonicalFilePath()!=QFileInfo(dir.filePath(asset.id+".glb")).canonicalFilePath()){
            error=tr("Unknown local model identity.");return {};
        }
        QFile recipe(dir.filePath(asset.id+".krmodel"));
        if(QFileInfo(recipe).isSymLink() || !recipe.open(QIODevice::ReadOnly) || recipe.size()>30'000'000){
            error=tr("The editable source is missing or unreadable.");return {};
        }
        native=QJsonDocument::fromJson(recipe.read(30'000'001)).object();
        if(native["schema"]!="kriv.object" || native["version"].toInt()!=1 ||
           native["id"]!=asset.id || native["resultHash"]!=hash(bytes)){
            error=tr("The editable source does not match this model.");return {};
        }
        original=QByteArray::fromBase64(native["source"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
        if(original.isEmpty() || native["sourceHash"]!=hash(original)){
            error=tr("The original mesh is damaged.");return {};
        }
        root=native["root"].toInt(-1);
        unit=native["metresPerUnit"].toDouble();
    }
    auto behavior=asset.behavior;
    if(native.contains("sourceFixture")){
        behavior=native["sourceFixture"].toObject();
        if(behavior["type"]!="light" || asset.behavior["type"]!="light" || !validBehavior(behavior)){
            error=tr("This model's edit history is invalid.");return {};
        }
    }
    auto model=decode(std::move(original),root,unit,behavior,error);
    if(!model || (personal && !model->restore(native,error)))return {};
    model->originId=personal?native["originId"].toString():asset.id;
    model->tags=asset.tags;
    model->light=asset.light;
    return model;
}

QVector3D Model::size(int row) const {
    if(row<0)return sourceSize*state.world.scale;
    const auto &piece=state.pieces.at(row);
    return geometry(piece).extent*piece.transform.scale;
}
bool Model::canAppend(int sourceId) const {
    if(state.pieces.size()>=maxPieces || sourceId<0 || sourceId>=sources.size())return false;
    qint64 n=sources[sourceId].vertices.size();
    for(const auto &piece:state.pieces)n+=geometry(piece).vertices.size();
    return n<=1'200'000;
}

bool Model::supportsWidthFit() const {
    // Stretching light housings would also require re-solving their emitters.
    return light.isEmpty() && behavior.value("type")!="light" &&
        behavior.value("type")!="textile" &&
        std::count_if(state.pieces.cbegin(),state.pieces.cend(),
                      [](const Piece &p){return p.visible;})>1;
}

bool Model::fitWidth(double metres,QString &error) {
    // Divide the width delta among evenly spaced guide planes in assembly X.
    // Two ends on the same side of each guide move together (rigid leg).
    // Only a piece spanning a guide changes size (seat, rail, door leaf).
    // No pivot, angle, texture, hidden flag or source geometry is replaced.
    const auto fail=[&](QString message){error=std::move(message);return false;};
    const int count=widthGuides;
    if(!supportsWidthFit() || count<1 || count>maxWidthGuides)
        return fail(tr("Fit width needs a model with separate parts."));
    const double scaleX=state.world.scale.x();
    if(!std::isfinite(metres) || metres<.00001 || metres>30 || !(scaleX>0))
        return fail(tr("Invalid model width."));
    struct Span { double left,right; int axis; };
    QVector<Span> spans;
    double left=std::numeric_limits<double>::infinity(),right=-left;
    for(const auto &part:std::as_const(state.pieces)){
        const auto &g=geometry(part);
        const auto &t=part.transform;
        const auto x=QQuaternion::fromEulerAngles(t.rotation).conjugated().rotatedVector({1,0,0});
        int axis=-1;
        for(int i=0;i<3;i++)
            if(std::abs(x[(i+1)%3])<1.e-6f && std::abs(x[(i+2)%3])<1.e-6f)axis=i;
        const double centre=double(g.centre.x())+t.translation.x();
        Span span{centre,centre,axis};
        if(axis>=0){
            const auto half=.5*g.extent[axis]*t.scale[axis];
            span.left-=half;span.right+=half;
        }else{
            // A rotated leg can still travel intact; use its actual projection,
            // not a rotated bounding box that might touch an unrelated guide.
            span.left=std::numeric_limits<double>::infinity();span.right=-span.left;
            for(const auto &v:g.vertices){
                const double at=centre+QVector3D::dotProduct(pos(v)-g.centre,x*t.scale);
                span.left=std::min(span.left,at);span.right=std::max(span.right,at);
            }
        }
        spans.append(span);
        if(part.visible){left=std::min(left,span.left);right=std::max(right,span.right);}
    }
    const double width=right-left,target=metres/scaleX,delta=target-width;
    if(!(width>0))return fail(tr("Invalid model width."));
    if(std::abs(delta)*scaleX<.000004)return true;
    auto next=state.pieces;
    QVector<bool> crossed(count,false);
    double newLeft=std::numeric_limits<double>::infinity(),newRight=-newLeft;
    for(int i=0;i<next.size();++i){
        auto &part=next[i];
        auto &t=part.transform;
        const auto span=spans.at(i);
        int before=0,through=0;
        for(int k=0;k<count;++k){
            const double plane=left+width*((k+.5)/count);
            const double gap=std::min(std::abs(span.left-plane),std::abs(span.right-plane));
            if(gap*scaleX<.000002)
                return fail(tr("A guide touches a part edge. Change the guide count."));
            if(plane<span.left)++before;
            else if(plane<span.right){++through;if(part.visible && !part.keepWidth)crossed[k]=true;}
        }
        const double shift=delta*((before+.5*through)/count-.5);
        const double growth=part.keepWidth?0:delta*through/count;
        const double a=span.left+shift-growth*.5,b=span.right+shift+growth*.5;
        if(part.visible){newLeft=std::min(newLeft,a);newRight=std::max(newRight,b);}
        // Preserve the interval of each end, even on a protected part. Crossing
        // a guide would make the next fit apply a different rule to this part.
        for(int k=0;k<count;++k){
            const auto plane=left-.5*delta+target*((k+.5)/count);
            if((k<before?a-plane:plane-a)*scaleX<.000002 ||
               (k<before+through?b-plane:plane-b)*scaleX<.000002)
                return fail(tr("Too narrow for these parts. Increase the width or change the guide count."));
        }
        const double moved=t.translation.x()+shift;
        if(std::abs(moved)>30)return fail(tr("Invalid model width."));
        t.translation.setX(float(moved));
        if(!through || part.keepWidth)continue;
        if(span.axis<0)
            return fail(tr("A guide crosses a rotated part. Change the guide count or use regular scaling."));
        const double length=span.right-span.left;
        const double stretch=t.scale[span.axis]*(1.+growth/length);
        if(!std::isfinite(stretch) || stretch<.00001 || stretch>1.e6)
            return fail(tr("Invalid model width."));
        t.scale[span.axis]=float(stretch);
    }
    if(crossed.contains(false))
        return fail(tr("A guide misses all resizable parts. Change the guide count."));
    if((std::abs(newLeft-left+.5*delta)+std::abs(newRight-right-.5*delta))*scaleX>.000004)
        return fail(tr("A fixed part limits this width. Turn off Keep width for that part."));
    state.pieces=std::move(next);
    return true;
}

Evaluation Model::evaluate() const {
    Evaluation result;
    result.materials=materials;
    const auto &whole=state.world;
    const auto frame=QQuaternion::fromEulerAngles(whole.rotation);
    QVector3D localMin,localMax;
    for(int i=0;i<state.pieces.size();++i){
        const auto &piece=state.pieces[i];
        if(!piece.visible)continue;
        const auto &part=geometry(piece);
        const auto &t=piece.transform;
        const auto local=QQuaternion::fromEulerAngles(t.rotation);
        const auto paint=t.finish.isValid()?t.finish:whole.finish;
        const auto linear=[](float c){
            return c<.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);
        };
        const QVector3D rgb(linear(paint.redF()),linear(paint.greenF()),linear(paint.blueF()));
        result.owners.append(QVector<int>(part.vertices.size()/3,i));
        for(auto v:part.vertices){
            const auto assembled=whole.scale*(t.translation+part.centre+
                local.rotatedVector((pos(v)-part.centre)*t.scale));
            if(result.mesh.isEmpty())localMin=localMax=assembled;
            else {localMin=low(localMin,assembled);localMax=high(localMax,assembled);}
            const auto p=frame.rotatedVector(assembled);
            // Non-uniform scale requires an inverse transpose for normals.
            const auto n=frame.rotatedVector(local.rotatedVector(QVector3D(v.nx,v.ny,v.nz)/t.scale)/whole.scale).normalized();
            v.x=p.x();v.y=p.y();v.z=p.z();v.nx=n.x();v.ny=n.y();v.nz=n.z();
            if(paint.isValid()){v.r=rgb.x();v.g=rgb.y();v.b=rgb.z();v.appearance=-1;v.material=5;}
            if(result.mesh.isEmpty())result.minimum=result.maximum=p;
            else {result.minimum=low(result.minimum,p);result.maximum=high(result.maximum,p);}
            result.mesh.append(v);
        }
    }
    result.localSize=localMax-localMin;
    result.localMinimum=localMin;
    result.frame=frame;
    return result;
}

std::optional<LibraryAsset> Model::saveCopy(const QString &requested,const QString &group,
                                          const QImage &portrait,QString &error) const {
    const auto reject=[&](QString reason)->std::optional<LibraryAsset>{error=std::move(reason);return {};};
    const auto name=requested.simplified(),category=group.simplified();
    if(name.isEmpty() || category.isEmpty() || name.size()>120 || category.size()>120)
        return reject(tr("Choose a name and category of up to 120 characters."));
    const auto result=evaluate();
    if(result.mesh.isEmpty())return reject(tr("Keep at least one visible part."));
    for(int i=0;i<3;i++)if(!std::isfinite(result.extent()[i]) || result.extent()[i]>30)
        return reject(tr("The model exceeds 30 m."));
    const auto data=furnitureGlb(name,result.mesh,result.materials);
    if(data.isEmpty() || data.size()>20'000'000)
        return reject(tr("The evaluated object exceeds the 20 MB GLB limit."));
    const auto check=readGlb(data,&error);
    if(check.size()!=1 || check.first().mesh.size()!=result.mesh.size())return reject(tr("Model validation failed."));

    const QFileInfo manifest(manifestPath());
    const auto dir=manifest.absoluteDir();
    if(!dir.mkpath(".") || manifest.isSymLink())return reject(tr("Cannot write to My models."));
    QLockFile lock(manifest.filePath()+".lock");
    if(!lock.tryLock(250))return reject(tr("My models is busy. Try again in a moment."));
    QJsonObject index{{"name","My models"},{"schema","kriv.asset-library"},{"version",1},{"assets",QJsonArray{}}};
    if(manifest.exists()){
        if(!loadAssetLibrary(manifest.filePath(),error))return {};
        QFile file(manifest.filePath());
        if(!file.open(QIODevice::ReadOnly))return reject(file.errorString());
        index=QJsonDocument::fromJson(file.read(16'000'001)).object();
    }
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto glb=id+".glb",png=id+".png",recipe=id+".krmodel";
    const auto checksum=hash(data);
    QJsonObject row{{"id",id},{"name",name},{"category",category},{"file",glb},{"root",0},
        {"metresPerUnit",1},{"sha256",checksum},{"tags",QJsonArray::fromStringList(tags)}};
    auto ownBehavior=copyFixture(behavior,diffuserSlots,result);
    // This is a separate design; other copies are not textile variants.
    if(ownBehavior.value("type")=="textile")ownBehavior["familyId"]=id;
    if(!ownBehavior.isEmpty())row.insert("behavior",ownBehavior);
    if(!light.isEmpty())row.insert("light",light);
    if(!portrait.isNull())row["preview"]=png;

    QJsonArray pieces;
    for(const auto &p:state.pieces){
        QJsonObject piece{{"source",p.source},{"name",p.name},{"visible",p.visible},
                          {"transform",encode(p.transform)}};
        if(p.keepWidth)piece.insert("keepWidth",true);
        pieces.append(piece);
    }
    QJsonObject native{{"schema","kriv.object"},{"version",1},{"id",id},{"originId",originId},
        {"source",QString::fromLatin1(source.toBase64())},{"sourceHash",hash(source)},
        {"root",rootIndex},{"metresPerUnit",scale},{"whole",encode(state.world)},
        {"pieces",pieces},{"resultHash",checksum}};
    if(!diffuserSlots.isEmpty())native.insert("sourceFixture",behavior);
    if(widthGuides>0)native.insert("widthGuides",widthGuides);
    const auto nativeBytes=QJsonDocument(native).toJson(QJsonDocument::Compact);
    if(nativeBytes.size()>30'000'000)return reject(tr("The editable model is too large."));
    auto entries=index["assets"].toArray();
    entries.append(row);index["assets"]=entries;
    const auto updated=QJsonDocument(index).toJson(QJsonDocument::Indented);
    if(updated.size()>16'000'000)return reject(tr("My models has reached its catalogue size limit."));

    QStringList staged;
    const auto rollback=qScopeGuard([&]{for(const auto &file:staged)QFile::remove(file);});
    for(const auto &file:{glb,recipe,png}) {
        const QFileInfo candidate(dir.filePath(file));
        if(candidate.exists() || candidate.isSymLink())return reject(tr("Model identity collision. Try again."));
    }
    if(!writeBytes(dir.filePath(glb),data,error))return {};
    staged.append(dir.filePath(glb));
    if(!writeBytes(dir.filePath(recipe),nativeBytes,error))return {};
    staged.append(dir.filePath(recipe));
    if(!portrait.isNull()){
        QSaveFile file(dir.filePath(png));
        if(!file.open(QIODevice::WriteOnly) || !portrait.save(&file,"PNG") || !file.commit())
            return reject(tr("Could not save the model preview."));
        staged.append(dir.filePath(png));
    }
    LibraryAsset asset{id,name,category,dir.filePath(glb),portrait.isNull()?QString{}:dir.filePath(png),
                       tags,1.,0,light,ownBehavior,checksum};
    if(!writeBytes(manifest.filePath(),updated,error))return {};
    staged.clear();
    return asset;
}
}
}
