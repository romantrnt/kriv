#include "window.hpp"
#include "viewport.hpp"
#include "light_graph_editor.hpp"
#include <QStatusBar>
#include <QTimer>

namespace kriv {
Window::~Window()=default;
void Window::openLightGraph() {
    const bool firstOpen=!m_lightEditor;
    if (!m_lightEditor) {
        m_lightEditor=new LightGraphEditor(m_document,this);
        connect(m_lightEditor,&LightGraphEditor::frameObjectRequested,m_viewport,&Viewport::frameSelection);
        addDockWidget(Qt::BottomDockWidgetArea,m_lightEditor);
        resizeDocks({m_lightEditor},{480},Qt::Vertical);
    }
    setCorner(Qt::BottomRightCorner,Qt::RightDockWidgetArea);
    setCorner(Qt::TopRightCorner,Qt::RightDockWidgetArea);
    m_outliner->show();m_properties->show();
    if(firstOpen){resizeDocks({m_properties},{260},Qt::Horizontal);resizeDocks({m_outliner,m_properties},{220,620},Qt::Vertical);}
    setViewMode(ViewMode::Rendered);
    m_lightEditor->showDomain("lighting");
    m_lightEditor->show();m_lightEditor->raise();
    QTimer::singleShot(0,m_lightEditor,&LightGraphEditor::frameGraph);
    statusBar()->showMessage(tr("Lighting nodes apply to Scene light and final rendering. Undo restores the previous graph."),6500);
}
void Window::openObjectGraph(const QString &domain) {openLightGraph();m_lightEditor->showDomain(domain);statusBar()->showMessage(tr("Object nodes apply to the selected target, export and final rendering."),5000);}
}
