// SPDX-License-Identifier: MIT
// Build one front surface after evaluating frame materials. Image and frame
// have separate slots, shared by the textured viewport, GLB and Cycles.
void appendPicture(QVector<Vertex> &mesh,QVector<SurfaceMaterial> &materials,const QJsonObject &item,
                   QHash<QByteArray,SurfaceMaterial> &old,QHash<QByteArray,SurfaceMaterial> &used) {
    const auto art=item["artwork"].toObject();
    const double w=item["w"].toDouble(),h=item["h"].toDouble(),d=item["d"].toDouble();
    if(!(w>0 && h>0 && d>0))return;
    const double border=std::min({.026,w*.1,h*.1});
    const double width=w-2*border,height=h-2*border;
    const double scale=1024./std::max(width,height);
    const QSize size(std::max(1,qRound(scale*width)),std::max(1,qRound(scale*height)));
    const auto bytes=art["png"].toString().toLatin1();
    const bool crop=art["crop"].toBool();
    const auto key=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256)+QByteArray::number(size.width())+":"+
        QByteArray::number(size.height())+(crop?"crop":"fit");
    if(!used.contains(key)) {
        if(old.contains(key))used.insert(key,old.take(key));
        else {
            const auto image=QImage::fromData(QByteArray::fromBase64(bytes),"PNG");
            if(image.isNull())return;
            SurfaceMaterial look;look.name="Frame print";look.roughness=.67f;
            auto &tex=look.texture;tex.mime="image/png";tex.wrapS=tex.wrapT=33071;
            tex.pixels=QImage(size,QImage::Format_RGBA8888);tex.pixels.fill(QColor("#f4f0e8"));
            const double sx=double(size.width())/image.width(),sy=double(size.height())/image.height();
            const auto extent=QSizeF(image.size())*(crop?std::max(sx,sy):std::min(sx,sy));
            QRectF dest(QPointF{},extent);dest.moveCenter(QPointF(size.width()*.5,size.height()*.5));
            {QPainter painter(&tex.pixels);painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(dest,image);}
            QBuffer buf(&tex.bytes);buf.open(QIODevice::WriteOnly);
            if(!tex.pixels.save(&buf,"PNG"))return;
            used.insert(key,std::move(look));
        }
    }
    const int slot=materials.size();materials.append(used.value(key));
    const auto rotation=QQuaternion::fromAxisAndAngle({0,1,0},float(item["angle"].toDouble()));
    const QVector3D anchor(item["x"].toDouble(),item["y"].toDouble()+h*.5,item["z"].toDouble());
    for(int index:{0,1,2,0,2,3}){
        const float u=index==1 || index==2?1:0,v=index<2?1:0;
        const auto pos=anchor+rotation.rotatedVector({float((u-.5)*width),float((.5-v)*height),float(d*.5+.0007)});
        auto p=vertex(pos,rotation.rotatedVector({0,0,1}),{1,1,1},5);p.u=u;p.v=v;p.appearance=slot;mesh.append(p);
    }
}
