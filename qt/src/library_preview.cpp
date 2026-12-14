// SPDX-License-Identifier: MIT
#include "library_preview.hpp"
#include "editor_colors.hpp"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <limits>

namespace kriv::studio {
namespace {
struct Camera {
    QVector3D right,up,eye,centre;
    QPointF origin;
    float scale;
    Camera(QSize size,double yaw,double pitch,QVector3D pivot,QVector3D bounds,double zoom,QPointF pan)
        :right(std::cos(yaw),0,-std::sin(yaw)),
         eye(std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch)),
         centre(pivot),origin(size.width()*.5+pan.x(),size.height()*.5+pan.y()){
        up=QVector3D::crossProduct(eye,right);
        const auto span=[&](QVector3D v){
            return std::max(.001f,std::abs(v.x()*bounds.x())+std::abs(v.y()*bounds.y())+std::abs(v.z()*bounds.z()));
        };
        scale=zoom*std::min(size.width()/span(right),size.height()/span(up));
    }
    QPointF project(QVector3D p) const {
        const auto delta=p-centre;
        return origin+QPointF(scale*QVector3D::dotProduct(delta,right),-scale*QVector3D::dotProduct(delta,up));
    }
};
int texel(float coord,int length,int mode) {
    if(mode==33071)coord=std::clamp(coord,0.f,1.f);
    else {
        const auto f=std::floor(coord);
        coord-=f;
        if(mode==33648 && std::fmod(std::abs(f),2.f)>=1.f)coord=1.f-coord;
    }
    return std::min(length-1,int(length*coord));
}
QImage raster(const Evaluation &model,QSize size,const Camera &camera,QVector<int> *ids=nullptr,int active=-1) {
    const int w=size.width(),h=size.height();
    if(w<=0 || h<=0 || model.mesh.isEmpty())return {};
    QImage image(size,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QVector<float> depth(w*h,-std::numeric_limits<float>::infinity());
    if(ids)ids->fill(-1,w*h);
    const auto key=QVector3D(-.46f,.81f,.53f).normalized();
    struct Pixel {float x,y,z,lum;};
    const auto project=[&](const Vertex &v){
        const QVector3D p(v.x,v.y,v.z),n(v.nx,v.ny,v.nz);
        const auto at=camera.project(p);
        const auto facing=std::max(0.f,QVector3D::dotProduct(n,camera.eye));
        const auto light=.39f+.77f*std::max(0.f,QVector3D::dotProduct(n,key))+.14f*facing+.08f*n.y();
        return Pixel{float(at.x()),float(at.y()),QVector3D::dotProduct(p-camera.centre,camera.eye),light};
    };
    auto channel=[](float x){return int(.5f+255.f*std::sqrt(std::clamp(x,0.f,1.f)));};
    for(int i=0;i+2<model.mesh.size();i+=3){
        const auto &v0=model.mesh[i],&v1=model.mesh[i+1],&v2=model.mesh[i+2];
        const auto a=project(v0),b=project(v1),c=project(v2);
        const auto det=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        if(!std::isfinite(det) || std::abs(det)<.000001f)continue;
        const auto left=int(std::clamp(std::min({a.x,b.x,c.x}),0.f,float(w)));
        const auto top=int(std::clamp(std::min({a.y,b.y,c.y}),0.f,float(h)));
        const auto right=int(std::clamp(std::max({a.x,b.x,c.x})+1,0.f,float(w)));
        const auto bottom=int(std::clamp(std::max({a.y,b.y,c.y})+1,0.f,float(h)));
        const auto *look=v0.appearance>=0 && v0.appearance<model.materials.size()?&model.materials.at(v0.appearance):nullptr;
        const auto base=look?look->baseColor:QVector3D(1,1,1);
        const auto *tex=look && !look->texture.pixels.isNull()?&look->texture:nullptr;
        const auto owner=model.owners.value(i/3,-1);
        for(int y=top;y<bottom;++y){
            auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
            for(int x=left;x<right;++x){
                const float dx=x+.5f-a.x,dy=y+.5f-a.y;
                const float u=(dx*(c.y-a.y)-dy*(c.x-a.x))/det;
                const float v=(dy*(b.x-a.x)-dx*(b.y-a.y))/det;
                const float t=1-u-v;
                if(std::min({u,v,t})<-.00001f)continue;
                const auto z=a.z*t+b.z*u+c.z*v;
                const int index=y*w+x;
                if(z<=depth[index])continue;
                depth[index]=z;
                if(ids)(*ids)[index]=owner;
                const auto light=a.lum*t+b.lum*u+c.lum*v;
                auto rgb=base*QVector3D(t*v0.r+u*v1.r+v*v2.r,t*v0.g+u*v1.g+v*v2.g,t*v0.b+u*v1.b+v*v2.b)*light;
                if(tex){
                    const auto s=t*v0.u+u*v1.u+v*v2.u,r=t*v0.v+u*v1.v+v*v2.v;
                    if(std::isfinite(s) && std::isfinite(r)){
                        const auto &pixels=tex->pixels;
                        const auto *color=pixels.constScanLine(texel(r,pixels.height(),tex->wrapT))+4*texel(s,pixels.width(),tex->wrapS);
                        const auto map=QVector3D(color[0],color[1],color[2])/255.f;
                        rgb*=map*map;
                    }
                }
                row[x]=qRgb(channel(rgb.x()),channel(rgb.y()),channel(rgb.z()));
            }
        }
    }
    if(ids && active>=0){
        const auto *owners=ids->constData();
        for(int y=1;y<h-1;++y){
            auto *row=reinterpret_cast<QRgb *>(image.scanLine(y));
            for(int x=1;x<w-1;++x){
                const int i=y*w+x;
                if(owners[i]==active && (owners[i-1]!=active || owners[i+1]!=active ||
                   owners[i-w]!=active || owners[i+w]!=active))row[x]=qRgb(255,174,76);
            }
        }
    }
    return image;
}
}

QImage portrait(const Evaluation &model,QSize size){
    return raster(model,size,Camera(size,.56,.39,model.centre(),model.extent(),.92,{}));
}

Preview::Preview(QWidget *parent):QWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    setMouseTracking(true);
    setMinimumSize(115,120);
}
void Preview::display(Evaluation model,bool fit) {
    const bool empty=m_model.mesh.isEmpty();
    m_model=std::move(model);
    if(fit){m_selection=-1;resetView();}
    else if(empty && !m_model.mesh.isEmpty())resetView();
    else invalidate();
}
void Preview::select(int index) {
    if(index==m_selection)return;
    m_selection=index;invalidate();
}
void Preview::invalidate(){m_frame={};m_ids.clear();update();}
void Preview::setView(double yaw,double pitch) {
    m_yaw=yaw;m_pitch=pitch;invalidate();
}
void Preview::resetView() {
    m_centre=m_model.centre();m_extent=m_model.extent();
    m_zoom=1;m_pan={};
    setView(.56,.39);
    if(orbited)orbited();
}
void Preview::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const bool dark=editor::graphite(palette());
    const auto background=dark?QColor(editor::canvas):palette().base().color();
    QPainterPath clip;clip.addRoundedRect(QRectF(rect()),4,4);
    p.setClipPath(clip);p.fillRect(rect(),background);
    for(auto &axis:m_axes)axis={};
    if(m_model.mesh.isEmpty())return;
    const auto framing=m_handles?.72:.83;
    const Camera view(size(),m_yaw,m_pitch,m_centre,m_extent,framing*m_zoom,m_pan);
    m_scale=view.scale;
    if(m_grid){
        const auto step=std::pow(10.,std::floor(std::log10(105./view.scale)));
        const float y=m_model.minimum.y();
        p.setPen(QPen(dark?QColor(255,255,255,22):QColor(0,0,0,28),0));
        const auto count=std::min(65,int(std::ceil((width()+height())/(view.scale*step)))+1);
        const auto half=step*count;
        for(int i=-count;i<=count;++i){
            const auto at=float(step*i);
            if(!i)p.setPen(QPen(dark?QColor(255,255,255,54):QColor(0,0,0,55),0));
            p.drawLine(view.project({float(-half),y,at}),view.project({float(half),y,at}));
            p.drawLine(view.project({at,y,float(-half)}),view.project({at,y,float(half)}));
            if(!i)p.setPen(QPen(dark?QColor(255,255,255,22):QColor(0,0,0,28),0));
        }
    }
    const auto floor=view.project({m_model.centre().x(),m_model.minimum.y(),m_model.centre().z()});
    const auto radius=.64*view.scale*std::max(m_model.extent().x(),m_model.extent().z());
    if(radius>0 && m_pitch>0){
        p.save();p.translate(floor);p.scale(1,std::max(.08,std::sin(m_pitch)));
        QRadialGradient shadow(QPointF(),radius);
        shadow.setColorAt(0,QColor(0,0,0,88));shadow.setColorAt(1,QColor(0,0,0,0));
        p.setPen(Qt::NoPen);p.setBrush(shadow);p.drawEllipse(QPointF(),radius,radius);p.restore();
    }
    // Supersample small previews; cap the working set on HiDPI monitors.
    const auto ratio=std::min(std::max(devicePixelRatioF(),width()<450?2.:1.),
                              std::sqrt(2'400'000./std::max(1,width()*height())));
    const auto resolution=size()*ratio;
    if(m_frame.isNull() || resolution!=m_frame.size()){
        m_frame=raster(m_model,resolution,Camera(resolution,m_yaw,m_pitch,m_centre,m_extent,framing*m_zoom,m_pan*ratio),
                       &m_ids,m_selection);
    }
    p.drawImage(rect(),m_frame);
    if(m_handles && m_selection<0 && m_widthGuides>0){
        // Draw the same assembly-space planes as the fitter, even after orbit
        // or a whole-model rotation. Never put guides in portrait() or GLB.
        const auto start=m_model.localMinimum,size=m_model.localSize;
        const auto project=[&](float x,float y,float z){
            return view.project(m_model.frame.rotatedVector(start+size*QVector3D(x,y,z)));
        };
        p.save();
        for(int i=0;i<m_widthGuides;++i){
            const auto x=(i+.5f)/m_widthGuides;
            const QPolygonF rim{project(x,0,0),project(x,0,1),project(x,1,1),project(x,1,0)};
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(QColor(0,0,0,58),2.1,Qt::SolidLine,Qt::FlatCap,Qt::RoundJoin));
            p.drawPolygon(rim);
            p.setPen(QPen(dark?QColor(245,245,245,188):QColor(42,42,42,180),1.,
                          Qt::DashLine,Qt::FlatCap,Qt::RoundJoin));
            p.drawPolygon(rim);
        }
        p.restore();
    }
    if(m_handles && m_selection>=0 && dragged){
        QVector3D min,max;bool found=false;
        for(int i=0;i<m_model.mesh.size();i++){
            if(m_model.owners[i/3]!=m_selection)continue;
            const auto &v=m_model.mesh[i];
            const QVector3D at(v.x,v.y,v.z);
            if(!found)min=max=at;
            for(int j=0;j<3;j++){min[j]=std::min(min[j],at[j]);max[j]=std::max(max[j],at[j]);}
            found=true;
        }
        if(found){
            const auto pivot=(min+max)*.5f;
            const auto centre=view.project(pivot);
            const QColor colors[]={"#e57476","#96c66b","#78a6ee"};
            for(int i=0;i<3;i++){
                QVector3D axis;axis[i]=1;
                QLineF line(centre,view.project(pivot+axis));
                if(line.length()<.12*view.scale)continue;
                line.setLength(51);
                m_axes[i]=line;
                p.setPen(QPen(QColor(0,0,0,105),4));p.drawLine(line);
                p.setPen(QPen(colors[i],2.2));p.drawLine(line);
                p.setPen(Qt::NoPen);p.setBrush(colors[i]);p.drawEllipse(line.p2(),8,8);
                p.setPen(QColor("#202020"));p.drawText(QRectF(line.p2()-QPointF(9,9),QSizeF(18,18)),Qt::AlignCenter,QString("XYZ").mid(i,1));
            }
            p.setPen(QPen(QColor("#262626"),1.5));p.setBrush(QColor("#f0f0f0"));p.drawEllipse(centre,4,4);
        }
    }
}

int Preview::pick(QPointF p) const {
    if(m_frame.isNull() || m_ids.isEmpty() || !rect().contains(p.toPoint()))return -1;
    return m_ids.value(int(p.y()*m_frame.height()/height())*m_frame.width()+int(p.x()*m_frame.width()/width()),-1);
}
void Preview::mousePressEvent(QMouseEvent *event) {
    setFocus(Qt::MouseFocusReason);
    m_origin=m_last=event->position();m_moved=false;m_axis=-1;m_shift={};
    if(event->button()==Qt::LeftButton && m_handles && dragged)
        for(int i=0;i<3;i++)if(!m_axes[i].isNull() && QLineF(m_origin,m_axes[i].p2()).length()<12){m_axis=i;break;}
    setCursor(m_axis>=0?Qt::SizeAllCursor:Qt::ClosedHandCursor);
}
void Preview::mouseMoveEvent(QMouseEvent *event) {
    const auto p=event->position();
    if(!event->buttons()){
        bool handle=false;
        for(const auto &line:m_axes)if(!line.isNull() && QLineF(p,line.p2()).length()<12)handle=true;
        setCursor(handle?Qt::SizeAllCursor:(selected && pick(p)>=0?Qt::PointingHandCursor:Qt::OpenHandCursor));
        return;
    }
    if(!m_moved && (p-m_origin).manhattanLength()<3)return;
    m_moved=true;
    if(m_axis>=0 && dragged){
        const auto line=m_axes[m_axis];
        if(line.isNull())return;
        const auto direction=(line.p2()-line.p1())/line.length();
        const Camera view(size(),m_yaw,m_pitch,m_centre,m_extent,m_zoom,m_pan);
        const float scale=std::hypot(view.right[m_axis],view.up[m_axis])*m_scale;
        const auto raw=QPointF::dotProduct(p-m_origin,direction)/std::max(.001f,scale);
        const auto step=event->modifiers().testFlag(Qt::ControlModifier)?.01:.001;
        m_shift[m_axis]=std::clamp(float(std::round(raw/step)*step),-30.f,30.f);
        dragged(m_shift,false);
    } else if(event->modifiers().testFlag(Qt::ShiftModifier)){
        m_pan+=p-m_last;invalidate();
    } else {
        const auto delta=p-m_last;
        // Changing the projected bounds must not resize the object at every
        // angle. Only explicit framing, a view preset, or zoom changes scale.
        const float scale=Camera(size(),m_yaw,m_pitch,m_centre,m_extent,m_zoom,m_pan).scale;
        setView(m_yaw-delta.x()*.009,std::clamp(m_pitch+delta.y()*.009,-1.57,1.57));
        const float next=Camera(size(),m_yaw,m_pitch,m_centre,m_extent,1,m_pan).scale;
        m_zoom=std::clamp(double(scale/next),.05,25.);
        if(orbited)orbited();
    }
    m_last=p;
}
void Preview::mouseReleaseEvent(QMouseEvent *event) {
    if(m_axis>=0 && m_moved && dragged)dragged(m_shift,true);
    else if(m_axis<0 && !m_moved && selected && event->button()==Qt::LeftButton)selected(pick(event->position()));
    m_axis=-1;unsetCursor();
}
void Preview::mouseDoubleClickEvent(QMouseEvent *) {
    if(activated)activated();else resetView();
}
void Preview::wheelEvent(QWheelEvent *event) {
    const auto next=std::clamp(m_zoom*std::pow(1.15,event->angleDelta().y()/120.),.1,12.);
    const auto pivot=event->position()-QPointF(width()*.5,height()*.5);
    m_pan=pivot-(pivot-m_pan)*(next/m_zoom);
    m_zoom=next;invalidate();event->accept();
}
void Preview::keyPressEvent(QKeyEvent *event) {
    if(event->key()==Qt::Key_Home)resetView();
    else if(event->key()==Qt::Key_Escape && m_axis>=0 && dragged){
        dragged({},true);m_axis=-1;unsetCursor();
    } else QWidget::keyPressEvent(event);
}
}
