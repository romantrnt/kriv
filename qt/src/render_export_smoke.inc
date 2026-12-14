// SPDX-License-Identifier: MIT
// Exercise the scene writer independently of the CPU renderer. A dense
// material makes a multi-megabyte XML attribute. Additional groups reuse
// the same texture. None of the display names is part of this wire format.
static void exerciseRenderExport() {
    QTemporaryDir tmp;
    if(!tmp.isValid())throw std::runtime_error("temporary render workspace unavailable");
    constexpr int triangles=49152;
    QVector<Vertex> mesh;mesh.reserve(triangles*3);
    SurfaceMaterial face;
    face.texture.mime="image/png";
    face.texture.pixels=QImage(8,8,QImage::Format_RGB32);face.texture.pixels.fill(Qt::white);
    QBuffer png(&face.texture.bytes);
    if(!png.open(QIODevice::WriteOnly) || !face.texture.pixels.save(&png,"PNG"))
        throw std::runtime_error("render test tile unavailable");
    png.close();
    for(int i=0;i<triangles;++i){
        const float x=(i%256)*.013f,y=(i/256)*.012f;
        const float blue=i<triangles-16?1.f:(i%16)/16.f;
        mesh.append({x,y,0,0,0,1,1,1,blue,0,0,0,0});
        mesh.append({x+.01f,y,0,0,0,1,1,1,blue,0,1,0,0});
        mesh.append({x,y+.01f,0,0,0,1,1,1,blue,0,0,1,0});
    }
    const QVector<ScenePart> parts{{0,int(mesh.size()),"Code & <label>",false}};
    QString why;
    const auto scene=tmp.filePath("scene.xml");
    auto write=[&](const QString &file){
        return saveCycles(file,mesh,parts,{face},{},{},QMatrix4x4(),{640,360},&why);
    };
    if(!write(scene))throw std::runtime_error(why.toStdString());
    QFile input(scene);
    if(!input.open(QIODevice::ReadOnly))throw std::runtime_error("cannot reopen completed scene");
    QXmlStreamReader xml(&input);
    int count=0,groups=0;
    while(!xml.atEnd()){
        xml.readNext();
        if(!xml.isStartElement() || xml.name()!="mesh")continue;
        count+=int(xml.attributes().value("nverts").count('3'));
        ++groups;
    }
    if(xml.hasError() || groups!=17 || count!=triangles)
        throw std::runtime_error("dense scene lost materials or triangles");
    if(write(tmp.filePath("absent/scene.xml")) || !why.startsWith("Render scene open failed"))
        throw std::runtime_error("output open failure was not distinguished from XML serialization");
    qInfo()<<"Dense XML roundtrip"<<input.size()<<"bytes"<<count<<"triangles"<<groups<<"materials";
}
