#pragma once
#include "document.hpp"
#include "drafting.hpp"
#include "datums.hpp"
#include <QHash>
#include <QMimeData>
#include <utility>
#include <QWidget>
#include <QUuid>

class QDoubleSpinBox;
class QPainter;
namespace kriv {
inline constexpr auto FurnitureMime = "application/x-kriv-catalog";

class CatalogAssetDrag final : public QMimeData {
public:
    explicit CatalogAssetDrag(PreparedFurniture value)
        : m_prepared(std::move(value)),m_token(QUuid::createUuid().toByteArray()) {
        setData(FurnitureMime,m_token);
        m_active=this;
    }
    ~CatalogAssetDrag() override { invalidate(m_token); }

    static const PreparedFurniture *find(const QMimeData &mime) {
        if (m_active && (m_active==&mime || m_active->m_token==mime.data(FurnitureMime)))
            return &m_active->m_prepared;
        return nullptr;
    }
    static void invalidate(const QByteArray &token) {
        if (m_active && m_active->m_token==token) m_active=nullptr;
    }

private:
    const PreparedFurniture m_prepared;
    const QByteArray m_token;
    inline static const CatalogAssetDrag *m_active=nullptr;
};

inline QJsonObject catalogPreview(const Document &document,const QMimeData &mime,QPointF position,bool precision=false) {
    if (const auto *asset=CatalogAssetDrag::find(mime))
        return document.plannerPlacement()?document.onHighestSurface(document.atPosition(asset->item,position,precision)):document.atPosition(asset->item,position,precision);
    auto item=document.candidate(QString::fromUtf8(mime.data(FurnitureMime)),position,precision);
    return document.plannerPlacement()?document.onHighestSurface(item):item;
}

inline bool dropCatalog(Document &document,const QMimeData &mime,const QJsonObject &item,QString *error) {
    if (!document.canPlace(item,error)) return false;
    if (const auto *asset=CatalogAssetDrag::find(mime))
        return document.placeFurniture(PreparedFurniture{asset->bytes,item},QPointF(item.value("x").toDouble(),
                                                                 item.value("z").toDouble()),error,true);
    if (document.place(item)) return true;
    *error=QStringLiteral("The document already contains 300 objects.");
    return false;
}
class Plan final : public QWidget {
    Q_OBJECT
public:
    explicit Plan(Document &document, QWidget *parent = nullptr);
    QPointF fromWorld(QPointF point) const;
    QPointF toWorld(QPointF point) const;
    QRectF dimensionRect(int edge) const { return m_labels.value(edge); }
    void fit();
    void drawCurve(const QString &type);
    QString curveTool() const { return m_curveTool; }
    std::optional<QPointF> curveSnap() const { return m_curveSnap; }
    QString curveSelection() const { return m_document.selectedDrafting().value("id").toString(); }
    void frameSelection();
    void drawRoom(bool enabled);
    void drawPartition();
    void drawProfile();
    void armCadPlacement();
    void armCameraPlacement();
    void cancelCadPlacement();
    void showGrid(bool enabled);
    void showConstructionAxes(bool enabled);
    std::optional<datums::Hit> constructionSnap() const {return m_datumSnap;}
    void armOpening(bool window);
    int selectedWall() const { return m_wall; }
    void showDoorCheck(DoorCheck result);
    void showRoomPreview(QJsonObject room);
    void showPassage(PassageCheck result);
    QDoubleSpinBox *editor() const { return m_editor; }
signals:
    void notice(const QString &message);
    void coordinate(QPointF metres);
    void cameraPlaced(QPointF eye,QPointF target);
    void sketchReady(const QPolygonF &points);
    void sketchCanceled();
    void openingEdit(OpeningRef reference,const QJsonObject &value);
protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    QPointF snap(QPointF position, Qt::KeyboardModifiers modifiers);
    void paintConstructionAxes(QPainter &painter) const;
    void curvePrompt();
    QJsonObject curveCandidate(QPointF pointer) const;
    QPointF snapCurve(QPointF position, Qt::KeyboardModifiers modifiers);
    void curveClick(QPointF position, Qt::KeyboardModifiers modifiers);
    void paintCurves(QPainter &painter);
    void refreshCurves();
    void paintGrid(QPainter &painter) const;
    void paintRoom(QPainter &painter);
    void paintRulers(QPainter &painter) const;
    void paintItem(QPainter &painter, const QJsonObject &item, bool preview = false);
    void paintDimension(QPainter &painter, QLineF edge, QPointF offset, const QString &label, int wall);
    int nearestWall(QPointF at) const;
    int partitionAt(QPointF at) const;
    void editDimension(int wall);
    void finishSketch();
    void dragPreview(const QMimeData *data, QPointF position,bool precision);
    Document &m_document;
    double m_scale = 100.0;
    QPointF m_centre, m_pointer, m_last, m_press, m_moveOffset;
    bool m_cameraPlacement=false;
    std::optional<QPointF> m_cameraOrigin;
    bool m_fit = true, m_grid = true, m_drawing = false, m_panning = false, m_moving = false;
    bool m_panMoved=false;
    bool m_waitForRelease=false;
    bool m_dragCatalog = false, m_partition = false, m_profileTool = false, m_placingCad = false;
    int m_wall = -1, m_openingTool = -1;
    DoorCheck m_doorCheck;
    PassageCheck m_passage;
    QPolygonF m_sketch;
    QHash<int,QRectF> m_labels;
    QJsonObject m_preview,m_roomPreview;
    QDoubleSpinBox *m_editor = nullptr;
    std::optional<drafting::Hit> m_snap;
    std::optional<datums::Hit> m_datumSnap;
    bool m_datumsVisible=true;
    QString m_curveTool,m_curveSnapName,m_curveError;
    QPolygonF m_curvePoints;
    std::optional<QPointF> m_curveSnap;
    QJsonArray m_curveRender;
    QRectF m_curveBounds;
};
}
