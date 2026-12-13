// SPDX-License-Identifier: MIT
#include "cycles_display.hpp"
#include "cycles_scene.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <cstdio>
#include <cmath>
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);if(argc!=2)return 1;QDir out(argv[1]);if(!out.mkpath("."))return 1;int good=0,bad=0;
    auto check=[&](bool pass,const char *label){std::fprintf(stderr,"%s %s\n",pass?"PASS":"FAIL",label);pass?++good:++bad;};
    QImage raw(3,1,QImage::Format_ARGB32);raw.setPixel(0,0,qRgba(46,46,46,127));raw.setPixel(1,0,qRgba(0,0,0,255));raw.setPixel(2,0,qRgba(255,255,255,255));const auto converted=kriv::cyclesDisplayImage(raw);
    check(std::abs(qRed(converted.pixel(0,0))-118)<=1 && qAlpha(converted.pixel(0,0))==127,"scene-linear 18 percent gray displays as sRGB 118 and keeps alpha");
    check(qRed(converted.pixel(1,0))==0 && qRed(converted.pixel(2,0))==255 && converted.colorSpace()==QColorSpace(QColorSpace::SRgb),"black, white and the final PNG colour-space contract are stable");
    check(kriv::cyclesDisplayImage(converted,false)==converted,"declared sRGB runtimes are not converted twice");
    const auto v=[](float x,float y){return kriv::Vertex{x,y,0,0,0,1,.09f,.09f,.09f,2};};
    const QVector<kriv::Vertex> mesh{v(-1,0),v(1,0),v(1,2),v(-1,0),v(1,2),v(-1,2)};QMatrix4x4 camera;camera.lookAt({0,1,4},{0,1,0},{0,1,0});QString error;
    const auto scene=out.absoluteFilePath("gray.xml"),png=out.absoluteFilePath("gray-linear.png");
    check(kriv::saveCycles(scene,mesh,{{0,int(mesh.size()),"Synthetic emissive gray",false}},{},{},{},camera.inverted(),{160,100},&error),"export an absolute emissive reference without exposure or light guesses");
    auto runtime=qEnvironmentVariable("KRIV_CYCLES_RUNTIME");if(runtime.isEmpty())runtime=QCoreApplication::applicationDirPath()+"/render/cycles";
#ifdef Q_OS_WIN
    if(qEnvironmentVariableIsEmpty("KRIV_CYCLES_RUNTIME"))runtime+=".exe";
#endif
    QProcess process;auto env=QProcessEnvironment::systemEnvironment();env.remove("DISPLAY");env.remove("WAYLAND_DISPLAY");env.insert("LD_LIBRARY_PATH",QFileInfo(runtime).absolutePath()+"/lib:"+env.value("LD_LIBRARY_PATH"));process.setProcessEnvironment(env);process.setProcessChannelMode(QProcess::MergedChannels);
    process.start(runtime,{"--background","--device","CPU","--threads","2","--samples","4","--width","160","--height","100","--output",png,scene});const bool started=process.waitForStarted(5000);const bool ended=started && process.waitForFinished(30000);if(!ended){process.kill();process.waitForFinished();}check(ended && process.exitCode()==0,"actual autonomous Cycles produces the reference PNG");
    const QImage emitted(png);const bool linear=qEnvironmentVariable("KRIV_CYCLES_PNG_ENCODING","linear")=="linear";const auto display=kriv::cyclesDisplayImage(emitted,linear);
    check(!emitted.isNull() && std::abs(qRed(emitted.pixel(80,50))-(linear?46:118))<=2,"renderer output agrees with its declared encoding");
    check(!display.isNull() && std::abs(qRed(display.pixel(80,50))-118)<=2 && display.save(out.absoluteFilePath("gray-srgb.png")),"real rendered 18 percent gray reaches the saved/displayed sRGB value");
    std::fprintf(stderr,"Cycles transfer checks: %d passed, %d failed\n",good,bad);return bad?1:0;
}
