#pragma once
#include <QJsonObject>
#include <QMatrix4x4>
#include <QString>
#include <QVector>

namespace kriv {
struct Vertex { float x,y,z,nx,ny,nz,r,g,b,material; };
struct GlbRoot {
    QString name;
    QVector<Vertex> mesh;
    QVector3D minimum, maximum;
    bool architecture=false;
};
struct ScenePart {
    int first,count;
    QString name;
    bool architecture;
};
QVector<GlbRoot> readGlb(const QByteArray &bytes,QString *error=nullptr);
bool saveGlb(QString path,const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
             const QJsonObject &room,const QJsonArray &objects,const QMatrix4x4 &camera,QString *error);
}
