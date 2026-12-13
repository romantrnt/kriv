#include "wall_paint.hpp"
#include "document.hpp"
#include <QBuffer>
#include <QJsonArray>
#include <QPainter>
#include <QtMath>
#include <cmath>

namespace kriv {
QString wallPaintLocator(const QJsonObject &room,WallFace face) {
    const auto exterior=room.value("points").toArray().size();
    const auto partitions=room.value("partitions").toArray().size();
    if (face.wall<0 || face.wall>=exterior+partitions || (face.side!=-1 && face.side!=1)) return {};
    return face.wall<exterior?QString("perimeter/%1").arg(face.wall):
                               QString("partition/%1").arg(face.wall-exterior);
}
QString wallPaintKey(const QJsonObject &paint,const QString &locator,int side) {
    const auto id=paint.value("walls").toObject().value(locator).toString();
    return id.isEmpty()?QString{}:id+(side==1?"/a":"/b");
}
QJsonObject wallFinish(const QJsonObject &room,WallFace face) {
    const auto locator=wallPaintLocator(room,face);
    if (locator.isEmpty()) return {};
    const auto paint=room.value("wallPaint").toObject();
    return paint.value("faces").toObject().value(wallPaintKey(paint,locator,face.side)).toObject();
}

SurfaceMaterial wallPaintMaterial(const QJsonObject &finish,const QColor &base,double length,double height) {
    SurfaceMaterial surface;
    surface.name="Wall finish";
    surface.roughness=.83f;
    auto color=QColor(finish.value("fill").toString());
    if (!color.isValid()) color=base;
    const auto layers=finish.value("layers").toArray();
    if (layers.isEmpty()) {
        const auto toLinear=[](float value) {
            return value<=.04045f ? value/12.92f : std::pow((value+.055f)/1.055f,2.4f);
        };
        surface.baseColor={toLinear(color.redF()),toLinear(color.greenF()),toLinear(color.blueF())};
        return surface;
    }

    // Rasterize in the wall's physical frame. The document stores the compact vector strokes.
    constexpr double pixelsPerMetre=256;
    constexpr int maxSide=1536;
    const auto w=qBound(1,qCeil(length*pixelsPerMetre),maxSide);
    const auto h=qBound(1,qCeil(height*pixelsPerMetre),maxSide);
    QImage image(w,h,QImage::Format_RGBA8888);
    image.fill(color);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing,true);
    painter.translate(0,h);
    painter.scale(w/length,-h/height);
    for (const auto &rawLayer : layers) {
        const auto layer=rawLayer.toObject();
        const auto strokes=layer.value("strokes").toArray();
        if (strokes.size()>256) continue;
        for (const auto &raw : strokes) {
            const auto stroke=raw.toObject();
            const auto points=stroke.value("points").toArray();
            const auto diameter=stroke.value("diameter").toDouble();
            auto ink=QColor(stroke.value("color").toString());
            if (!ink.isValid() || diameter<.01 || diameter>.5 || points.size()>4096) continue;
            ink.setAlphaF(qBound(0.,stroke.value("opacity").toDouble(1),1.));
            QPainterPath path;
            bool active=false;
            for (const auto &point : points) {
                if (point.isNull()) { active=false; continue; }
                const auto xy=point.toArray();
                if (xy.size()!=2 || !xy[0].isDouble() || !xy[1].isDouble()) continue;
                const QPointF here(xy[0].toDouble(),xy[1].toDouble());
                if (std::abs(here.x())>100 || std::abs(here.y())>100) {active=false; continue;}
                if (active) path.lineTo(here);
                else {
                    path.moveTo(here);
                    path.lineTo(here+QPointF(.00001,0));
                    active=true;
                }
            }
            painter.strokePath(path,QPen(ink,diameter,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        }
    }
    painter.end();

    surface.texture.pixels=image;
    surface.texture.mime="image/png";
    surface.texture.wrapS=surface.texture.wrapT=33071;
    QBuffer png(&surface.texture.bytes);
    if (png.open(QIODevice::WriteOnly)) image.save(&png,"PNG");
    return surface;
}
}
