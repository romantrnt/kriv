#include "glb.hpp"
#include "light_graph.hpp"
#include <QBuffer>
#include <QHash>
#include <QImageReader>
#include <QJsonArray>
#include <QMap>
#include <QJsonDocument>
#include <QQuaternion>
#include <QSaveFile>
#include <QtEndian>
#include <algorithm>
#include <bit>
#include <cmath>

namespace kriv {
namespace {
constexpr quint32 GlbMagic=0x46546c67, JsonMagic=0x4e4f534a, BinMagic=0x004e4942;
constexpr int MaxVertices=1'200'000;
quint32 number(QByteArrayView bytes,qsizetype offset) {
    return qFromLittleEndian<quint32>(bytes.data()+offset);
}
void word(QByteArray &bytes,quint32 value) {
    const auto data=qToLittleEndian(value);
    bytes.append(reinterpret_cast<const char *>(&data),4);
}
QVector3D vector(const QJsonValue &value,QVector3D fallback={}) {
    const auto items=value.toArray();
    if (items.size()<3) return fallback;
    return {float(items[0].toDouble()),float(items[1].toDouble()),float(items[2].toDouble())};
}
QJsonArray xyz(QVector3D value) { return {value.x(),value.y(),value.z()}; }
void expand(QVector3D &min,QVector3D &max,QVector3D p) {
    for (int dim=0;dim<3;++dim) {
        min[dim]=std::min(min[dim],p[dim]);
        max[dim]=std::max(max[dim],p[dim]);
    }
}
QVector3D position(const Vertex &v) { return {v.x,v.y,v.z}; }
bool finite(QVector3D v) { return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z()); }
bool fail(QString *error,const QString &message) { if (error) *error=message; return false; }

struct Attribute {
    QByteArrayView bytes;
    qint64 start=0,stride=0,count=0;
    int component=0,width=0,size=0;
    bool normalized=false;
    double value(int row,int axis=0) const {
        const auto p=bytes.data()+start+qint64(row)*stride+axis*size;
        switch (component) {
        case 5121: return normalized?quint8(*p)/255.0:quint8(*p);
        case 5123: { const auto n=qFromLittleEndian<quint16>(p); return normalized?n/65535.0:n; }
        case 5125: return qFromLittleEndian<quint32>(p);
        case 5126: return std::bit_cast<float>(qFromLittleEndian<quint32>(p));
        default: return 0;
        }
    }
    QVector3D vec(int row) const { return {float(value(row)),float(value(row,1)),float(value(row,2))}; }
};
struct Model {
    QByteArrayView data;
    QJsonArray accessors,views,nodes,meshes,materials,textures,images,samplers;
    QVector<SurfaceMaterial> appearances;
    QStringList warnings;
    QHash<int,SurfaceTexture> decoded;
    QHash<int,int> variants;
    int vertices=0;
    qint64 decodedPixels=0;

    Model(const QJsonObject &json,QByteArrayView binary)
        : data(binary),accessors(json.value("accessors").toArray()),views(json.value("bufferViews").toArray()),
          nodes(json.value("nodes").toArray()),meshes(json.value("meshes").toArray()),
          materials(json.value("materials").toArray()),textures(json.value("textures").toArray()),
          images(json.value("images").toArray()),samplers(json.value("samplers").toArray()) {}

    void warn(const QString &message) {
        if (!warnings.contains(message)) warnings.append(message);
    }
    SurfaceTexture texture(int index) {
        if (index<0 || index>=textures.size()) return {};
        if (const auto cached=decoded.constFind(index);cached!=decoded.cend()) return cached.value();
        const auto spec=textures[index].toObject();
        const int imageIndex=spec.value("source").toInt(-1);
        if (imageIndex<0 || imageIndex>=images.size()) return {};
        const auto image=images[imageIndex].toObject();
        SurfaceTexture result;
        result.mime=image.value("mimeType").toString();
        const int viewIndex=image.value("bufferView").toInt(-1);
        if (viewIndex>=0 && viewIndex<views.size() && !image.contains("uri")) {
            const auto view=views[viewIndex].toObject();
            const auto offset=view.value("byteOffset").toInteger();
            const auto length=view.value("byteLength").toInteger();
            if (view.value("buffer").toInt(-1)==0 && offset>=0 && offset<=data.size() &&
                length>0 && length<=data.size()-offset)
                result.bytes=QByteArray(data.data()+offset,length);
        } else {
            const auto uri=image.value("uri").toString().toLatin1();
            for (const QByteArray mime : {"image/png","image/jpeg"}) {
                const auto prefix="data:"+mime+";base64,";
                if (!uri.startsWith(prefix)) continue;
                result.mime=QString::fromLatin1(mime);
                result.bytes=QByteArray::fromBase64(uri.sliced(prefix.size()),QByteArray::AbortOnBase64DecodingErrors);
                break;
            }
        }
        if (result.bytes.isEmpty() || (result.mime!="image/png" && result.mime!="image/jpeg")) {
            decoded.insert(index,{});
            return {};
        }
        QBuffer buffer(&result.bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer,result.mime=="image/png"?"png":"jpeg");
        const auto size=reader.size();
        const auto pixels=qint64(size.width())*size.height();
        if (size.isValid() && size.width()<=4096 && size.height()<=4096 && decodedPixels+pixels<=16'777'216) {
            result.pixels=reader.read().convertToFormat(QImage::Format_RGBA8888);
            if (!result.pixels.isNull()) decodedPixels+=pixels;
        }
        if (result.pixels.isNull()) {
            decoded.insert(index,{});
            return {};
        }
        const int samplerIndex=spec.value("sampler").toInt(-1);
        const auto sampler=samplerIndex>=0 && samplerIndex<samplers.size()?samplers[samplerIndex].toObject():QJsonObject{};
        auto wrap=[](int mode) { return mode==33071 || mode==33648?mode:10497; };
        result.wrapS=wrap(sampler.value("wrapS").toInt());
        result.wrapT=wrap(sampler.value("wrapT").toInt());
        const int min=sampler.value("minFilter").toInt(9987),mag=sampler.value("magFilter").toInt(9729);
        if (min==9728 || min==9729 || (min>=9984 && min<=9987)) result.minFilter=min;
        if (mag==9728) result.magFilter=mag;
        decoded.insert(index,result);
        return result;
    }
    int appearance(int index,bool hasUv) {
        if (index<0 || index>=materials.size()) return -1;
        const int key=index*2+(hasUv?1:0);
        if (const auto cached=variants.constFind(key);cached!=variants.cend()) return cached.value();
        const auto material=materials[index].toObject();
        const auto pbr=material.value("pbrMetallicRoughness").toObject();
        SurfaceMaterial look;
        look.name=material.value("name").toString(QString("GLB material %1").arg(index+1));
        look.baseColor=vector(pbr.value("baseColorFactor"),{1,1,1});
        for (int c=0;c<3;++c) look.baseColor[c]=std::clamp(look.baseColor[c],0.f,1.f);
        look.roughness=std::clamp(pbr.value("roughnessFactor").toDouble(1),0.0,1.0);
        look.metallic=std::clamp(pbr.value("metallicFactor").toDouble(1),0.0,1.0);
        const auto color=pbr.value("baseColorTexture").toObject();
        if (!color.isEmpty()) {
            if (hasUv && color.value("texCoord").toInt()==0 && !color.value("extensions").toObject().contains("KHR_texture_transform"))
                look.texture=texture(color.value("index").toInt(-1));
            if (look.texture.pixels.isNull())
                warn("Some base-colour textures are unavailable. Their material colours will be used.");
        }
        if (material.value("alphaMode").toString("OPAQUE")!="OPAQUE")
            warn("Transparency is simplified to opaque.");
        const int slot=appearances.size();
        appearances.append(std::move(look));
        variants.insert(key,slot);
        return slot;
    }

    Attribute accessor(int index) const {
        if (index<0 || index>=accessors.size()) return {};
        const auto access=accessors[index].toObject();
        const auto viewId=access.value("bufferView").toInt(-1);
        if (access.contains("sparse") || viewId<0 || viewId>=views.size()) return {};
        const auto view=views[viewId].toObject();
        if (view.value("buffer").toInt(-1)!=0) return {};
        const auto type=access.value("type").toString();
        const int width=type=="SCALAR"?1:type=="VEC2"?2:type=="VEC3"?3:type=="VEC4"?4:0;
        const auto component=access.value("componentType").toInt();
        const int size=component==5121?1:component==5123?2:component==5125 || component==5126?4:0;
        const qint64 count=access.value("count").toInteger(), base=view.value("byteOffset").toInteger();
        const qint64 viewSize=view.value("byteLength").toInteger(), inside=access.value("byteOffset").toInteger();
        const auto stride=view.value("byteStride").toInteger(size*width);
        if (!width || !size || count<=0 || count>MaxVertices || base<0 || base>data.size() ||
            viewSize<0 || viewSize>data.size()-base || inside<0 || inside>viewSize ||
            stride<size*width || stride>252 || (count-1)*stride+size*width>viewSize-inside) return {};
        return {data,base+inside,stride,count,component,width,size,access.value("normalized").toBool()};
    }

    bool emitMesh(const QJsonObject &node,const QMatrix4x4 &transform,QVector<Vertex> &out) {
        if (!node.contains("mesh")) return true;
        const int meshIndex=node.value("mesh").toInt(-1);
        if (meshIndex<0 || meshIndex>=meshes.size()) return false;
        const auto normalMatrix=transform.normalMatrix();
        for (const auto &entry : meshes[meshIndex].toObject().value("primitives").toArray()) {
            const auto primitive=entry.toObject();
            if (primitive.value("mode").toInt(4)!=4 || primitive.contains("targets") ||
                primitive.value("extensions").toObject().contains("KHR_draco_mesh_compression")) return false;
            const auto attributes=primitive.value("attributes").toObject();
            const auto points=accessor(attributes.value("POSITION").toInt(-1));
            const auto normals=accessor(attributes.value("NORMAL").toInt(-1));
            const auto colours=accessor(attributes.value("COLOR_0").toInt(-1));
            const auto indices=accessor(primitive.value("indices").toInt(-1));
            const auto uv=accessor(attributes.value("TEXCOORD_0").toInt(-1));
            const bool hasUv=uv.width==2 && uv.count==points.count &&
                (uv.component==5126 || ((uv.component==5121 || uv.component==5123) && uv.normalized));
            const int count=primitive.contains("indices")?indices.count:points.count;
            if (points.width!=3 || points.component!=5126 || !count || count%3!=0 ||
                (primitive.contains("indices")&&(indices.width!=1 || indices.component==5126)) ||
                (attributes.contains("NORMAL")&&(normals.width!=3 || normals.count!=points.count)) ||
                (attributes.contains("COLOR_0")&&(colours.width<3 || colours.count!=points.count)) ||
                vertices>MaxVertices-count) return false;
            bool validUv=hasUv;
            for (int i=0;validUv && i<uv.count;++i)
                validUv=std::isfinite(uv.value(i,0)) && std::isfinite(uv.value(i,1));
            const int surface=appearance(primitive.value("material").toInt(-1),validUv);
            const QVector3D colour=surface>=0?QVector3D(1,1,1):QVector3D(.68f,.68f,.68f);
            for (int i=0;i<count;i+=3) {
                int at[3];
                QVector3D tri[3];
                for (int v=0;v<3;++v) {
                    const auto raw=indices.count?indices.value(i+v):i+v;
                    if (raw<0 || raw>=points.count) return false;
                    at[v]=int(raw);
                    tri[v]=transform.map(points.vec(at[v]));
                    if (!finite(tri[v])) return false;
                }
                const auto face=QVector3D::crossProduct(tri[1]-tri[0],tri[2]-tri[0]).normalized();
                for (int v=0;v<3;++v) {
                    auto n=face;
                    if (normals.count) {
                        const auto source=normals.vec(at[v]);
                        n={normalMatrix(0,0)*source.x()+normalMatrix(0,1)*source.y()+normalMatrix(0,2)*source.z(),
                           normalMatrix(1,0)*source.x()+normalMatrix(1,1)*source.y()+normalMatrix(1,2)*source.z(),
                           normalMatrix(2,0)*source.x()+normalMatrix(2,1)*source.y()+normalMatrix(2,2)*source.z()};
                        n.normalize();
                    }
                    const auto rgb=colours.count?colour*colours.vec(at[v]):colour;
                    if (!finite(n) || !finite(rgb)) return false;
                    const auto point=tri[v];
                    const auto u=validUv?float(uv.value(at[v],0)):0;
                    const auto w=validUv?float(uv.value(at[v],1)):0;
                    out.append({point.x(),point.y(),point.z(),n.x(),n.y(),n.z(),rgb.x(),rgb.y(),rgb.z(),5,u,w,surface});
                }
            }
            vertices+=count;
        }
        return true;
    }
    bool traverse(int index,QMatrix4x4 transform,QVector<Vertex> &out,int depth=0) {
        if (index<0 || index>=nodes.size() || depth>80) return false;
        const auto node=nodes[index].toObject();
        const auto matrix=node.value("matrix").toArray();
        if (matrix.size()==16) {
            QMatrix4x4 local;
            for (int col=0;col<4;++col)
                for (int row=0;row<4;++row) local(row,col)=float(matrix[col*4+row].toDouble());
            transform*=local;
        } else {
            transform.translate(vector(node.value("translation")));
            const auto rotation=node.value("rotation").toArray();
            if (rotation.size()==4)
                transform.rotate(QQuaternion(float(rotation[3].toDouble()),float(rotation[0].toDouble()),
                                             float(rotation[1].toDouble()),float(rotation[2].toDouble())));
            transform.scale(vector(node.value("scale"),{1,1,1}));
        }
        if (!emitMesh(node,transform,out)) return false;
        for (const auto &child : node.value("children").toArray())
            if (!traverse(child.toInt(-1),transform,out,depth+1)) return false;
        return true;
    }
};
}
QVector<GlbRoot> readGlb(const QByteArray &bytes,QString *error) {
    auto reject=[&](const QString &reason) { fail(error,reason); return QVector<GlbRoot>{}; };
    if (bytes.size()<28 || bytes.size()>20'000'000 || number(bytes,0)!=GlbMagic ||
        number(bytes,4)!=2 || number(bytes,8)!=bytes.size() || number(bytes,16)!=JsonMagic)
        return reject("Choose an embedded GLB 2.0 file up to 20 MB.");
    const auto jsonSize=number(bytes,12);
    if (jsonSize>bytes.size()-28 || number(bytes,24+jsonSize)!=BinMagic ||
        number(bytes,20+jsonSize)>bytes.size()-28-jsonSize)
        return reject("The GLB chunk lengths are invalid.");
    QJsonParseError parse;
    const auto model=QJsonDocument::fromJson(bytes.mid(20,jsonSize),&parse).object();
    const auto buffers=model.value("buffers").toArray();
    if (parse.error!=QJsonParseError::NoError || buffers.size()!=1 || buffers[0].toObject().contains("uri"))
        return reject("The GLB must contain one embedded buffer.");
    for (const auto &image : model.value("images").toArray()) {
        const auto uri=image.toObject().value("uri").toString();
        if (!uri.isEmpty() && !uri.startsWith("data:")) return reject("External GLB resources are unsupported.");
    }
    const auto scenes=model.value("scenes").toArray();
    const auto scene=model.value("scene").toInt();
    if (scene<0 || scene>=scenes.size()) return reject("The GLB has no active scene.");
    Model source(model,QByteArrayView(bytes).sliced(28+jsonSize,number(bytes,20+jsonSize)));
    QVector<GlbRoot> roots;
    for (const auto &root : scenes[scene].toObject().value("nodes").toArray()) {
        const int index=root.toInt(-1);
        if (index<0 || index>=source.nodes.size()) return reject("GLB scene has an invalid root.");
        const auto node=source.nodes[index].toObject();
        GlbRoot part;
        part.name=node.value("name").toString(QString("Model %1").arg(roots.size()+1));
        part.architecture=node.value("extras").toObject().value("krivRole")=="architecture";
        if (!source.traverse(index,QMatrix4x4{},part.mesh))
            return reject("GLB must contain valid static indexed or non-indexed triangles within the mesh limit.");
        if (!part.mesh.isEmpty()) {
            part.minimum=part.maximum=position(part.mesh.first());
            for (const auto &vertex : part.mesh) expand(part.minimum,part.maximum,position(vertex));
        }
        roots.append(std::move(part));
    }
    if (!source.vertices) return reject("The GLB has no triangle geometry.");
    for (auto &root : roots) {
        root.materials=source.appearances;
        root.materialNotices=source.warnings;
    }
    return roots;
}

static QByteArray encodeGlb(const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
                            const QVector<SurfaceMaterial> &surfaces,const QJsonObject *scene,
                            const QJsonArray &objects,const QMatrix4x4 &camera) {
    QJsonArray nodes, sceneNodes, meshes, materials, views, access, images, textures, samplers;
    QByteArray binary;
    materials.append(QJsonObject{{"name","Matte surfaces"},{"doubleSided",true},{"pbrMetallicRoughness",
        QJsonObject{{"baseColorFactor",QJsonArray{1,1,1,1}},{"metallicFactor",0},{"roughnessFactor",.8}}}});
    materials.append(QJsonObject{{"name","Window glass"},{"alphaMode","BLEND"},{"doubleSided",true},{"pbrMetallicRoughness",
        QJsonObject{{"baseColorFactor",QJsonArray{1,1,1,.18}},{"metallicFactor",0},{"roughnessFactor",.12}}}});
    materials.append(QJsonObject{{"name","Lamp emitter"},{"doubleSided",true},{"emissiveFactor",QJsonArray{.8,.5,.15}},
        {"pbrMetallicRoughness",QJsonObject{{"metallicFactor",0},{"roughnessFactor",.65}}}});
    QHash<int,int> exportedMaterials;
    QHash<QByteArray,int> exportedImages;
    auto materialFor=[&](int surface) {
        if (surface<3) return surface;
        if (const auto cached=exportedMaterials.constFind(surface);cached!=exportedMaterials.cend()) return cached.value();
        const auto &look=surfaces[surface-3];
        QJsonObject pbr{{"baseColorFactor",QJsonArray{look.baseColor.x(),look.baseColor.y(),look.baseColor.z(),1}},
                        {"roughnessFactor",look.roughness},{"metallicFactor",look.metallic}};
        const auto &texture=look.texture;
        if (!texture.bytes.isEmpty()) {
            int imageIndex=exportedImages.value(texture.bytes,-1);
            if (imageIndex<0) {
                const auto offset=binary.size(), imageView=views.size();
                binary.append(texture.bytes);
                views.append(QJsonObject{{"buffer",0},{"byteOffset",offset},{"byteLength",texture.bytes.size()}});
                while (binary.size()%4) binary.append(char(0));
                imageIndex=images.size();
                images.append(QJsonObject{{"bufferView",imageView},{"mimeType",texture.mime}});
                exportedImages.insert(texture.bytes,imageIndex);
            }
            const auto sampler=samplers.size(),textureIndex=textures.size();
            samplers.append(QJsonObject{{"wrapS",texture.wrapS},{"wrapT",texture.wrapT},
                                        {"minFilter",texture.minFilter},{"magFilter",texture.magFilter}});
            textures.append(QJsonObject{{"sampler",sampler},{"source",imageIndex}});
            pbr.insert("baseColorTexture",QJsonObject{{"index",textureIndex},{"texCoord",0}});
        }
        const int index=materials.size();
        materials.append(QJsonObject{{"name",look.name},{"doubleSided",true},{"pbrMetallicRoughness",pbr}});
        exportedMaterials.insert(surface,index);
        return index;
    };
    auto appendNode=[&](QJsonObject node) { sceneNodes.append(nodes.size()); nodes.append(node); };
    for (const auto &part : parts) {
        QMap<int,QVector<int>> byMaterial;
        for (int i=part.first;i<part.first+part.count;i+=3) {
            const auto &first=vertices[i];
            const auto surface=first.appearance>=0?first.appearance+3:first.material==3?1:first.material==2?2:0;
            byMaterial[surface].append(i);
        }
        QJsonArray primitives;
        for (auto i=byMaterial.cbegin();i!=byMaterial.cend();++i) {
            const int surface=i.key(),material=materialFor(surface);
            const bool uv=surface>=3 && !surfaces[surface-3].texture.bytes.isEmpty();
            const auto offset=binary.size(), view=views.size();
            const int stride=uv?44:36;
            QVector3D min,max;
            int count=0;
            for (const int start : i.value()) {
                const auto &a=vertices[start],&b=vertices[start+1],&c=vertices[start+2];
                // glTF front faces are counter-clockwise and must agree with normals.
                const auto face=QVector3D::crossProduct(position(b)-position(a),position(c)-position(a));
                const QVector3D normal(a.nx+b.nx+c.nx,a.ny+b.ny+c.ny,a.nz+b.nz+c.nz);
                const bool reversed=QVector3D::dotProduct(face,normal)<0;
                for (const auto *v : {&a,reversed?&c:&b,reversed?&b:&c}) {
                    if (!count) min=max=position(*v);
                    else expand(min,max,position(*v));
                    for (float value : {v->x,v->y,v->z,v->nx,v->ny,v->nz,v->r,v->g,v->b})
                        word(binary,std::bit_cast<quint32>(value));
                    if (uv) {
                        word(binary,std::bit_cast<quint32>(v->u));
                        word(binary,std::bit_cast<quint32>(v->v));
                    }
                    ++count;
                }
            }
            views.append(QJsonObject{{"buffer",0},{"byteOffset",offset},{"byteLength",binary.size()-offset},{"byteStride",stride},{"target",34962}});
            QJsonObject attributes;
            const char *names[]={"POSITION","NORMAL","COLOR_0","TEXCOORD_0"};
            for (int a=0;a<(uv?4:3);++a) {
                attributes.insert(names[a],access.size());
                QJsonObject field{{"bufferView",view},{"byteOffset",a*12},{"componentType",5126},{"count",count},{"type",a==3?"VEC2":"VEC3"}};
                if (a==0) { field.insert("min",xyz(min)); field.insert("max",xyz(max)); }
                access.append(field);
            }
            primitives.append(QJsonObject{{"attributes",attributes},{"material",material}});
        }
        if (primitives.isEmpty()) continue;
        QJsonObject node{{"name",part.name},{"mesh",meshes.size()}};
        if (part.architecture) node.insert("extras",QJsonObject{{"krivRole","architecture"}});
        appendNode(node);
        meshes.append(QJsonObject{{"name",part.name},{"primitives",primitives}});
    }
    QJsonObject model{{"asset",QJsonObject{{"version","2.0"},{"generator","kriv Qt"}}},{"scene",0},
        {"nodes",nodes},{"meshes",meshes},{"materials",materials},{"bufferViews",views},{"accessors",access},
        {"buffers",QJsonArray{QJsonObject{{"byteLength",binary.size()}}}}};
    if (!scene) {
        model.insert("scenes",QJsonArray{QJsonObject{{"nodes",sceneNodes}}});
    } else {
        const auto &room=*scene;
        QJsonArray transform;
        for (int i=0;i<16;++i) transform.append(double(camera.constData()[i]));
        appendNode({{"name","KRIV Camera"},{"camera",0},{"matrix",transform}});
        QJsonArray lights;
        auto light=[&](const QString &name,const QString &type,QJsonObject node,double intensity,QJsonArray color,QJsonObject extras={}) {
            node.insert("name",name);
            node.insert("extensions",QJsonObject{{"KHR_lights_punctual",QJsonObject{{"light",lights.size()}}}});
            QJsonObject properties{{"name",name},{"type",type},{"intensity",intensity},{"color",color}};
            if (!extras.isEmpty()) properties.insert("extras",extras);
            lights.append(properties);
            appendNode(node);
        };
        const auto sun=QQuaternion::rotationTo({0,0,-1},{.48f,-.82f,.43f}).normalized();
        const auto preset=room.value("lighting").toInt();
        // KHR_lights_punctual directional intensity is in lux. The graph is a
        // dimensionless gain, so carry the preset's nominal value separately.
        const auto nominalLux=preset==2?144.0:preset==1?936.0:1944.0;
        const auto key=evaluateLightGraph(room);
        light("Daylight","directional",{{"rotation",QJsonArray{sun.x(),sun.y(),sun.z(),sun.scalar()}}},
              nominalLux*key.gain,xyz(key.colour),{{"krivNominalLux",nominalLux}});
        for (const auto &entry : objects) {
            const auto item=entry.toObject();
            if (!isLuminaire(item) || !item.value("on").toBool()) continue;
            const auto beam=emitterBeam(item);
            QJsonObject node{{"translation",xyz(emitterPosition(item))}};
            if(beam.radians>0){
                const auto q=QQuaternion::rotationTo({0,0,-1},beam.axis).normalized();
                node["rotation"]=QJsonArray{q.x(),q.y(),q.z(),q.scalar()};
            }
            light(item.value("name").toString(),beam.radians>0?"spot":"point",node,
                  emitterPower(item)*130,xyz(emitterTint(item)));
            if(beam.radians>0){
                const double outer=beam.radians*.5;
                auto spot=lights.last().toObject();
                spot["spot"]=QJsonObject{{"outerConeAngle",outer},{"innerConeAngle",std::acos(.30+.70*std::cos(outer))}};
                lights.replace(lights.size()-1,spot);
            }
        }
        model.insert("nodes",nodes);
        model.insert("scenes",QJsonArray{QJsonObject{{"name","kriv room"},{"nodes",sceneNodes},{"extras",QJsonObject{{"krivRoom",room}}}}});
        model.insert("cameras",QJsonArray{QJsonObject{{"type","perspective"},{"name","KRIV Camera"},
            {"perspective",QJsonObject{{"yfov",.76794487},{"znear",.035},{"zfar",400.0}}}}});
        model.insert("extensionsUsed",QJsonArray{"KHR_lights_punctual"});
        model.insert("extensions",QJsonObject{{"KHR_lights_punctual",QJsonObject{{"lights",lights}}}});
    }
    if (!textures.isEmpty()) {
        model.insert("images",images);
        model.insert("textures",textures);
        model.insert("samplers",samplers);
    }
    auto json=QJsonDocument(model).toJson(QJsonDocument::Compact);
    while (json.size()%4) json.append(' ');
    QByteArray header;
    word(header,GlbMagic); word(header,2); word(header,28+json.size()+binary.size());
    word(header,json.size()); word(header,JsonMagic);
    json.prepend(header);
    word(json,binary.size()); word(json,BinMagic);
    json.append(binary);
    return json;
}

QByteArray furnitureGlb(const QString &name,const QVector<Vertex> &vertices,const QVector<SurfaceMaterial> &surfaces) {
    if(vertices.isEmpty() || vertices.size()%3 || vertices.size()>MaxVertices)return {};
    for(const Vertex &v:vertices)if(v.appearance>=surfaces.size() || !finite(position(v)))return {};
    return encodeGlb(vertices,{{0,int(vertices.size()),name,false}},surfaces,nullptr,{},{});
}

bool saveGlb(QString path,const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
             const QVector<SurfaceMaterial> &surfaces,const QJsonObject &room,const QJsonArray &objects,const QMatrix4x4 &camera,QString *error) {
    if (vertices.isEmpty()) return fail(error,"No room geometry to export.");
    const auto bytes=encodeGlb(vertices,parts,surfaces,&room,objects,camera);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        return fail(error,file.errorString());
    return true;
}
}
