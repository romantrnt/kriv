#pragma once
#include <QImage>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QString>
#include <QStringList>
#include <QVector>

namespace kriv {
struct Vertex {
    float x,y,z,nx,ny,nz,r,g,b,material;
    float u=0,v=0;
    int appearance=-1;
};
struct SurfaceTexture {
    QByteArray bytes;
    QImage pixels;
    QString mime;
    int wrapS=10497,wrapT=10497,minFilter=9987,magFilter=9729;
};
struct SurfaceMaterial {
    QString name;
    QVector3D baseColor{1,1,1};
    float roughness=.8f,metallic=0;
    SurfaceTexture texture;
};
struct GlbRoot {
    QString name;
    QVector<Vertex> mesh;
    QVector3D minimum, maximum;
    QVector<SurfaceMaterial> materials;
    QStringList materialNotices;
    bool architecture=false;
};
struct ScenePart {
    int first,count;
    QString name;
    bool architecture;
};
QVector<GlbRoot> readGlb(const QByteArray &bytes,QString *error=nullptr);
// One portable furniture mesh, without room extras, lights or cameras.
QByteArray furnitureGlb(const QString &name,const QVector<Vertex> &vertices,
                        const QVector<SurfaceMaterial> &surfaces);
bool saveGlb(QString path,const QVector<Vertex> &vertices,const QVector<ScenePart> &parts,
             const QVector<SurfaceMaterial> &surfaces,
             const QJsonObject &room,const QJsonArray &objects,const QMatrix4x4 &camera,QString *error);
}
