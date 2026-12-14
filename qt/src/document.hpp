#pragma once
#include "room_tools.hpp"
#include <QCache>
#include <QColor>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPainterPath>
#include <QPolygonF>
#include <QUndoStack>
#include <optional>

namespace kriv {
struct WallFace;
struct CatalogItem { const char *kind; const char *label; double width, depth, height; const char *color; };
const QVector<CatalogItem> &catalog();
bool hasFurnitureMaterial(const QJsonObject &item);
QPointF point(const QJsonValue &value);
QJsonArray jsonPoint(QPointF value);
QPolygonF outline(const QJsonObject &room);
QPolygonF footprint(const QJsonObject &item, double clearance = 0.0);
QPainterPath objectFootprint(const QJsonObject &item);
QPolygonF insideOutline(const QJsonObject &room);
QLineF insideEdge(const QJsonObject &room, int edge);
double area(const QPolygonF &polygon);
double finishedArea(const QJsonObject &room);
QPainterPath finishedFloorFootprint(const QJsonObject &room);
QPainterPath polygonPath(const QPolygonF &polygon);

struct Replacement {
    QJsonObject item;
    QHash<QString,QJsonObject> poses;
};

struct FurnitureRow {
    QJsonObject seed;
    QPointF step;
    QVector<QJsonObject> copies;
    QString limit;
};

struct PreparedFurniture {
    QByteArray bytes;
    QJsonObject item;
};

class Document final : public QObject {
    Q_OBJECT
public:
    explicit Document(QObject *parent = nullptr);
    const QJsonObject &data() const { return m_data; }
    QJsonObject room() const { return m_data.value("room").toObject(); }
    QJsonArray drafting() const { return m_data.value("drafting").toArray(); }
    QJsonObject selectedDrafting() const;
    bool addDrafting(QJsonObject entity,QString *error);
    bool editDrafting(QJsonObject entity,QString *error);
    QJsonArray objects() const { return m_data.value("objects").toArray(); }
    QJsonObject selectedObject() const;
    QString selection() const { return m_selected; }
    // Absolute wall index: like wallAxis(), with exterior edges first.
    // Never use a synthetic object ID for geometry owned by the room.
    int selectedPartitionWall() const { return m_partitionWall; }
    bool isPartitionWall(int wall) const;
    bool selectPartitionWall(int wall);
    QString path() const { return m_path; }
    QString name() const { return m_data.value("name").toString(); }
    QUndoStack undo;
    bool dirty() const { return !undo.isClean(); }

    bool recover(QJsonObject snapshot,QString *error);
    QJsonObject recoverySnapshot() const;
    bool matchesRecovery(const QJsonObject &snapshot) const;
    bool load(const QString &path, QString *error);
    bool save(const QString &path, QString *error);
    void newModel();
    QJsonArray constructionAxes() const;
    QJsonArray elevationLevels() const;
    QString workingLevelId() const;
    double constructionElevation() const; // Metres; independent of camera/view.
    bool setConstructionAxis(QString id,QString name,QPointF originMm,double angle,bool visible,QString *error);
    bool removeConstructionAxis(const QString &id,QString *error);
    bool setElevationLevel(QString id,QString name,double elevationMm,QString *error);
    bool removeElevationLevel(const QString &id,QString *error);
    bool setWorkingLevel(const QString &id,QString *error);
    bool addProfile(const QPolygonF &points,QString *error);
    bool editSketch(const QString &id,const QJsonArray &constraints,QString *error);
    bool editCad(const QString &id,const QJsonObject &parameters,const QString &operation,QString *error);
    bool importStep(const QByteArray &bytes,const QString &name,QString *error);
    bool canAddFirstRoom() const;
    bool newRoom(const QPolygonF &points, QString *error);
    bool newRectangle(double insideWidth,double insideDepth,double height,double thickness,QString *error);
    QJsonObject previewLength(int edge,double insideMetres,QString *error) const;
    bool resizeWall(int edge, double insideMetres, QString *error);
    bool addPartition(QPointF a,QPointF b,QString *error);
    bool toggleDoor(OpeningRef ref,QString *error);
    bool setOpening(OpeningRef ref,const QJsonObject &opening,QString *reason);
    bool setThickness(double metres, QString *error);
    bool setAreaZones(const QJsonArray &zones,QString *error);
    bool setWallLayers(int wall,bool positive,const QJsonArray &layers,QString *error);
    void select(const QString &id);
    QString objectAt(QPointF world) const;
    QJsonObject candidate(const QString &kind, QPointF position,bool precision=false) const;
    QJsonObject moved(QPointF position,bool precision=false) const;
    QJsonObject onSurface(QJsonObject item,const QString &supportId,
                          std::optional<double> contactY={},double edgeReach=0) const;
    QHash<QString,QJsonObject> placementGroup(QJsonObject item) const;
    QJsonObject onHighestSurface(QJsonObject item) const;
    QJsonObject facePlacement(QJsonObject item,const QString &hostId,QPointF at,double height,
                              QPointF normal,QPointF socket,double gap) const;
    QJsonObject mountGap(QJsonObject item,double metres) const;
    QJsonObject cadRoomPlacement(QPointF position) const;
    bool releaseCadRoomPlacement();
    bool fits(const QJsonObject &item, QString *reason = nullptr) const;
    bool canPlace(const QJsonObject &item, QString *reason = nullptr) const;
    bool plannerPlacement() const { return m_plannerPlacement; }
    void setPlannerPlacement(bool enabled) { m_plannerPlacement=enabled; }
    QJsonObject atPosition(QJsonObject item,QPointF position,bool precision=false) const;
    bool place(const QJsonObject &item);
    FurnitureRow furnitureRow() const;
    bool placeRow(const FurnitureRow &preview,int count,QString *reason);
    bool move(const QJsonObject &item);
    bool attachPicture(const QByteArray &source,bool crop,QString *error);
    QJsonObject wallPlacement(QJsonObject item,int wall,bool reverse,QString *error,
                              std::optional<QPointF> pointer={}) const;
    bool hangSelection(int wall,bool reverse,QString *error);
    bool layRug(QString *error);
    bool addTablecloth(QString *error);
    bool addMattress(QString *error);
    QJsonObject besideWall(QJsonObject item,bool precision,QString *label=nullptr,
                           std::optional<QPointF> rugGrip={}) const;
    std::optional<Replacement> replacement(const PreparedFurniture &source,const QString &targetId,QString *reason) const;
    bool replaceFurniture(const PreparedFurniture &prepared,QString *reason,const QString &targetId={});
    bool setFurnitureMaterial(const QString &id,QJsonObject finish);
    bool addImported(const QByteArray &bytes,int node,double metresPerUnit,QString *reason);
    std::optional<PreparedFurniture> prepareFurniture(const QByteArray &bytes,int node,double scale,
                                                      const QString &name,QString *reason) const;
    bool replaceTextile(const PreparedFurniture &prepared,QString *reason);
    bool placeBuiltin(const QString &kind,QString *reason);
    bool placeFurniture(const PreparedFurniture &prepared,std::optional<QPointF> position,QString *reason,bool fromPreview=false);
    void removeSelection();
    bool bindMotionParent(const QString &id,const QString &parentId);
    bool setAttachedLight(QJsonObject emitter);
    bool setLightProfile(const QString &profile);
    std::optional<bool> lightState(const QString &id) const;
    bool setSavedCamera(const QJsonObject &camera);
    bool toggleMotion(const QString &id);
    void setLighting(int preset);
    enum class PresetScope { Photo, SceneLighting };
    bool applyRenderPreset(int lighting, bool interior, const QJsonObject &look, PresetScope scope=PresetScope::Photo);
    bool setWindowLook(QJsonObject look,bool storeCopy=false);
    bool setInteriorLighting(bool enabled,QString *error=nullptr);
    bool setWallFill(WallFace face,const QColor &color,QString *error);
    bool addWallStroke(WallFace face,const QJsonObject &stroke,QString *error);
    bool addNodeObject(QString *error=nullptr);
    bool setObjectGraph(const QString &id,const QString &domain,const QJsonObject &graph,QString *error=nullptr);
    bool setLightGraph(const QJsonObject &graph);

signals:
    void changed();
    void replaced();
    void selectionChanged();
    void editBlocked(const QString &reason);

private:
    QHash<QString,QJsonObject> carriedPoses(QJsonObject item,std::optional<double> newLevel) const;
    bool fitsGroup(const QJsonObject &item,const QHash<QString,QJsonObject> &group,QString *reason) const;
    bool commitPose(const QJsonObject &item,const PreparedFurniture *replacement,QString *reason,
                    const QHash<QString,QJsonObject> *refit=nullptr);
    bool changeCover(QJsonObject layer,bool adding);
    std::optional<double> planContact(const QJsonObject &item,const QJsonObject &support) const;
    mutable QCache<QString,QVector<float>> m_planSurfaces{32};
    bool fitsAgainst(const QJsonObject &item,const QJsonArray &scene,QString *reason) const;
    bool resolveFurniturePosition(QJsonObject &item,std::optional<QPointF> position,QString *reason,bool fromPreview) const;
    friend class Edit;
    bool editDatums(QJsonObject datums,const QString &label,QString *error);
    bool storeCad(QJsonObject item,const QString &operation,QString *error);
    bool checkRoomEdit(const QJsonObject &next,QString *reason,QJsonObject *prepared=nullptr) const;
    bool editRoom(QJsonObject next, const QString &label, QString *reason);
    void edit(QJsonObject next, const QString &label, QString nextSelection, int partitionWall=-1);
    void removePartition(int wall);
    bool commitWallFinish(WallFace face,const QJsonObject &finish,const QString &command,QString *error);
    bool createRoom(const QPolygonF &points,double height,double thickness,bool addToModel,QString *error);
    void apply(const QJsonObject &state, const QString &selection, int partitionWall=-1);
    QString m_path;
    QString m_recoverySource;
    QString m_selected;
    int m_partitionWall=-1;
    QJsonObject m_data;
    bool m_plannerPlacement=true;
};
}
