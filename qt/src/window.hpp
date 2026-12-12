#pragma once
#include "document.hpp"
#include <QMainWindow>
#include <QElapsedTimer>

class QAction;
class QComboBox;
class QDockWidget;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QStackedWidget;
class QToolBar;

namespace kriv {
class Plan;
class Viewport;
enum class ViewMode { Plan, Solid, Rendered };
class Window final : public QMainWindow {
    Q_OBJECT
public:
    explicit Window(QWidget *parent=nullptr);
    bool openPath(const QString &path);
    bool savePath(const QString &path);
    void setViewMode(ViewMode mode);
    ViewMode viewMode() const {return m_mode;}
    Document &document() {return m_document;}
    Plan *plan() const {return m_plan;}
    Viewport *viewport() const {return m_viewport;}
    QComboBox *viewSwitch() const {return m_viewSwitch;}
    QAction *drawAction() const {return m_drawAction;}
    QAction *partitionAction() const {return m_partitionAction;}
    QDockWidget *libraryDock() const {return m_library;}
    QDockWidget *propertiesDock() const {return m_properties;}
    QListWidget *libraryList() const {return m_catalog;}
    void setSummary();
    qint64 lastOpenMs() const {return m_lastOpenMs;}
    qint64 lastSaveMs() const {return m_lastSaveMs;}
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    bool canReplace();
    bool save(bool choosePath=false);
    void openDialog();
    void actions();
    void buildLibrary();
    void buildProperties();
    void updateProperties();
    void startSketch(bool partition);
    Document m_document;
    ViewMode m_mode=ViewMode::Plan;
    Plan *m_plan=nullptr;
    Viewport *m_viewport=nullptr;
    QStackedWidget *m_stack=nullptr;
    QToolBar *m_toolbar=nullptr;
    QComboBox *m_viewSwitch=nullptr;
    QDockWidget *m_library=nullptr,*m_properties=nullptr;
    QListWidget *m_catalog=nullptr;
    QLabel *m_summary=nullptr,*m_coordinate=nullptr;
    QLabel *m_inspectorName=nullptr,*m_inspectorDetails=nullptr;
    QDoubleSpinBox *m_thickness=nullptr;
    QComboBox *m_lighting=nullptr;
    QAction *m_selectAction=nullptr,*m_drawAction=nullptr,*m_partitionAction=nullptr;
    qint64 m_lastOpenMs=0,m_lastSaveMs=0;
};

int runSmoke(Window &window,const QString &evidence);
}
