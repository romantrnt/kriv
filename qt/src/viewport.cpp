#include "viewport.hpp"
#include "drafting.hpp"
#include "plan.hpp"
#include <QDragEnterEvent>
#include <QFile>
#include <QMimeData>
#include <QPainter>
#include <QQuaternion>
#include <QVector4D>
#include <array>
#include <QWheelEvent>
#include <QtEndian>
#include <QtMath>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace kriv {
using namespace drafting;
namespace {
constexpr int ShadowSide=1536;

QVector3D srgb(QColor color) {
    auto toLinear=[](float value) {
        return value<=.04045f ? value/12.92f : std::pow((value+.055f)/1.055f,2.4f);
    };
    return {toLinear(color.redF()),toLinear(color.greenF()),toLinear(color.blueF())};
}
QVector3D position(QPointF p,float y=0) { return {float(p.x()),y,float(p.y())}; }
Vertex vertex(QVector3D p,QVector3D n,QVector3D color,float kind) {
    return {p.x(),p.y(),p.z(),n.x(),n.y(),n.z(),color.x(),color.y(),color.z(),kind};
}
void triangle(QVector<Vertex> &mesh,QVector3D a,QVector3D b,QVector3D c,QVector3D n,QVector3D color,float kind) {
    mesh << vertex(a,n,color,kind) << vertex(b,n,color,kind) << vertex(c,n,color,kind);
}
void quad(QVector<Vertex> &mesh,QVector3D a,QVector3D b,QVector3D c,QVector3D d,QVector3D color,float kind) {
    const auto normal=QVector3D::crossProduct(b-a,c-a).normalized();
    triangle(mesh,a,b,c,normal,color,kind);
    triangle(mesh,a,c,d,normal,color,kind);
}
void box(QVector<Vertex> &mesh,QVector3D center,QVector3D extent,QColor tint,float kind=0,float angle=0) {
    if (extent.x()<=.001f || extent.y()<=.001f || extent.z()<=.001f) return;
    const auto half=extent*.5f;
    const auto rotation=QQuaternion::fromAxisAndAngle({0,1,0},angle);
    QVector3D p[8];
    for (int i=0;i<8;++i) {
        const QVector3D corner((i&1)?half.x():-half.x(),(i&2)?half.y():-half.y(),(i&4)?half.z():-half.z());
        p[i]=center+rotation.rotatedVector(corner);
    }
    const auto color=srgb(tint);
    for (const auto &face : {std::array<int,4>{0,2,3,1},{4,5,7,6},{0,1,5,4},{2,6,7,3},{0,4,6,2},{1,3,7,5}})
        quad(mesh,p[face[0]],p[face[1]],p[face[2]],p[face[3]],color,kind);
}
bool inTriangle(QPointF point,QPointF a,QPointF b,QPointF c) {
    constexpr auto epsilon=1.0e-8;
    return cross(b-a,point-a)>=-epsilon && cross(c-b,point-b)>=-epsilon && cross(a-c,point-c)>=-epsilon;
}
void floorMesh(QVector<Vertex> &mesh,QPolygonF polygon,QColor color) {
    double winding=0.0;
    for (qsizetype i=0;i<polygon.size();++i) winding+=cross(polygon[i],polygon[(i+1)%polygon.size()]);
    if (winding<0) std::reverse(polygon.begin(),polygon.end());
    while (polygon.size()>=3) {
        bool added=false;
        for (qsizetype i=0;i<polygon.size();++i) {
            const auto prev=(i+polygon.size()-1)%polygon.size(), next=(i+1)%polygon.size();
            const auto a=polygon[prev], b=polygon[i], c=polygon[next];
            if (cross(b-a,c-b)<=1.0e-8) continue;
            bool inside=false;
            for (qsizetype j=0;j<polygon.size();++j) {
                if (j!=prev && j!=i && j!=next && inTriangle(polygon[j],a,b,c)) { inside=true; break; }
            }
            if (inside) continue;
            triangle(mesh,position(a),position(c),position(b),{0,1,0},srgb(color),1);
            polygon.removeAt(i);
            added=true;
            break;
        }
        if (!added) break;
    }
}
struct Opening { double start,end,bottom,top; QJsonObject data; bool window; };
void wallGeometry(QVector<Vertex> &mesh,QVector<Batch> &batches,const QLineF &axis, double thickness,
                  double height,QColor color,QVector<Opening> openings,bool exterior) {
    const auto direction=unit(axis.p2()-axis.p1());
    const auto angle=-qRadiansToDegrees(std::atan2(direction.y(),direction.x()));
    const auto first=mesh.size();
    auto panel=[&](double start,double end,double low,double high,QColor tint,double width,float surface=0) {
        if (end-start<.001 || high-low<.001) return;
        const auto middle=axis.p1()+direction*((start+end)*.5);
        box(mesh,position(middle,float((low+high)*.5)),
            {float(end-start),float(high-low),float(width)},tint,surface,float(angle));
    };
    QVector<double> cuts{0.0,axis.length()};
    for (const auto &opening : openings) cuts << opening.start << opening.end;
    std::sort(cuts.begin(),cuts.end());
    for (qsizetype i=1;i<cuts.size();++i) {
        const auto a=cuts[i-1],b=cuts[i],middle=(a+b)*.5;
        QVector<QPair<double,double>> spans{{0.0,height}};
        for (const auto &opening : openings) {
            if (middle<=opening.start || middle>=opening.end) continue;
            QVector<QPair<double,double>> remaining;
            for (const auto &span : spans) {
                if (opening.top<=span.first || opening.bottom>=span.second) { remaining<<span; continue; }
                if (opening.bottom>span.first) remaining<<qMakePair(span.first,opening.bottom);
                if (opening.top<span.second) remaining<<qMakePair(opening.top,span.second);
            }
            spans=std::move(remaining);
        }
        for (const auto &span : spans) {
            panel(a,b,span.first,span.second,color,thickness);
            if (span.first<.001) panel(a,b,0.0,.065,QColor("#b6a38b"),thickness+.015);
        }
    }
    for (const auto &o : openings) {
        const QColor frame(o.data.value("frameColor").toString(o.window?"#a48b69":"#a28865"));
        panel(o.start-.025,o.start+.025,o.bottom,o.top,frame,thickness+.045);
        panel(o.end-.025,o.end+.025,o.bottom,o.top,frame,thickness+.045);
        panel(o.start,o.end,o.top-.035,o.top+.025,frame,thickness+.055);
        if (o.window) {
            panel(o.start,o.end,o.bottom-.035,o.bottom+.02,frame,thickness+.08);
            const auto mid=(o.start+o.end)*.5;
            panel(mid-.016,mid+.016,o.bottom,o.top,frame,thickness+.03);
            if (o.data.value("crossbar").toBool(true)) {
                const auto across=o.bottom+(o.top-o.bottom)*.62;
                panel(o.start,o.end,across-.016,across+.016,frame,thickness+.03);
            }
            panel(o.start+.025,o.end-.025,o.bottom+.025,o.top-.028,QColor("#b9cfdd"),.025,3);
        }
    }
    batches.append({int(first),int(mesh.size()-first),axis,exterior});
}
QVector<Opening> openingsFor(const QJsonObject &room,int wall) {
    QVector<Opening> result;
    for (const auto *name : {"doors","windows"}) {
        for (const auto &value : room.value(name).toArray()) {
            const auto o=value.toObject();
            if (o.value("wall").toInt()!=wall) continue;
            const auto middle=o.value("offset").toDouble(), half=o.value("width").toDouble()*.5;
            const auto sill=o.value("sill").toDouble();
            result.append({middle-half,middle+half,sill,sill+o.value("height").toDouble(),o,sill>0});
        }
    }
    return result;
}
QHash<QString,QVector<Vertex>> readCatalog() {
    QFile file(":/assets/catalog.mesh");
    QHash<QString,QVector<Vertex>> result;
    if (!file.open(QIODevice::ReadOnly)) return result;
    const auto all=file.readAll();
    if (all.size()<8 || all.first(4)!="KRV1") return result;
    qsizetype cursor=8;
    const auto count=qFromLittleEndian<quint32>(all.constData()+4);
    if (count>64) return result;
    for (quint32 i=0;i<count;++i) {
        if (cursor+5>all.size()) return {};
        const auto length=quint8(all[cursor]);
        const auto size=qFromLittleEndian<quint32>(all.constData()+cursor+1);
        cursor+=5;
        const qsizetype bytes=qsizetype(size)*sizeof(Vertex);
        if (cursor+length+bytes>all.size()) return {};
        QString kind=QString::fromLatin1(all.constData()+cursor,length);
        cursor+=length;
        QVector<Vertex> mesh(size);
        std::memcpy(mesh.data(),all.constData()+cursor,bytes);
        cursor+=bytes;
        result.insert(kind,std::move(mesh));
    }
    return result;
}
void furniture(QVector<Vertex> &mesh,const QHash<QString,QVector<Vertex>> &catalog,const QJsonObject &item) {
    const auto kind=item.value("kind").toString();
    const QVector3D anchor(item.value("x").toDouble(),item.value("y").toDouble(),item.value("z").toDouble());
    const QVector3D size(item.value("w").toDouble(),item.value("h").toDouble(),item.value("d").toDouble());
    const auto angle=float(item.value("angle").toDouble());
    const auto rotation=QQuaternion::fromAxisAndAngle({0,1,0},angle);
    const auto color=QColor(item.value("color").toString("#9d8870"));
    auto asset=catalog.constFind(kind);
    if (asset==catalog.cend()) {
        if (kind=="bed") {
            box(mesh,anchor+QVector3D(0,.16f,0),size*QVector3D(1,.42f,1),QColor("#73594c"),0,angle);
            box(mesh,anchor+QVector3D(0,.34f,0),size*QVector3D(.93f,.32f,.95f),color.lighter(130),0,angle);
            box(mesh,anchor+rotation.rotatedVector({0,.38f,-size.z()*.46f}),
                {size.x(),.49f,.11f},color,0,angle);
        } else {
            box(mesh,anchor+QVector3D(0,size.y()*.5f,0),size,color,0,angle);
        }
        return;
    }
    const auto overrideColor=kind=="rug" || item.value("override").toBool();
    const auto lampOn=item.value("on").toBool();
    const auto tint=srgb(color);
    for (const auto &v : *asset) {
        const auto p=anchor+rotation.rotatedVector({v.x*size.x(),v.y*size.y(),v.z*size.z()});
        const auto normal=rotation.rotatedVector({v.nx/size.x(),v.ny/size.y(),v.nz/size.z()}).normalized();
        auto rgb=overrideColor?tint:QVector3D(v.r,v.g,v.b);
        const auto surface=kind=="rug"?4.0f:(lampOn?v.material:0.0f);
        mesh.append(vertex(p,normal,rgb,surface));
    }
}
constexpr auto meshVert=R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 color;
layout(location=3) in float surface;
uniform mat4 viewProjection;
uniform mat4 lightSpace;
out vec3 vPos;
out vec3 vNormal;
out vec3 vColor;
out vec4 vLight;
flat out float vSurface;
void main() {
 vPos=position; vNormal=normal; vColor=color; vSurface=surface;
 vLight=lightSpace*vec4(position,1.0);
 gl_Position=viewProjection*vec4(position,1.0);
}
)glsl";
constexpr auto meshFrag=R"glsl(#version 330 core
in vec3 vPos;
in vec3 vNormal;
in vec3 vColor;
in vec4 vLight;
flat in float vSurface;
out vec4 result;
uniform sampler2D shadowDepth;
uniform vec3 lightDirection;
uniform vec3 cameraPosition;
uniform bool rendered;
uniform int lighting;
uniform int lamps;
uniform vec4 lampPositions[8];

float sunlight(vec3 normal) {
 vec3 q=vLight.xyz/vLight.w*.5+.5;
 if (q.z>=1.0 || min(q.x,q.y)<=0.0 || max(q.x,q.y)>=1.0) return 1.0;
 float bias=max(.00075,.0030*(1.0-dot(normal,lightDirection)));
 vec2 texel=1.0/vec2(textureSize(shadowDepth,0));
 float value=0.0;
 for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j)
   value+=q.z-bias<=texture(shadowDepth,q.xy+vec2(i,j)*texel*1.5).r?1.0:0.0;
 return value/9.0;
}
float random(vec2 p) { return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453); }

void main() {
 vec3 n=normalize(vNormal);
 vec3 base=rendered?vColor:vec3(.36,.39,.42);
 if (rendered && vSurface==1.0 && n.y>.5) {
   vec2 patch=floor(vPos.xz/.69);
   vec2 q=mod(vPos.xz,.69);
   if(mod(patch.x+patch.y,2.0)>0.5) q=q.yx;
   float board=floor(q.x/.1725);
   vec2 grid=vec2(fract(q.x/.1725),q.y/.69);
   float seam=(1.0-smoothstep(.002,.018,min(grid.x,1.0-grid.x)))+(1.0-smoothstep(.001,.006,min(grid.y,1.0-grid.y)));
   float frequency=q.y*84.0+sin(q.x*55.0)*1.5;
   float grain=sin(frequency)*.019*(1.0-smoothstep(.8,1.65,fwidth(frequency)));
   base*=.85+random(patch*3.0+board)*.25+grain-min(seam,1.0)*.19;
 }
 if (rendered && vSurface==4.0) {
   vec2 phase=vPos.xz*vec2(102.0,108.0);
   float wave=sin(phase.x)*sin(phase.y);
   float fade=1.0-smoothstep(.65,1.6,max(fwidth(phase.x),fwidth(phase.y)));
   base*=.89+wave*.021*fade;
 }
 float lambert=max(dot(n,lightDirection),0.0);
 float key=rendered?(lighting==2?.08:(lighting==1?.52:1.08)):.74;
 float ambient=rendered?(lighting==2?.18:(lighting==1?.61:.46)):.67;
 vec3 fill=vec3(.68,.79,1.0)*(.14*max(dot(n,vec3(.56,.44,.69)),0.0));
 vec3 warm=rendered?vec3(1.0,.87,.69):vec3(1.0,.97,.93);
 vec3 illuminated=base*(vec3(ambient)+warm*lambert*key*(.16+.84*sunlight(n))+fill);
 vec3 halfway=normalize(lightDirection+normalize(cameraPosition-vPos));
 illuminated+=warm*pow(max(dot(n,halfway),0.0),28.0)*.045*key;
 if (rendered) {
   for(int i=0;i<lamps;++i) {
     vec3 difference=lampPositions[i].xyz-vPos;
     float distance2=dot(difference,difference);
     float amount=max(dot(n,normalize(difference)),0.0)*lampPositions[i].w;
     illuminated+=base*vec3(1.0,.64,.29)*amount/(.80+distance2);
   }
   if(vSurface==2.0) illuminated+=base*.72;
   if(vSurface==3.0) illuminated=lighting==2?vec3(.085,.13,.23):mix(base,vec3(.81,.89,.96),.72);
 }
 result=vec4(pow(clamp(illuminated,0.0,1.0),vec3(1.0/2.2)),1.0);
}
)glsl";
constexpr auto depthVert=R"glsl(#version 330 core
layout(location=0) in vec3 position;
layout(location=3) in float surface;
uniform mat4 lightSpace;
flat out float vSurface;
void main(){vSurface=surface;gl_Position=lightSpace*vec4(position,1.0);}
)glsl";
constexpr auto depthFrag=R"glsl(#version 330 core
flat in float vSurface;
void main(){if(vSurface==3.0)discard;}
)glsl";
}

Viewport::Viewport(Document &document,QWidget *parent)
    : QOpenGLWidget(parent),m_document(document),m_catalog(readCatalog()),m_buffer(QOpenGLBuffer::VertexBuffer) {
    setObjectName("viewport");
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    connect(&document,&Document::changed,this,[this] { rebuild(); update(); });
    connect(&document,&Document::selectionChanged,this,qOverload<>(&Viewport::update));
    connect(&document,&Document::replaced,this,[this] { fit(); });
}
Viewport::~Viewport() {
    if (!context() || !m_ready) return;
    makeCurrent();
    if (m_shadowTexture) glDeleteTextures(1,&m_shadowTexture);
    if (m_shadowFramebuffer) glDeleteFramebuffers(1,&m_shadowFramebuffer);
    m_array.destroy();
    m_buffer.destroy();
    doneCurrent();
}
void Viewport::setRendered(bool value) { m_rendered=value; update(); }
void Viewport::fit() {
    const auto bounds=outline(m_document.room()).boundingRect();
    m_target=position(bounds.center(),m_document.room().value("height").toDouble()*.31);
    m_zoom=1.0;
    update();
}
void Viewport::initializeGL() {
    if (!initializeOpenGLFunctions()) { emit notice("OpenGL 3.3 is required for the 3D viewport."); return; }
    m_gpu=QString::fromLatin1(reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    if (!m_program.addShaderFromSourceCode(QOpenGLShader::Vertex,meshVert) ||
        !m_program.addShaderFromSourceCode(QOpenGLShader::Fragment,meshFrag) || !m_program.link() ||
        !m_depth.addShaderFromSourceCode(QOpenGLShader::Vertex,depthVert) ||
        !m_depth.addShaderFromSourceCode(QOpenGLShader::Fragment,depthFrag) || !m_depth.link()) {
        emit notice("Could not initialize the 3D shaders.");
        return;
    }
    m_array.create();
    m_buffer.create();
    m_array.bind();
    m_buffer.bind();
    m_buffer.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    const int stride=sizeof(Vertex);
    for (int i=0;i<4;++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,i==3?1:3,GL_FLOAT,GL_FALSE,stride,
            reinterpret_cast<void *>(quintptr(i*3*sizeof(float))));
    }
    m_array.release();
    m_buffer.release();
    initializeShadow();
    m_ready=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());
    if (!m_ready) { emit notice("Could not allocate the 3D shadow buffer."); return; }
    rebuild();
}
void Viewport::initializeShadow() {
    glGenFramebuffers(1,&m_shadowFramebuffer);
    glGenTextures(1,&m_shadowTexture);
    glBindTexture(GL_TEXTURE_2D,m_shadowTexture);
    glTexImage2D(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT24,ShadowSide,ShadowSide,0,GL_DEPTH_COMPONENT,GL_FLOAT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER,m_shadowFramebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_TEXTURE_2D,m_shadowTexture,0);
    glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
}
void Viewport::rebuild() {
    m_vertices.clear();
    m_batches.clear();
    const auto room=m_document.room();
    const auto polygon=outline(room);
    if (polygon.isEmpty()) return;
    const QColor floor(room.value("floorColor").toString("#927757"));
    const QColor walls(room.value("wallColor").toString("#c4b9a4"));
    const auto thickness=room.value("thickness").toDouble(), height=room.value("height").toDouble();
    floorMesh(m_vertices,polygon,floor.lighter(117));
    for (int i=0;i<polygon.size();++i) {
        const QLineF edge(polygon[i],polygon[(i+1)%polygon.size()]);
        const auto angle=float(-qRadiansToDegrees(std::atan2(edge.dy(),edge.dx())));
        box(m_vertices,position(edge.center(),-.088f),{float(edge.length()+thickness),.175f,float(thickness)},floor.darker(130),0,angle);
    }
    for (const auto &raw : m_document.objects()) furniture(m_vertices,m_catalog,raw.toObject());
    m_batches.append({0,int(m_vertices.size()),{},false});
    for (int i=0;i<polygon.size();++i)
        wallGeometry(m_vertices,m_batches,{polygon[i],polygon[(i+1)%polygon.size()]},
                     thickness,height,walls,openingsFor(room,i),true);
    for (const auto &raw : room.value("partitions").toArray()) {
        const auto part=raw.toObject();
        const auto door=part.value("door").toObject();
        QVector<Opening> openings;
        if (!door.isEmpty()) {
            const auto at=door.value("offset").toDouble(), half=door.value("width").toDouble()*.5;
            openings.append({at-half,at+half,0.0,door.value("height").toDouble(),door,false});
        }
        wallGeometry(m_vertices,m_batches,{point(part.value("a")),point(part.value("b"))},
                     thickness,height,walls,openings,false);
    }
    m_uploaded=false;
}
void Viewport::drawScene(bool shadow) {
    const auto footprint=outline(m_document.room());
    const auto center=footprint.boundingRect().center();
    const QPointF eye(m_eye.x(),m_eye.z());
    for (const auto &batch : m_batches) {
        if (!shadow && batch.exterior) {
            const auto middle=batch.wall.center();
            auto side=perpendicular(unit(batch.wall.p2()-batch.wall.p1()));
            if (footprint.containsPoint(middle+side*.03,Qt::OddEvenFill)) side=-side;
            if (QPointF::dotProduct(eye-center,side)>.34) continue;
        }
        glDrawArrays(GL_TRIANGLES,batch.first,batch.count);
    }
}
void Viewport::paintGL() {
    if (!m_ready) {
        QPainter p(this);
        p.fillRect(rect(),QColor("#282a2d"));
        p.setPen(Qt::white);
        p.drawText(rect(),Qt::AlignCenter,"3D needs an OpenGL 3.3 context. Plan remains available.");
        return;
    }
    QElapsedTimer timer; timer.start();
    const auto room=m_document.room();
    const auto bounds=outline(room).boundingRect();
    const auto span=std::max({bounds.width(),bounds.height(),2.0});
    const auto radius=float(span*1.72*m_zoom);
    const QVector3D offset(std::sin(m_yaw)*std::cos(m_pitch),std::sin(m_pitch),std::cos(m_yaw)*std::cos(m_pitch));
    m_eye=m_target+offset*radius;
    QMatrix4x4 view,perspective,lightView,lightProject;
    view.lookAt(m_eye,m_target,{0,1,0});
    perspective.perspective(44.0f,float(width())/std::max(1,height()),.035f,400.0f);
    m_projection=perspective*view;
    const QVector3D lightDirection=QVector3D(-.48f,.82f,-.43f).normalized();
    const auto lightTarget=position(bounds.center(),.7f);
    lightView.lookAt(lightTarget+lightDirection*float(span*2.3),lightTarget,{0,1,0});
    lightProject.ortho(float(-span),float(span),float(-span),float(span),.1f,float(span*4.0));
    const auto lightSpace=lightProject*lightView;
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    m_array.bind();
    if (!m_uploaded) {
        m_buffer.bind();
        m_buffer.allocate(m_vertices.constData(),int(m_vertices.size()*sizeof(Vertex)));
        m_buffer.release();
        m_uploaded=true;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,m_shadowFramebuffer);
    glViewport(0,0,ShadowSide,ShadowSide);
    glClear(GL_DEPTH_BUFFER_BIT);
    m_depth.bind(); m_depth.setUniformValue("lightSpace",lightSpace);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.2f,4.0f);
    drawScene(true);
    glDisable(GL_POLYGON_OFFSET_FILL);
    m_depth.release();
    glBindFramebuffer(GL_FRAMEBUFFER,defaultFramebufferObject());
    glViewport(0,0,qRound(width()*devicePixelRatioF()),qRound(height()*devicePixelRatioF()));
    const auto lighting=room.value("lighting").toInt();
    auto background=m_rendered?QColor("#353633"):QColor("#323940");
    if (m_rendered && lighting==2) background=QColor("#242938");
    glClearColor(background.redF(),background.greenF(),background.blueF(),1.0f);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    m_program.bind();
    m_program.setUniformValue("viewProjection",m_projection);
    m_program.setUniformValue("lightSpace",lightSpace);
    m_program.setUniformValue("cameraPosition",m_eye);
    m_program.setUniformValue("lightDirection",lightDirection);
    m_program.setUniformValue("rendered",m_rendered);
    m_program.setUniformValue("lighting",lighting);
    QVector4D lamps[8];
    int index=0;
    for (const auto &raw : m_document.objects()) {
        const auto item=raw.toObject();
        if (index>=8) break;
        if (item.value("kind").toString()=="lamp" && item.value("on").toBool()) {
            lamps[index++]={float(item.value("x").toDouble()),
                 float(item.value("y").toDouble()+item.value("h").toDouble()*.8),
                 float(item.value("z").toDouble()),float(item.value("brightness").toDouble(1.0)*1.1)};
        }
    }
    m_program.setUniformValue("lamps",index);
    if (index) m_program.setUniformValueArray("lampPositions",lamps,index);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,m_shadowTexture);
    m_program.setUniformValue("shadowDepth",0);
    drawScene(false);
    m_program.release();
    m_array.release();
    glDisable(GL_DEPTH_TEST);
    paintSelection();
    m_cpuPaintMs=double(timer.nsecsElapsed())/1.0e6;
}
QPointF Viewport::project(QVector3D v) const {
    const auto clip=m_projection*QVector4D(v,1.0f);
    if (clip.w()<=.0001f) return QPointF(-100000,-100000);
    return {(clip.x()/clip.w()*.5+.5)*width(),(.5-clip.y()/clip.w()*.5)*height()};
}
void Viewport::paintSelection() {
    const auto chosen=m_document.selectedObject();
    if (chosen.isEmpty() && m_preview.isEmpty()) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing,true);
    auto stroke=[&](const QJsonObject &item,QColor tint,bool dashed) {
        if (item.isEmpty()) return;
        QPolygonF path;
        for (const auto &corner : footprint(item,.012))
            path.append(project(position(corner,float(item.value("y").toDouble()+.018))));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(tint,1.6,dashed?Qt::DashLine:Qt::SolidLine));
        painter.drawPolygon(path);
    };
    stroke(chosen,QColor("#e9b179"),false);
    stroke(m_preview,m_document.fits(m_preview)?QColor("#a8ceaa"):QColor("#ee866f"),true);
}
std::optional<QPointF> Viewport::floorPoint(QPointF p) const {
    bool good=false;
    const auto inverse=m_projection.inverted(&good);
    if (!good || width()==0 || height()==0) return {};
    const auto x=float(p.x()/width()*2.0-1.0),y=float(1.0-p.y()/height()*2.0);
    const auto near=(inverse*QVector4D(x,y,-1,1)).toVector3DAffine();
    const auto far=(inverse*QVector4D(x,y,1,1)).toVector3DAffine();
    const auto ray=far-near;
    if (std::abs(ray.y())<.0001f) return {};
    const auto t=-near.y()/ray.y();
    if (t<0.0f) return {};
    const auto point=near+ray*t;
    return QPointF(point.x(),point.z());
}
void Viewport::mousePressEvent(QMouseEvent *e) {
    m_press=m_last=e->position();
    m_orbit=e->button()==Qt::RightButton || e->button()==Qt::LeftButton;
    m_panning=e->button()==Qt::MiddleButton;
    if (m_panning || e->button()==Qt::RightButton) setCursor(Qt::ClosedHandCursor);
}
void Viewport::mouseMoveEvent(QMouseEvent *e) {
    const auto location=e->position();
    if (m_orbit && (length(location-m_press)>3.0 || e->buttons().testFlag(Qt::RightButton))) {
        const auto delta=location-m_last;
        m_yaw-=delta.x()*.009;
        m_pitch=std::clamp(m_pitch+delta.y()*.007,.13,1.3);
        update();
    }
    if (m_panning) {
        const auto from=floorPoint(m_last), to=floorPoint(location);
        if (from && to) { m_target+=position(*from-*to); update(); }
    }
    m_last=location;
}
void Viewport::mouseReleaseEvent(QMouseEvent *e) {
    if (e->button()==Qt::LeftButton && length(e->position()-m_press)<=3.0) {
        if (const auto point=floorPoint(e->position())) m_document.select(m_document.objectAt(*point));
    }
    m_orbit=m_panning=false; unsetCursor();
}
void Viewport::wheelEvent(QWheelEvent *e) {
    m_zoom=std::clamp(m_zoom*std::pow(.9987,e->angleDelta().y()),.48,4.0);
    update();
}
void Viewport::previewFurniture(const QMimeData *mime,QPointF screen) {
    if (const auto point=floorPoint(screen))
        m_preview=m_document.candidate(QString::fromUtf8(mime->data(FurnitureMime)),*point);
    else m_preview={};
    QString error;
    if (!m_document.fits(m_preview,&error)) emit notice(error);
    else emit notice("Release to place "+m_preview.value("name").toString()+".");
    update();
}
void Viewport::dragEnterEvent(QDragEnterEvent *e) {
    if (e->mimeData()->hasFormat(FurnitureMime)) {previewFurniture(e->mimeData(),e->position()); e->acceptProposedAction();}
}
void Viewport::dragMoveEvent(QDragMoveEvent *e) {
    if (e->mimeData()->hasFormat(FurnitureMime)) {previewFurniture(e->mimeData(),e->position()); e->acceptProposedAction();}
}
void Viewport::dragLeaveEvent(QDragLeaveEvent *) {m_preview={}; update();}
void Viewport::dropEvent(QDropEvent *e) {
    if (e->mimeData()->hasFormat(FurnitureMime)) {
        previewFurniture(e->mimeData(),e->position());
        if (m_document.place(m_preview)) e->acceptProposedAction();
    }
    m_preview={}; update();
}
}
