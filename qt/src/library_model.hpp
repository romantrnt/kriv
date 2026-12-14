// SPDX-License-Identifier: MIT
#pragma once
#include "asset_library.hpp"
#include "document.hpp"
#include "glb.hpp"
#include <QColor>
#include <QQuaternion>

namespace kriv {
std::optional<PreparedFurniture> prepareLibraryAsset(const Document &,const LibraryAsset &,QString &error);

namespace studio {

// The source is immutable. The editable object is an assembly, not a room
// document and not the evaluated GLB that will travel with a placed instance.
struct Transform {
    QVector3D translation,rotation,scale{1,1,1};
    QColor finish;
    bool operator==(const Transform &) const=default;
};
struct Piece {
    int source=0;
    QString name;
    Transform transform;
    bool visible=true,keepWidth=false;
    bool operator==(const Piece &) const=default;
};
struct Assembly {
    Transform world;
    QVector<Piece> pieces;
    bool operator==(const Assembly &) const=default;
};
struct Geometry {
    QVector<Vertex> vertices;
    QVector3D centre,extent;
};
struct Evaluation {
    QVector<Vertex> mesh;
    QVector<SurfaceMaterial> materials;
    QVector<int> owners; // one editable piece per triangle, in assembly order
    QVector3D minimum,maximum,localSize,localMinimum;
    QQuaternion frame;
    QVector3D extent() const {return maximum-minimum;}
    QVector3D centre() const {return (maximum+minimum)*.5f;}
};

class Model {
public:
    static constexpr int maxPieces=512;
    static constexpr int boxSource=0,cylinderSource=1;
    // Geometry and distances are in metres. The source root and unit scale
    // are kept so a saved object can reopen without the original catalogue.
    static std::optional<Model> open(const LibraryAsset &,const QByteArray &bytes,
                                    bool personal,QString &error);
    static QString manifestPath();
    const Geometry &geometry(const Piece &piece) const {return sources[piece.source];}
    QVector3D size(int row) const;
    Evaluation evaluate() const;
    bool canAppend(int source) const;
    // The enabled guides are an editor preference in a personal recipe, not
    // scene constraints. The result remains plain, editable v1 transforms.
    static constexpr int maxWidthGuides=16;
    int widthGuides=0;
    bool supportsWidthFit() const;
    bool fitWidth(double metres,QString &error);
    // A new identity on every save. The managed catalogue is committed last.
    std::optional<LibraryAsset> saveCopy(const QString &name,const QString &category,
                                         const QImage &portrait,QString &error) const;
    Assembly state;
    QString originId;
private:
    static std::optional<Model> decode(QByteArray bytes,int root,double unit,
                                       const QJsonObject &behavior,QString &error);
    bool restore(const QJsonObject &native,QString &error);
    QByteArray source;
    int rootIndex=0;
    double scale=1.;
    QVector<Geometry> sources;
    QVector3D sourceSize;
    QVector<SurfaceMaterial> materials;
    QJsonObject behavior,light;
    QVector<int> diffuserSlots;
    QStringList tags;
};
}
}
