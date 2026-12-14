#include "cycles_scene.hpp"
#include "light_graph.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QMap>
#include <QJsonArray>
#include <QQuaternion>
#include <QSaveFile>
#include <QXmlStreamWriter>
#if defined(Q_OS_UNIX)
#include <sys/stat.h>
#endif
#include <algorithm>
#include <cmath>
#include <tuple>

namespace kriv {
namespace {
bool fail(QString *error,const QString &message) { if (error) *error=message; return false; }
QString number(double n) { return QString::number(n,'g',9); }
QString xyz(QVector3D v) { return number(v.x())+' '+number(v.y())+' '+number(v.z()); }
QVector3D position(const Vertex &v) { return {v.x,v.y,v.z}; }
QVector3D normal(const Vertex &v) { return {v.nx,v.ny,v.nz}; }
QVector3D colour(const Vertex &v) { return {v.r,v.g,v.b}; }
bool finite(QVector3D v) { return std::isfinite(v.x()) && std::isfinite(v.y()) && std::isfinite(v.z()); }
QString matrix(const QMatrix4x4 &m) {
    QStringList values;
    for (int i=0;i<16;++i) values.append(number(m.constData()[i]));
    return values.join(' ');
}
void element(QXmlStreamWriter &xml,const QString &tag,std::initializer_list<std::pair<QString,QString>> attrs) {
    xml.writeEmptyElement(tag);
    for (const auto &[key,value] : attrs) xml.writeAttribute(key,value);
}
void connect(QXmlStreamWriter &xml,const QString &from,const QString &to) {
    element(xml,"connect",{{"from",from},{"to",to}});
}
using Key=std::tuple<int,int,float,float,float>;
struct Group { QVector<int> triangles; QVector3D tint; int appearance=-1,kind=0; };
}

bool saveCycles(const QString &path,const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
                const QVector<SurfaceMaterial> &surfaces,const QJsonObject &room,
                const QJsonArray &objects,const QMatrix4x4 &camera,const QSize &size,QString *error,const PhotoCamera &photo,bool enclosed) {
    const bool interior=room.value("renderStyle").toString()=="interior";
    if (size.width()<32 || size.height()<32 || size.width()>8192 || size.height()>8192)
        return fail(error,"Choose an image size between 32 and 8192 pixels per side.");
    if (vertices.isEmpty() || vertices.size()>3'000'000 || vertices.size()%3)
        return fail(error,"The scene has no renderable triangles or exceeds the final renderer's 3 million vertex limit.");
    for (int i=0;i<16;++i)
        if (!std::isfinite(camera.constData()[i])) return fail(error,"The render camera is invalid.");
    if (!std::isfinite(camera.determinant()) || std::abs(camera.determinant())<1e-12)
        return fail(error,"The render camera is invalid.");
    QMap<Key,Group> groups;
    for (const auto &part : parts) {
        if (part.first<0 || part.count<0 || part.first%3 || part.count%3 ||
            part.first>vertices.size() || part.count>vertices.size()-part.first)
            return fail(error,"The scene contains an invalid triangle range.");
        // The same cutaway walls are hidden by the existing Blender render helper.
        if (part.name.startsWith("Cutaway_")) continue;
        for (int i=part.first;i<part.first+part.count;i+=3) {
            const auto &a=vertices[i];
            if (a.appearance < -1 || a.appearance>=surfaces.size())
                return fail(error,"The scene contains an invalid material reference.");
            for (int j=0;j<3;++j) {
                const auto &v=vertices[i+j];
                if (!finite(position(v)) || !finite(normal(v)) || !finite(colour(v)) ||
                    !std::isfinite(v.u) || !std::isfinite(v.v))
                    return fail(error,"The scene contains non-finite geometry or material values.");
                // XML cannot carry arbitrary vertex attributes. Fail explicitly rather than lose a gradient.
                if ((colour(v)-colour(a)).lengthSquared()>1e-8 || v.appearance!=a.appearance || v.material!=a.material)
                    return fail(error,"Final rendering does not yet support colour or material gradients within a triangle.");
            }
            if (!std::isfinite(a.material)) return fail(error,"The scene contains an invalid surface type.");
            const int kind=a.material==2?2:a.material==3?3:interior && (a.material==7 || a.material==4)?7:0;
            const Key key{a.appearance,kind,a.r,a.g,a.b};
            auto &group=groups[key];
            group.appearance=a.appearance; group.kind=kind; group.tint=colour(a);
            group.triangles.append(i);
        }
    }
    if (groups.isEmpty()) return fail(error,"All scene geometry is hidden from the render camera.");
    QSaveFile output(path);
    // Keep the cause before QSaveFile cleans up the staging file. In
    // particular a writer error need not set QFileDevice::error() at all.
    auto detail=[&](qint64 position) {
        const auto code=output.error();
        const auto cause=output.errorString().replace(QFileInfo(path).absolutePath(),"<render>");
        QString message=QString("I/O %1, offset %2").arg(int(code)).arg(position);
        if(code==QFileDevice::WriteError)message+=" (write failed)";
        if(code==QFileDevice::ResourceError)message+=" (resource limit)";
#if defined(Q_OS_UNIX)
        // pos() includes Qt's pending buffer. The length of the anonymous
        // staging file shows how many bytes actually made it to the disk.
        struct stat info{};
        if(output.isOpen() && ::fstat(output.handle(),&info)==0)
            message+=QString(", %1 bytes stored").arg(qint64(info.st_size));
#endif
        return message+": "+cause;
    };
    const auto storageTip=[]{
        return QStringLiteral("\n")+QCoreApplication::translate("RenderErrors",
            "Check space, quota and permissions, or change Advanced → Temporary folder.");
    };
    auto ioError=[&](const char *stage,qint64 position) {
        return fail(error,QString("Render scene %1 failed: %2").arg(stage).arg(detail(position))+storageTip());
    };
    if (!output.open(QIODevice::WriteOnly)) return ioError("open",0);
    QXmlStreamWriter xml(&output);
#if QT_VERSION >= QT_VERSION_CHECK(6,10,0)
    xml.setStopWritingOnError(true);
#endif
    auto written=[&](const char *stage,int material=0) {
        if(!xml.hasError())return true;
        QString why;
#if QT_VERSION >= QT_VERSION_CHECK(6,10,0)
        why=xml.errorString();
#endif
        const auto at=output.pos();
        bool storageFailure=output.error()!=QFileDevice::NoError;
#if QT_VERSION >= QT_VERSION_CHECK(6,10,0)
        storageFailure=storageFailure || xml.error()==QXmlStreamWriter::Error::IO;
#endif
        if(storageFailure)why+=" "+detail(at)+storageTip();
        else why+=QString(" Offset %1.").arg(at);
        // Counts and stage names only: no object names or texture contents.
        const auto message=QString("Render XML %1 failed at group %2/%3 (%4 vertices). %5")
            .arg(stage).arg(material).arg(groups.size()).arg(vertices.size()).arg(why.trimmed());
        output.cancelWriting();
        return fail(error,message.trimmed());
    };
    xml.setAutoFormatting(true); xml.writeStartDocument(); xml.writeStartElement("cycles");
    if(interior)element(xml,"integrator",{{"max_bounce","8"},{"diffuse_bounce","4"},{"glossy_bounce","4"},{"transmission_bounce","8"},{"caustics_reflective","false"},{"caustics_refractive","false"}});
    else element(xml,"integrator",{{"max_bounce","8"},{"diffuse_bounce","4"},{"glossy_bounce","4"},{"transmission_bounce","8"}});
    auto cyclesCamera=camera;
    cyclesCamera.scale(1,1,-1); // Cycles camera looks +Z; the Qt/glTF camera looks -Z.
    xml.writeStartElement("transform"); xml.writeAttribute("matrix",matrix(cyclesCamera));
    if(!std::isfinite(photo.fieldOfView) || photo.fieldOfView<15 || photo.fieldOfView>100 || !std::isfinite(photo.focusDistance) || photo.focusDistance<.05 || photo.focusDistance>1000 || !std::isfinite(photo.fStop) || (photo.fStop!=0 && (photo.fStop<.7 || photo.fStop>32)))return fail(error,"Invalid photo camera settings.");
    const double aspect=double(size.width())/size.height();
    const double fov=2*std::atan(std::tan(photo.fieldOfView*std::acos(-1.)/360)*std::min(1.0,aspect));
    if(photo.orthographic && (!std::isfinite(photo.orthoHeight)||photo.orthoHeight<=0))return fail(error,"Invalid orthographic camera scale.");
    if(photo.orthographic)element(xml,"camera",{{"width",QString::number(size.width())},{"height",QString::number(size.height())},
        {"type","orthographic"},{"nearclip","0.035"},{"farclip","400"},
        {"viewplane.left",number(-photo.orthoHeight*aspect*.5)},{"viewplane.right",number(photo.orthoHeight*aspect*.5)},
        {"viewplane.bottom",number(-photo.orthoHeight*.5)},{"viewplane.top",number(photo.orthoHeight*.5)}});
    else element(xml,"camera",{{"width",QString::number(size.width())},{"height",QString::number(size.height())},
        {"type","perspective"},{"fov",number(fov)},{"nearclip","0.035"},{"farclip","400"},
        {"focaldistance",number(photo.focusDistance)},
        {"aperturesize",number(photo.fStop>0?.006/(std::tan(photo.fieldOfView*std::acos(-1.)/360)*photo.fStop):0)}});
    xml.writeEndElement();
    const int preset=room.value("lighting").toInt();
    const auto environment=sceneLightPreset(preset,interior);
    xml.writeStartElement("background");
    element(xml,"background",{{"name","world"},{"color",xyz(environment.worldColour)},
        {"strength",number(environment.worldStrength*(interior?room["windowLook"].toObject()["sky"].toDouble(1):1))}});
    if(interior) {
    // A camera backdrop does not supply or remove illumination from the room.
    element(xml,"background",{{"name","backdrop"},{"color",xyz(environment.backdrop)},{"strength","1"}});
    element(xml,"light_path",{{"name","rays"}});
    element(xml,"mix_closure",{{"name","world_display"}});
    connect(xml,"world background","world_display closure1");
    connect(xml,"backdrop background","world_display closure2");
    connect(xml,"rays is_camera_ray","world_display fac");
    connect(xml,"world_display closure","output surface");
    } else connect(xml,"world background","output surface");
    xml.writeEndElement();
    if(!written("header"))return false;
    int material=0;
    for (auto it=groups.cbegin();it!=groups.cend();++it,++material) {
        const auto &group=it.value();
        const SurfaceMaterial *look=group.appearance>=0?&surfaces[group.appearance]:nullptr;
        QVector3D base=group.tint*(look?look->baseColor:QVector3D(1,1,1));
        if (!finite(base) || (look && (!std::isfinite(look->roughness) || !std::isfinite(look->metallic))))
            return fail(error,"The scene contains a non-finite material.");
        for (int c=0;c<3;++c) base[c]=std::clamp(base[c],0.f,1.f);
        const bool textured=look && !look->texture.bytes.isEmpty();
        xml.writeStartElement("shader"); xml.writeAttribute("name",QString("material_%1").arg(material));
        if (group.kind==2 && !look && !interior) {
            element(xml,"emission",{{"name","emitter"},{"color",xyz(base)},{"strength","2"}});
            connect(xml,"emitter emission","output surface");
        } else {
            if (textured) {
                const auto &texture=look->texture;
                if (texture.pixels.isNull() || (texture.mime!="image/png" && texture.mime!="image/jpeg"))
                    return fail(error,"A render texture cannot be decoded.");
                if (texture.wrapS!=texture.wrapT)
                    return fail(error,"Final rendering currently requires the same texture wrapping in U and V.");
                const auto filename=QString::fromLatin1(QCryptographicHash::hash(texture.bytes,QCryptographicHash::Sha256).toHex())+".png";
                QSaveFile image(QFileInfo(path).dir().filePath(filename));
                if (!image.open(QIODevice::WriteOnly))
                    return fail(error,"Could not prepare a local render texture: "+image.errorString().replace(QFileInfo(path).absolutePath(),"<render>")+storageTip());
                const bool written=texture.mime=="image/png"?image.write(texture.bytes)==texture.bytes.size():
                    texture.pixels.save(&image,"PNG");
                if (!written || !image.commit())
                    return fail(error,"Could not prepare a local render texture: "+image.errorString().replace(QFileInfo(path).absolutePath(),"<render>")+storageTip());
                const auto extension=texture.wrapS==33071?"clamp":texture.wrapS==33648?"mirror":"periodic";
                element(xml,"image_texture",{{"name","texture"},{"filename",filename},{"colorspace","__builtin_srgb"},
                    {"extension",extension},{"interpolation",texture.magFilter==9728?"closest":"linear"}});
                element(xml,"mix",{{"name","tint"},{"mix_type","multiply"},{"fac","1"},{"color2",xyz(base)}});
            }
            const bool shade=interior && group.kind==2 && !look;
            const bool weave=interior && !textured && (shade || (group.kind==7 && (!look || (look->roughness>.5f && look->metallic<.1f))));
            if(weave) {
                element(xml,"texture_coordinate",{{"name","coordinates"}});
                element(xml,"noise_texture",{{"name","weave"},{"scale","250"},{"detail","1"},{"roughness","0.5"}});
                element(xml,"mix",{{"name","weave_colour"},{"mix_type","mix"},{"color1",xyz(base*.90f)},{"color2",xyz(base*1.02f)}});
                element(xml,"bump",{{"name","weave_normal"},{"strength","0.20"},{"distance","0.0004"}});
                connect(xml,"coordinates uv","weave vector");connect(xml,"weave fac","weave_colour fac");connect(xml,"weave fac","weave_normal height");
            }
            element(xml,"principled_bsdf",{{"name","surface"},{"base_color",xyz(base)},
                {"roughness",number(look?std::clamp(look->roughness,0.f,1.f):group.kind==3?.08:.8)},
                {"metallic",number(look?std::clamp(look->metallic,0.f,1.f):0)},
                {"transmission_weight",group.kind==3 && !look?"1":"0"},{"ior","1.45"},
                {"emission_color",shade?xyz(base):"0 0 0"},{"emission_strength",shade?number(.4*room.value("windowLook").toObject().value("lamps").toDouble(1)):"0"}});
            if(weave){connect(xml,"weave_colour color","surface base_color");connect(xml,"weave_normal normal","surface normal");if(shade)connect(xml,"weave_colour color","surface emission_color");}
            if (textured) { connect(xml,"texture color","tint color1"); connect(xml,"tint color","surface base_color"); }
            if(interior && group.kind==3 && !look) {
                // Keep the real window BSDF for the eye and reflections. With
                // caustics disabled a refractive pane otherwise blocks direct
                // sun samples even though the camera sees the sky through it.
                element(xml,"light_path",{{"name","pane_ray"}});
                element(xml,"transparent_bsdf",{{"name","clear"},{"color","0.91 0.94 0.97"}});
                element(xml,"mix_closure",{{"name","glazing"}});
                connect(xml,"surface BSDF","glazing closure1");
                connect(xml,"clear BSDF","glazing closure2");
                connect(xml,"pane_ray is_shadow_ray","glazing fac");
                connect(xml,"glazing closure","output surface");
            } else connect(xml,"surface BSDF","output surface");
        }
        xml.writeEndElement();
        if(!written("shader",material+1))return false;
        QString points,normals,uv,counts,indices;
        int index=0;
        for (const int start : group.triangles) {
            const auto &a=vertices[start],&b=vertices[start+1],&c=vertices[start+2];
            const auto face=QVector3D::crossProduct(position(b)-position(a),position(c)-position(a));
            const bool reverse=QVector3D::dotProduct(face,normal(a)+normal(b)+normal(c))<0;
            for (const auto *v : {&a,reverse?&c:&b,reverse?&b:&c}) {
                points+=xyz(position(*v))+' ';
                normals+=xyz(normal(*v).lengthSquared()>1e-12?normal(*v).normalized():face.normalized())+' ';
                // Qt's UV0 origin is the image's top row; Cycles loads images bottom-up.
                uv+=number(v->u)+' '+number(1-v->v)+' ';
                indices+=QString::number(index++)+' ';
            }
            counts+="3 ";
        }
        xml.writeStartElement("state"); xml.writeAttribute("shader",QString("material_%1").arg(material));
        xml.writeAttribute("interpolation","smooth");
        element(xml,"mesh",{{"P",points},{"N",normals},{"nverts",counts},{"verts",indices},{"UV",uv}});
        xml.writeEndElement();
        if(!written("mesh",material+1))return false;
    }
    xml.writeStartElement("shader"); xml.writeAttribute("name","light_emission");
    element(xml,"emission",{{"name","emission"},{"color","1 1 1"},{"strength","1"}});
    connect(xml,"emission emission","output surface"); xml.writeEndElement();
    xml.writeStartElement("state"); xml.writeAttribute("shader","light_emission");
    const auto key=evaluateLightGraph(room);
    const auto look=interior?room["windowLook"].toObject():QJsonObject{};
    const double lux=environment.sunLux*(look.isEmpty()?1.:.72*look["sun"].toDouble(1.));
    QMatrix4x4 sun;
    sun.rotate(QQuaternion::rotationTo({0,0,-1},-sunVector(look)));
    xml.writeStartElement("transform"); xml.writeAttribute("matrix",matrix(sun));
    element(xml,"light",{{"light_type","sun"},{"strength",xyz(key.colour*float(lux*key.gain/683))},
        {"angle",number(look.isEmpty()?environment.sunAngle:look["softness"].toDouble(10.31324)*std::acos(-1.)/180.)},{"use_mis","true"}});
    xml.writeEndElement();
    // Direct daylight into the room. A spherical light in front of glass
    // makes a conspicuous bright disk in every pane's reflection.
    QVector<WindowOpening> openings;
    const auto emitters=windowEmitters(room,&openings);
    for(qsizetype i=0;i<emitters.size();++i) {
        const auto &window=emitters[i];
        const auto &opening=openings[i];
        QMatrix4x4 pane;
        pane.translate(window.toVector3D());
        pane.rotate(QQuaternion::rotationTo({0,0,-1},opening.inward));
        xml.writeStartElement("transform");xml.writeAttribute("matrix",matrix(pane));
        // The cutaway already receives the whole sky. For enclosed photos
        // integrate more of the diffuse sky at each opening, preserving its
        // area, direction, falloff and the user's window power. No fill
        // lights are created in rooms without windows.
        const auto tint=preset==2?QVector3D(.32f,.53f,1.f):
                        preset==1?QVector3D(.86f,.94f,1.f):QVector3D(.89f,.95f,1.f);
        const float gain=enclosed?(preset==1?8.4f:6.9f):1.16f;
        element(xml,"light",{{"light_type","area"},{"strength",xyz(tint*window.w()*gain)},
            {"sizeu",number(.94*opening.width)},{"sizev",number(.94*opening.height)},
            {"normalize","true"},{"use_mis","true"}});
        xml.writeEndElement();
    }
    for (const auto &entry : objects) {
        const auto item=entry.toObject();
        if (!isLuminaire(item) || !item.value("on").toBool()) continue;
        const auto location=emitterPosition(item);
        const auto power=float(emitterPower(item)*look["lamps"].toDouble(1)*130*4*std::acos(-1.0)/683);
        if (!finite(location) || !std::isfinite(power)) return fail(error,"The room contains an invalid light.");
        const auto beam=emitterBeam(item);
        const auto strength=xyz(emitterTint(item)*std::max(0.f,power));
        xml.writeStartElement("transform");
        if(beam.radians>0){
            QMatrix4x4 fixture;fixture.translate(location);
            fixture.rotate(QQuaternion::rotationTo({0,0,-1},beam.axis));
            xml.writeAttribute("matrix",matrix(fixture));
            element(xml,"light",{{"light_type","spot"},{"strength",strength},
                {"angle",number(beam.radians)},{"smooth","0.30"},{"radius","0.006"},
                {"normalize","true"},{"use_mis","true"}});
        }else{
            xml.writeAttribute("translate",xyz(location));
            element(xml,"light",{{"light_type","point"},{"strength",strength},
                {"radius",interior?"0.10":"0.04"},{"normalize","true"},{"use_mis","true"}});
        }
        xml.writeEndElement();
    }
    xml.writeEndElement(); xml.writeEndElement(); xml.writeEndDocument();
    if(!written("lighting",material))return false;
    const auto sizeOnDisk=output.pos();
    if(!output.flush())return ioError("flush",sizeOnDisk);
    if(!output.commit())return ioError("commit",sizeOnDisk);
    return true;
}
}
