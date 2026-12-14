// SPDX-License-Identifier: MIT
// Analytic upholstery and a short, pleated hem. This is static geometry,
// shared by viewport, shadows and exports; there is no cloth simulation.
void fittedTextile(QVector<Vertex> &mesh,const QJsonObject &item,QVector3D anchor,
                   QVector3D size,const QQuaternion &rotation,QColor colour) {
    constexpr int n=144;
    const bool cushion=item["kind"]=="mattress";
    const bool round=!cushion && item["drape"]=="round";
    const float skirt=cushion || !item.contains("restsOn")?0.f:std::clamp(anchor.y()*.38f,0.f,.175f);
    const float width=size.x()*.5f,depth=size.z()*.5f,h=size.y();
    const float piping=std::min({.017f,width*.17f,depth*.17f,h*.19f});
    const auto tint=srgb(colour);
    const auto start=mesh.size();
    using Ring=std::array<QVector3D,n>;
    const auto ring=[&](float y,float inset,float fall=0.f){
        Ring points;
        const float shape=round?2.f:cushion?26.f:180.f;
        for(int i=0;i<n;++i){
            const float a=float(i*2*std::acos(-1.)/n);
            const float c=std::cos(a),s=std::sin(a);
            const auto scale=std::pow(std::pow(std::abs(c),shape)+std::pow(std::abs(s),shape),-1.f/shape);
            const float folds=fall*(.009f+.006f*std::sin(18*a+.3f*std::cos(4*a))+.003f*std::sin(29*a));
            const float overhang=skirt>0?1.f/.985f:1.f;
            const auto corner=std::pow(std::abs(2*c*s),10.f);
            QVector3D local((width*overhang-inset+folds)*c*scale,
                            y-fall*skirt*(1.f+.047f*std::sin(9*a)+(round?0.f:.26f*corner)),
                            (depth*overhang-inset+folds)*s*scale);
            points[i]=anchor+rotation.rotatedVector(local);
        }
        return points;
    };
    auto outer=ring(h,cushion?piping:skirt>0.f?-.004f:0.f);
    for(int i=0;i<n;++i)
        triangle(mesh,anchor+QVector3D(0,h,0),outer[(i+1)%n],outer[i],{0,1,0},tint,7);
    auto strip=[&](const Ring &next,float value=1.f){
        for(int i=0;i<n;++i){
            const int j=(i+1)%n;
            quad(mesh,outer[i],outer[j],next[j],next[i],tint*value,7);
        }
        outer=next;
    };
    if(cushion){
        strip(ring(h-piping*.3f,piping*.3f),1.04f);
        strip(ring(h-piping,0.f));
        strip(ring(h-piping*1.16f,piping*.13f),.73f);
        strip(ring(h-piping*1.28f,0.f),.9f);
        strip(ring(piping*1.28f,0.f),.93f);
        strip(ring(piping*1.16f,piping*.13f),.74f);
        strip(ring(piping,0.f));
        strip(ring(piping*.3f,piping*.3f));
        strip(ring(0.f,piping));
    }else{
        strip(ring(0.f,skirt>0?-.004f:0.f));
        if(skirt>0.f){
            strip(ring(0.f,-.005f,.18f));
            strip(ring(0.f,-.006f,.89f),.97f);
            strip(ring(0.f,-.006f,.91f),.64f);
            strip(ring(0.f,-.006f,.965f),.97f);
            strip(ring(0.f,-.006f,1.f),.78f);
        }
    }
    if(skirt==0.f)for(int i=0;i<n;++i)
        triangle(mesh,anchor,outer[i],outer[(i+1)%n],{0,-1,0},tint,7);
    for(qsizetype i=start;i<mesh.size();++i){
        auto &v=mesh[i];
        const auto p=rotation.conjugated().rotatedVector(QVector3D(v.x,v.y,v.z)-anchor);
        v.u=p.x()/size.x();v.v=(p.z()+p.y()*.6f)/size.z();
    }
}
