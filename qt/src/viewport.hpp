#pragma once
#include "document.hpp"
#include "cycles_scene.hpp"
#include "glb.hpp"
#include "view_mode.hpp"
#include "wall_paint.hpp"
#include <QElapsedTimer>
#include <QMenu>
#include <QMatrix4x4>
#include <QVector4D>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <optional>
#include <functional>
#include <QSet>

class QLabel;
class QTimer;
class QMimeData;
class QPainter;
namespace kriv {
struct MaterialRun { int first,count,surface; };
struct Batch {
    int first,count;
    QLineF wall={};
    bool exterior=false;
    QString object={};
    QVector3D minimum={},maximum={};
    QVector<MaterialRun> runs={};
    QVector<int> ceilingCaps={};
    int paintWall=-1;
    QHash<int,int> paintSides={};
    std::optional<OpeningRef> door={};
    QVector4D timber={};
};
class ViewNavigation;
class ViewFeedback;
class Viewport final : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit Viewport(Document &document,QWidget *parent=nullptr);
    ~Viewport() override;
    void setShading(ViewMode mode);
    void showGrid(bool enabled) {m_showGrid=enabled;update();}
    bool gridVisible() const {return m_showGrid;}
    // A temporary shoot may move the eye or lens. Returning to the editor
    // restores the entire working view without adding a document edit.
    std::function<void()> workingCamera();
    bool flyCameraActive() const {return bool(m_flyRestore);}
    bool startFlyCamera();
    void finishFlyCamera(bool accept=true);
    QImage quickPhoto(QSize target,int lighting,int style,double exposureTrim);
    void axisView(int axis,int sign);
    void isometricView();
    void orbitBy(QPointF delta);
    void cancelInteraction() { clearGesture(); }
    void setInteractionTool(int tool) {clearGesture();m_interactionTool=tool;setFocus();}
    int interactionTool() const {return m_interactionTool;}
    void startMove(int axis=-1);
    void startDuplicate();
    bool wheelFurniture() const;
    void startFurniturePreview(bool quarter);
    void openTransformWheel(QAction *,QAction *,QAction *,QWidget *canvas=nullptr);
    bool orthographic() const {return m_orthographic;}
    QVector3D viewDirection() const {return (m_eye-m_target).normalized();}
    QMatrix4x4 cameraView() const;
    void setPlannerGestures(bool reveal,bool rotate,double step){
        m_seeThrough=reveal;m_wheelRotate=rotate;m_wheelDegrees=step;
        m_hoverSubject.clear();update();
    }
    bool holdingItem() const { return !m_grabbed.isEmpty(); }
    int moveAxis() const { return m_moveAxis; }
    QJsonObject placementPreview() const {return m_preview;}
    const QVector<QJsonObject> &rowPreview() const {return m_rowCopies;}
    static QPointF mountAnchor(const QJsonObject &item);
    QJsonObject withMountAnchor(const QJsonObject &item,QPointF request) const;
    void fit();
    void frameSelection();
    void objectContextAt(const QString &id,QPoint globalPoint);
    void frameCatalogueItem();
    static QVector<Vertex> builtinGeometry(const QString &kind);
    static QImage builtinPortrait(const QString &kind);
    enum WallMode { ByAngle, AllWalls, Section };
    WallMode wallMode() const { return m_wallMode; }
    void setWallMode(WallMode mode);
    void toggleSection(){setWallMode(m_wallMode==Section?m_beforeSection:Section);}
    void setSectionView(int axis,double coordinate,bool reverse=false);
    void resetSection(int axis);
    bool sectionAtSelection();
    int sectionAxis() const {return m_cutAxis;}
    double sectionYaw() const {return m_cutYaw;}
    double sectionTilt() const {return m_cutTilt;}
    void rotateSection(double yaw,double tilt);
    void flipSection();
    void shiftSection(double coordinate);
    double sectionOffset() const {return m_cutOffset;}
    bool sectionReversed() const {return m_cutReverse;}
    QPointF sectionHandle() const;
    bool sectionHandlesVisible() const { return m_showCutHandles; }
    void showSectionHandles(bool show);
    void setManualHide(int wall,bool hidden);
    bool manuallyHidden(int wall) const {return m_manualWalls.contains(wall);}
    bool wallOmitted(int index) const;
    QStringList focusRooms() const;
    int focusIndex() const {return m_focusRoom;}
    void focusRoom(int index);
    void eyeLevel(double height=1.25);
    bool placeCamera(QPointF eye,QPointF target,double height=1.25);
    bool insideCamera() const {return m_insideCamera;}
    PhotoCamera photoCamera() const { return m_photoCamera; }
    bool saveCameraView();
    bool recallCameraView();
    bool setPhotoCamera(const PhotoCamera &camera);
    double focusDistance() const;
    double lookExposure(bool overrideStyle) const {
        const auto look=m_document.room().value("windowLook").toObject();
        return look.isEmpty()?(overrideStyle?1.35:1.):1.+look.value("exposure").toDouble();
    }
    bool interiorLighting() const { return m_document.room().value("renderStyle").toString()=="interior"; }
    bool ready() const { return m_ready; }
    QString documentPath() const { return m_document.path(); }
    QString gpu() const { return m_gpu; }
    double cpuPaintMs() const { return m_cpuPaintMs; }
    qsizetype vertexCount() const { return m_vertices.size(); }
    QVector3D cameraPosition() const { return m_eye; }
    QPointF project(QVector3D v) const;
    bool exportBlender(const QString &path,QString *error);
    bool exportCycles(const QString &path,const QSize &size,QString *error,int style=0,bool ceiling=false,int lighting=-1);
    void setWallPainting(bool enabled);
    void showWallPalette();
    void openWallCanvas();
    QWidget *createWallPresets(QWidget *parent);
signals:
    void wallViewChanged();
    void flyCameraChanged(bool active);
    void paintHint(const QString &message);
    void supportHint(const QString &message);
    void lightHint(const QString &message);
    void notice(const QString &message);
protected:
    bool event(QEvent *) override;
    void initializeGL() override;
    void resizeEvent(QResizeEvent *) override;
    void paintGL() override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void keyReleaseEvent(QKeyEvent *) override;
    bool refreshPlacementModifier(int key,bool down);
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    bool exportScene(const QString &path,QString *error,const QSize &cyclesSize={},int style=0,bool ceiling=false,int lighting=-1);
    void rebuild();
    void drawGrid();
    QJsonObject surfacePreview(QJsonObject item,QPointF screen);
    bool surfaceContact(const QJsonObject &item,const Batch &batch) const;
    void addRowMenu(QMenu *menu);
    void paintRowGuide(QPainter &painter) const;
    QJsonObject m_rowSeed;
    QVector<QJsonObject> m_rowCopies;
    void commitMove();
    bool m_turning=false,m_duplicate=false;
    QPointF m_turnCenter;
    int m_handle=-1;
    bool m_contextPending=false;
    bool handlesAvailable() const;
    QVector3D handlePivot() const;
    bool beginHandle(QPointF);
    void dragHandle(QPointF);
    void contextAt(QPointF);
    QPointF turnPivot() const;
    void paintDial(QPainter &);
    bool startTurn(QPointF);
    void turnTo(QPointF,Qt::KeyboardModifiers);
    void initializeShadow();
    void pruneTextures();
    GLuint textureFor(const SurfaceTexture &texture);
    void drawScene(bool shadow,const QString &marked={},const QHash<QString,int> *receivers=nullptr,int markedWall=-1);
    void drawSelectionOutline(const QString &marked,int markedWall);
    double sceneSpan() const;
    bool hidden(const Batch &batch) const;
    bool editorHidden(const Batch &batch) const;
    void syncRoomView(bool replaced);
    void updateSightLines();
    QRectF sectionBounds() const;
    QVector4D editorClip() const;
    void dragSection(QPointF point);
    QVector3D cutNormal() const;
    QVector3D cutPivot() const;
    QVector3D cutCentre() const;
    QPointF normalScreen() const;
    QPainterPath sectionArc(bool tilt) const;
    bool startSectionGesture(QPointF at);
    void paintSection(QPainter &painter) const;
    struct RoomFocus {QString title; QVector<QPointF> targets;};
    QVector<RoomFocus> m_rooms;
    QJsonObject m_layoutKey;
    QSet<int> m_manualWalls,m_obstacles;
    QString m_hoverSubject;
    bool m_wheelRotate=true,m_seeThrough=true;
    double m_wheelDegrees=15;
    QElapsedTimer m_hoverTime,m_flash;
    QPointF m_flashAt;
    bool m_flashOn=false;
    void dismissLightFeedback();
    bool movesOnFloor(const QJsonObject &item) const;
    void hoverThroughPartition(QPointF screen);
    int m_focusRoom=-1;
    WallMode m_wallMode=ByAngle,m_beforeSection=ByAngle;
    int m_cutAxis=0;
    double m_cutOffset=0,m_dragStart=0;
    bool m_cutReverse=false,m_cutSet=false,m_showCutHandles=true;
    int m_dragCut=0;
    double m_cutYaw=0,m_cutTilt=0,m_startYaw=0,m_startTilt=0;
    QVector3D m_startPivot;
    QPointF m_dragOrigin,m_cutScreenAxis;
    friend class ViewFeedback;
    void paintSelection(QPainter &painter);
    struct Ray { QVector3D origin, direction; };
    std::optional<Ray> rayAt(QPointF screen) const;
    std::optional<QPointF> floorPoint(QPointF screen,float level=0) const;
    struct SurfaceHit { const Batch *batch; int triangle; QVector3D point; };
    struct MountGuide { QVector3D pin,normal; QSizeF pad; };
    std::optional<MountGuide> m_mountGuide;
    std::optional<double> m_mountGap;
    std::optional<QRectF> m_mountPad;
    QVector<QRectF> m_mountBands;
    QRectF mountPad(const QJsonObject &item);
    double previewGap() const;
    std::optional<QJsonObject> mountPreview(const std::optional<SurfaceHit> &,const QJsonObject &,QPointF screen);
    QJsonObject mountAt(const Batch &,const QJsonObject &,QVector3D pin,QVector3D normal,bool retained=false);
    void paintMountGuide(QPainter &painter,bool valid) const;
    enum class PickLayer { Scene, BehindWalls, Walls };
    std::optional<SurfaceHit> pick(QPointF screen,const QString &ignore={},PickLayer layer=PickLayer::Scene) const;
    friend class WallCanvas;
    void ensureWallPalette();
    void paletteAt(QPoint cursor);
    void commitBrush(const QJsonArray &points);
    void cancelDot(){++m_dotGeneration;m_dotPending=false;}
    bool m_dotPending=false;
    quint64 m_dotGeneration=0;
    void sampleWallStroke(QPointF screen);
    void clearGesture();
    bool directLight(const QString &id) const;
    void previewFurniture(const QMimeData *mime,QPointF screen,Qt::KeyboardModifiers modifiers);
    QString m_replacingId;
    QHash<QString,QJsonObject> m_replacementPoses;
    Document &m_document;
    QHash<QString,QVector<Vertex>> m_catalog;
    QHash<QString,QVector<GlbRoot>> m_imported;
    QJsonObject m_assets;
    QVector<Vertex> m_vertices;
    QVector<Batch> m_batches;
    QVector<SurfaceMaterial> m_surfaces;
    QHash<qint64,GLuint> m_textures;
    // A separate transient mesh never participates in picking, saving or export.
    QVector<Vertex> m_carriedMesh;
    QVector<SurfaceMaterial> m_carriedSurfaces;
    QVector<MaterialRun> m_carriedRuns;
    bool m_carriedDirty=false,m_carriedHung=false;
    void prepareCarry(const QMimeData &data);
    void releaseCarry();
    QOpenGLBuffer m_carriedBuffer;
    QOpenGLVertexArrayObject m_carriedArray;
    QOpenGLBuffer m_buffer,m_gridBuffer;
    QOpenGLVertexArrayObject m_array,m_gridArray;
    QOpenGLShaderProgram m_program,m_depth,m_gridProgram;
    GLuint m_shadowFramebuffer=0,m_shadowTexture=0;
    QString m_gpu;
    ViewMode m_shading=ViewMode::Solid;
    bool m_ready=false,m_uploaded=false,m_orbit=false,m_panning=false;
    double m_frameSpan=0;
    double m_yaw=.64,m_pitch=.54,m_zoom=1.0,m_cpuPaintMs=0.0;
    QMatrix4x4 m_projection;
    QVector3D m_eye,m_target;
    PhotoCamera m_photoCamera;
    int m_photoLight=-1,m_photoStyle=0;
    double m_photoAspect=0,m_photoTrim=0;
    bool m_eyeLevel=false,m_insideCamera=false;
    std::function<void()> m_flyRestore;
    QElapsedTimer m_flyClock;
    QSet<int> m_flyKeys;
    QPointF m_flyPointer;
    QTimer *m_flyTimer=nullptr;
    QLabel *m_flyHint=nullptr;
    float m_flySpeed=1.8;
    bool m_flyWarp=false;
    void tickFlyCamera();
    void refreshFlyHint();
    QVector3D m_insidePosition;
    QPointF m_last,m_press,m_grabOffset;
    QString m_grabbed,m_lightPress;
    std::optional<OpeningRef> m_pressedDoor;
    float m_support=0;
    bool m_moving=false,m_modalMove=false,m_quarterTurn=false,m_surfaceMove=false;
    bool m_showGrid=true,m_orthographic=false,m_catalogueOnly=false;
    int m_moveAxis=-1,m_interactionTool=0;
    QJsonObject m_grabOriginal;
    QVector3D m_grabPoint;
    bool m_precision=false,m_hangRug=false;
    QString m_supportName;
    ViewNavigation *m_navigation=nullptr;
    QWidget *m_feedback=nullptr;
    QJsonObject m_preview;
    QHash<QByteArray,SurfaceMaterial> m_wallMaterials,m_artwork;
    WallFace m_wallFace;
    void refreshPaintHint();
    QJsonArray m_stroke;
    QPainterPath m_strokePreview;
    QColor m_paintColor="#607d87";
    double m_brushDiameter=.08,m_brushOpacity=1;
    bool m_wallPainting=false,m_painting=false,m_breakStroke=false;
    QWidget *m_wallPalette=nullptr;
};
}
