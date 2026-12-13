#pragma once
#include "glb.hpp"
#include <QSize>

namespace kriv {
// Standalone Cycles XML uses the same prepared scene as the GLB exporter.
bool saveCycles(const QString &path,const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
                const QVector<SurfaceMaterial> &surfaces,const QJsonObject &room,
                const QJsonArray &objects,const QMatrix4x4 &camera,const QSize &size,QString *error);
}
