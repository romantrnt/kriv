#include "cycles_scene.hpp"
#include "light_graph.hpp"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtMath>
#include <cmath>
#include <stdexcept>

using namespace kriv;
namespace {
void require(bool value,const char *message) { if (!value) throw std::runtime_error(message); }
Vertex point(float x,float y,float u,float v,int appearance,QVector3D tint={1,1,1}) {
    return {x,y,0,0,0,1,tint.x(),tint.y(),tint.z(),0,u,v,appearance};
}
QVector<Vertex> plane(float left,float right,int appearance,QVector3D tint={1,1,1}) {
    const auto a=point(left,.3,0,1,appearance,tint),b=point(right,.3,1,1,appearance,tint);
    const auto c=point(right,1.7,1,0,appearance,tint),d=point(left,1.7,0,0,appearance,tint);
    return {a,b,c,a,c,d};
}
QJsonObject roomWithGain(double gain) {
    auto graph=defaultLightGraph(); auto nodes=graph["nodes"].toArray();
    for (int i=0;i<nodes.size();++i) {
        auto node=nodes[i].toObject();
        if (node["kind"]=="gain") { node["gain"]=gain; nodes[i]=node; }
    }
    graph["nodes"]=nodes;
    return {{"lighting",0},{"lightGraph",graph}};
}
QImage render(const QString &directory,const QString &name,const QVector<Vertex> &mesh,
              const QVector<SurfaceMaterial> &materials,const QSize &size,const QJsonObject &room,
              const QJsonArray &lights={}) {
    QMatrix4x4 view; view.lookAt({0,1,4},{0,1,0},{0,1,0});
    QString error; const auto scene=QDir(directory).filePath(name+".xml");
    require(saveCycles(scene,mesh,{{0,int(mesh.size()),"Synthetic colour cards",false}},materials,
                       room,lights,view.inverted(),size,&error),qPrintable(error));
    auto executable=qEnvironmentVariable("KRIV_CYCLES_RUNTIME");
    if (executable.isEmpty()) executable=QCoreApplication::applicationDirPath()+"/render/cycles";
#ifdef Q_OS_WIN
    if (qEnvironmentVariableIsEmpty("KRIV_CYCLES_RUNTIME")) executable += ".exe";
#endif
    QProcess process; auto environment=QProcessEnvironment::systemEnvironment();
    environment.remove("DISPLAY"); environment.remove("WAYLAND_DISPLAY");
    const auto libraries=environment.value("LD_LIBRARY_PATH");
    environment.insert("LD_LIBRARY_PATH",QFileInfo(executable).absolutePath()+"/lib"+(libraries.isEmpty()?QString{}:":"+libraries));
    process.setProcessEnvironment(environment); process.setProcessChannelMode(QProcess::MergedChannels);
    const auto image=QDir(directory).filePath(name+".png");
    process.start(executable,{"--background","--device","CPU","--threads","2","--samples","32",
        "--width",QString::number(size.width()),"--height",QString::number(size.height()),"--output",image,scene});
    require(process.waitForStarted(5000),"The standalone CPU renderer did not start.");
    if (!process.waitForFinished(60000)) { process.kill(); process.waitForFinished(); require(false,"CPU render timed out."); }
    const auto log=process.readAll();
    QFile logfile(QDir(directory).filePath(name+".log"));require(logfile.open(QIODevice::WriteOnly),"Could not write evidence log.");logfile.write(log);
    require(process.exitStatus()==QProcess::NormalExit && process.exitCode()==0,qPrintable(QString::fromLocal8Bit(log)));
    require(!log.contains("Unknown shader") && !log.contains("Unknown input socket") && !log.contains("Unknown output socket"),"Cycles rejected an exported shader graph.");
    QImage result(image); require(!result.isNull() && result.size()==size,"No valid CPU-rendered PNG.");
    return result;
}
QColor sample(const QImage &image,float x,float y) {
    QMatrix4x4 projection; projection.perspective(44,double(image.width())/image.height(),.035,400);
    QMatrix4x4 view; view.lookAt({0,1,4},{0,1,0},{0,1,0});
    const auto p=(projection*view*QVector4D(x,y,0,1)).toVector3DAffine();
    const int px=qRound((p.x()*.5+.5)*image.width()),py=qRound((.5-p.y()*.5)*image.height());
    require(image.rect().contains(px,py),"Sample is outside render camera.");
    return image.pixelColor(px,py);
}
double brightness(const QImage &image) {
    double total=0;
    for (int y=0;y<image.height();++y) for (int x=0;x<image.width();++x) {
        const auto c=image.pixelColor(x,y); total+=c.red()+c.green()+c.blue();
    }
    return total/(3.0*image.width()*image.height());
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        require(argc==2,"Usage: kriv-cycles-tests EVIDENCE_DIRECTORY");
        const QString destination=QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
        require(QDir().mkpath(destination),"Could not create evidence directory.");
        SurfaceMaterial texture; texture.name="Asymmetric UV orientation card";
        texture.texture.mime="image/png"; texture.texture.magFilter=9728;
        QImage pixels(2,2,QImage::Format_RGB32);
        pixels.setPixelColor(0,0,Qt::red);pixels.setPixelColor(1,0,Qt::green);
        pixels.setPixelColor(0,1,Qt::blue);pixels.setPixelColor(1,1,Qt::yellow);
        texture.texture.pixels=pixels;
        QBuffer buffer(&texture.texture.bytes);buffer.open(QIODevice::WriteOnly);require(pixels.save(&buffer,"PNG"),"Could not encode fixture texture.");
        QVector<Vertex> cards=plane(-1.6,-.1,0);cards.append(plane(.1,1.6,-1,{.03,.08,.8}));
        for (const QSize size : {QSize(256,128),QSize(224,256)}) {
            const auto image=render(destination,size.width()>size.height()?"landscape":"portrait",cards,{texture},size,roomWithGain(0));
            const auto red=sample(image,-1.225,1.35),green=sample(image,-.475,1.35);
            const auto blue=sample(image,-1.225,.65),yellow=sample(image,-.475,.65),right=sample(image,.85,1);
            require(red.red()>red.green()*2 && red.red()>red.blue()*2,"Texture top-left/camera handedness is wrong.");
            require(green.green()>green.red()*2 && green.green()>green.blue()*2,"Texture top-right orientation is wrong.");
            require(blue.blue()>blue.red()*2 && blue.blue()>blue.green()*2,"Texture bottom-left orientation is wrong.");
            require(yellow.red()>yellow.blue()*2 && yellow.green()>yellow.blue()*2,"Texture bottom-right orientation is wrong.");
            require(right.blue()>right.red()*2 && right.blue()>right.green()*1.5,"Right-hand coloured surface or camera reflection is wrong.");
        }
        auto neutral=plane(-1.6,1.6,-1,{.45,.45,.45});
        // The default sun is behind the vertical card. Face the lighting
        // probe partly upwards without changing the texture orientation test.
        for (auto &v:neutral) {
            const float y=v.y-1;
            v.y=1+.6f*y;v.z=-.8f*y;
            v.nx=0;v.ny=.8f;v.nz=.6f;
        }
        const auto dark=render(destination,"key-off",neutral,{},QSize(160,120),roomWithGain(0));
        const auto lit=render(destination,"key-on",neutral,{},QSize(160,120),roomWithGain(2));
        require(brightness(lit)>brightness(dark)+1,"The room light graph does not affect the final image.");
        QJsonObject lamp{{"kind","lamp"},{"on",true},{"x",0},{"y",1},{"z",1},{"h",0},{"brightness",20}};
        const auto point=render(destination,"lamp-on",neutral,{},QSize(160,120),roomWithGain(0),{lamp});
        require(brightness(point)>brightness(dark)+1,"Enabled room lamp is missing from the final image.");
        QString error;QMatrix4x4 camera;
        require(!saveCycles(destination+"/invalid.xml",neutral,{{0,7,"Invalid range",false}},{},{},{},camera,{64,64},&error),"Invalid geometry range was accepted.");
        auto mixed=texture;mixed.texture.wrapT=33071;
        require(!saveCycles(destination+"/mixed.xml",cards,{{0,12,"Mixed wrap",false}},{mixed},{},{},camera,{64,64},&error),"Unsupported mixed wrap was silently changed.");
        auto gradient=neutral;gradient[1].r=.1;
        require(!saveCycles(destination+"/gradient.xml",gradient,{{0,6,"Gradient",false}},{},{},{},camera,{64,64},&error),"Unsupported vertex gradient was silently changed.");
        QTextStream(stdout)<<"PASS: real CPU renders; landscape/portrait camera, UV quadrants, tint, key graph and point lamp; invalid geometry/material rejection.\n";
        return 0;
    } catch (const std::exception &error) { QTextStream(stderr)<<"FAIL: "<<error.what()<<'\n';return 1; }
}
