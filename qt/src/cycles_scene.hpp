#pragma once
#include "glb.hpp"
#include <QSize>

namespace kriv {
struct PhotoCamera { double fieldOfView=44,focusDistance=3,fStop=0; bool orthographic=false; double orthoHeight=10; };
// Standalone Cycles XML uses the same prepared scene as the GLB exporter.
bool saveCycles(const QString &path,const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
                const QVector<SurfaceMaterial> &surfaces,const QJsonObject &room,
                const QJsonArray &objects,const QMatrix4x4 &camera,const QSize &size,QString *error,const PhotoCamera &photo={},bool enclosed=false);
}
