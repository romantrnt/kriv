#include "window.hpp"
#include "light_graph_editor.hpp"
#include <QStatusBar>
#include <QTimer>

namespace kriv {
Window::~Window()=default;
void Window::openLightGraph() {
    if (!m_lightEditor) {
        m_lightEditor=new LightGraphEditor(m_document,this);
        addDockWidget(Qt::BottomDockWidgetArea,m_lightEditor);
        resizeDocks({m_lightEditor},{480},Qt::Vertical);
    }
    setViewMode(ViewMode::Rendered);
    m_lightEditor->show();m_lightEditor->raise();
    QTimer::singleShot(0,m_lightEditor,&LightGraphEditor::frameGraph);
    statusBar()->showMessage(tr("Lighting nodes apply to Scene light and final rendering. Undo restores the previous graph."),6500);
}
}
