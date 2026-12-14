#pragma once
#include "document.hpp"
#include "view_mode.hpp"
#include <QMainWindow>
#include <QElapsedTimer>
#include <QLockFile>
#include <QSet>
#include <QTemporaryDir>
#include <memory>

class QAction;
class QComboBox;
class QCheckBox;
class QDockWidget;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QMenu;
class QListWidget;
class QStackedWidget;
class QToolBar;
class QTabBar;
class QTreeWidget;
class QTreeWidgetItem;
class QTabWidget;
class QPushButton;
class QTimer;
class QProcess;
class QFileSystemWatcher;

namespace kriv {
class CatalogList;
class Plan;
class Viewport;
class FinalRenderDialog;
class LightGraphEditor;
class Window final : public QMainWindow {
    Q_OBJECT
public:
    explicit Window(QWidget *parent=nullptr);
    ~Window() override;
    void enableRecovery();
    void restoreWorkspace();
    void showWelcome();
    bool openPath(const QString &path);
    bool savePath(const QString &path);
    void setViewMode(ViewMode mode);
    ViewMode viewMode() const {return m_mode;}
    Document &document() {return m_document;}
    Plan *plan() const {return m_plan;}
    Viewport *viewport() const {return m_viewport;}
    QWidget *shadingControls() const {return m_shadingControls;}
    QAction *drawAction() const {return m_drawAction;}
    QAction *partitionAction() const {return m_partitionAction;}
    QDockWidget *libraryDock() const {return m_library;}
    QDockWidget *propertiesDock() const {return m_properties;}
    QListWidget *libraryList() const;
    void setSummary();
    qint64 lastOpenMs() const {return m_lastOpenMs;}
    qint64 lastSaveMs() const {return m_lastSaveMs;}
protected:
    void paintEvent(QPaintEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *,QEvent *) override;
signals:
    void startupDefaultsRequested();

private:
    void applyUserPreferences();
    bool m_rememberWorkspace=false;
    void showWorkbench();
    bool canReplace();
    void writeRecovery();
    void removeRecovery();
    bool save(bool choosePath=false);
    void openDialog();
    void actions();
    void buildWorkspaceShell();
    void updateWorkspacePresentation();
    void syncPlannerActions();
    void arrangeEditorHeader();
    void buildLibrary();
    void openFurnitureLibrary();
    bool openFurnitureLibraryPath(const QString &path,QWidget *source=nullptr);
    void openLibraryStudio();
    void updatePlacementWarning();
    void buildProperties();
    void previewSceneLighting();
    void useWindowLight(bool enabled);
    void buildOutliner();
    void rebuildOutliner();
    void syncOutliner();
    void filterSceneTree();
    QString objectLabel(const QJsonObject &item) const;
    void updateProperties();
    void editOpening(OpeningRef ref,const QJsonObject &opening);
    void importFurniture();
    void exportBlender();
    void renderImage();
    void showDoorSweep();
    void showWalkable();
    void toggleGraph(const QString &domain);
    void openLightGraph();
    void openObjectGraph(const QString &domain);
    void editSection();
    void transformFurniture();
    void assignMeasurement();
    void addCadActions(QMenu *file,QMenu *insert);
    void addDraftingActions(QMenu *insert);
    void editDraftingEntity();
    void extrudeProfile();
    void editCadHole(int index=-1);
    void editSketchConstraints();
    void editSelectedFeature();
    void openStep();
    void writeStep();
    QWidget *buildCadProperties();
    void refreshCadProperties(const QJsonObject &item);
    void newProject();
    void startSketch(bool partition);
    Document m_document;
    ViewMode m_mode=ViewMode::Plan,m_last3D=ViewMode::Solid,m_compareView=ViewMode::Solid;
    Plan *m_plan=nullptr;
    Viewport *m_viewport=nullptr;
    FinalRenderDialog *m_finalRender=nullptr;
    QStackedWidget *m_stack=nullptr;
    QToolBar *m_toolbar=nullptr;
    QWidget *m_editorHeader=nullptr,*m_policyHeader=nullptr;
    QTabBar *m_workspaces=nullptr;
    QComboBox *m_editorMode=nullptr;
    QWidget *m_viewportPage=nullptr,*m_shadingControls=nullptr,*m_editorHeaderGroup=nullptr;
    QVector<QAction *> m_modes;
    QAction *m_swapView=nullptr;
    QDockWidget *m_library=nullptr,*m_properties=nullptr,*m_outliner=nullptr;
    QTreeWidget *m_sceneTree=nullptr;
    QString m_sceneQuery;
    QSet<QTreeWidgetItem *> m_hiddenSceneGroups;
    QTreeWidgetItem *m_roomBranch=nullptr,*m_furnitureBranch=nullptr,*m_bodyBranch=nullptr,*m_viewsBranch=nullptr,*m_draftBranch=nullptr;
    QAction *m_constraintsAction=nullptr;
    QWidget *m_cadPane=nullptr;
    QTreeWidget *m_features=nullptr;
    QFormLayout *m_cadForm=nullptr;
    QLabel *m_cadStats=nullptr;
    QHash<QString,QDoubleSpinBox *> m_cadFields;
    QPushButton *m_featureEditButton=nullptr,*m_cadPlacementButton=nullptr;
    QAction *m_cadPlacementAction=nullptr;
    QAction *m_extrudeAction=nullptr,*m_holeAction=nullptr,*m_stepExport=nullptr;
    QTabWidget *m_propertiesTabs=nullptr;
    QString m_inspectedId;
    QJsonArray m_outlinerItems;
    QLabel *m_roomMetrics=nullptr;
    QHash<QString,QDoubleSpinBox *> m_transformFields;
    QCheckBox *m_lightSwitch=nullptr;
    QWidget *m_materialPane=nullptr;
    QLineEdit *m_materialTint=nullptr;
    QPushButton *m_materialSwatch=nullptr;
    QJsonObject m_finishSample;
    bool m_hasFinishSample=false;
    QDoubleSpinBox *m_materialRoughness=nullptr;
    QPushButton *m_materialReset=nullptr;
    CatalogList *m_catalog=nullptr;
    QComboBox *m_catalogCategory=nullptr;
    QLabel *m_placementWarning=nullptr;
    QLabel *m_summary=nullptr,*m_coordinate=nullptr,*m_objectCount=nullptr;
    QLabel *m_inspectorName=nullptr,*m_inspectorDetails=nullptr;
    QDoubleSpinBox *m_thickness=nullptr;
    QComboBox *m_lighting=nullptr;
    QAction *m_selectAction=nullptr,*m_drawAction=nullptr,*m_partitionAction=nullptr;
    QTimer *m_recoveryTimer=nullptr;
    QString m_recoveryPath;
    std::unique_ptr<QLockFile> m_recoveryLock;
    LightGraphEditor *m_lightEditor=nullptr;
    QByteArray m_beforeFocus;
    bool m_restoreTools=false;
    qint64 m_lastOpenMs=0,m_lastSaveMs=0;
};

int runWorkspaceSmoke(Window &window,const QString &evidence);
int runSmoke(Window &window,const QString &evidence);
int runRenderSmoke(Window &window,const QString &evidence);
int runObjectGraphSmoke(Window &window,const QString &evidence);
int runLightGraphSmoke(Window &window,const QString &evidence);
int runCadSmoke(Window &window,const QString &evidence);
int runSketchSmoke(Window &window,const QString &evidence);
int runWallPaintSmoke(Window &window,const QString &evidence);
int runCadcraftSmoke(Window &window,const QString &evidence);
}
