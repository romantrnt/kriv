#include "floor_material.hpp"
#include <QBuffer>
#include <algorithm>
#include <cmath>

namespace kriv {
namespace {
double smooth(double low,double high,double value) {
    const auto t=std::clamp((value-low)/(high-low),0.0,1.0);
    return t*t*(3-2*t);
}
int encodeSrgb(double linear) {
    linear=std::clamp(linear,0.0,1.0);
    const auto encoded=linear<=.0031308 ? linear*12.92 : 1.055*std::pow(linear,1/2.4)-.055;
    return qRound(encoded*255);
}
SurfaceMaterial buildFloor() {
    SurfaceMaterial floor;
    floor.name="Basketweave parquet";
    floor.roughness=.78f;
    floor.texture.mime="image/png";
    constexpr int size=1024,block=size/4;
    QImage image(size,size,QImage::Format_RGBA8888);
    for (int z=0;z<size;++z) {
        auto *line=image.scanLine(z);
        for (int x=0;x<size;++x) {
            const int bx=x/block,bz=z/block;
            double u=(x%block+.5)/block,v=(z%block+.5)/block;
            if ((bx+bz)%2) std::swap(u,v);
            const int board=int(u*4);
            const double across=u*4-board;
            const auto nearEdge=std::min(across,1-across);
            const auto seam=std::min(1.0,2-smooth(.002,.018,nearEdge)-smooth(.001,.006,std::min(v,1-v)));
            const auto seed=std::sin((bx*3+board)*127.1+(bz*3+board)*311.7)*43758.5453;
            const auto variation=seed-std::floor(seed);
            const auto grain=std::sin(v*.69*84+std::sin(u*.69*55)*1.5)*.019;
            const int shade=encodeSrgb(.78+variation*.22+grain-.19*seam);
            *line++=shade; *line++=shade; *line++=shade; *line++=255;
        }
    }
    floor.texture.pixels=std::move(image);
    QBuffer output(&floor.texture.bytes);
    output.open(QIODevice::WriteOnly);
    floor.texture.pixels.save(&output,"PNG");
    return floor;
}
}
const SurfaceMaterial &floorMaterial() {
    static const auto floor=buildFloor();
    return floor;
}
}
