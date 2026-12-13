#include "window.hpp"
#include "viewport.hpp"
#include "light_graph_editor.hpp"
#include <QStatusBar>
#include <QTimer>
#include <QTabWidget>
#include <QAction>
#include <QToolButton>

namespace kriv {
Window::~Window()=default;
void Window::toggleGraph(const QString &domain) {
    const auto *tabs=m_lightEditor?m_lightEditor->findChild<QTabWidget *>("node-domains"):nullptr;
    if(tabs && m_lightEditor->isVisible() && tabs->currentIndex()==(domain=="material"?1:domain=="geometry"?2:0)) {
        m_lightEditor->hide();
        m_viewport->setFocus();
    } else if(domain=="lighting")openLightGraph();
    else openObjectGraph(domain);
}
void Window::openLightGraph() {
    const bool firstOpen=!m_lightEditor;
    if (!m_lightEditor) {
        m_lightEditor=new LightGraphEditor(m_document,this);
        connect(m_lightEditor,&LightGraphEditor::frameObjectRequested,m_viewport,&Viewport::frameSelection);
        addDockWidget(Qt::BottomDockWidgetArea,m_lightEditor);
        auto *tabs=m_lightEditor->findChild<QTabWidget *>("node-domains");
        auto sync=[this,tabs]{
            int index=0;
            for(const auto *id:{"open-light-graph","open-material-graph","open-geometry-graph"}) {
                auto *entry=findChild<QAction *>(id);
                entry->setChecked(m_lightEditor->isVisible() && tabs->currentIndex()==index);
                ++index;
            }
        };
        connect(tabs,&QTabWidget::currentChanged,this,sync);
        connect(m_lightEditor,&QDockWidget::visibilityChanged,this,sync);
        for(auto *button:tabs->findChildren<QToolButton *>("close-node-editor"))
            connect(button,&QToolButton::clicked,this,[this]{m_lightEditor->hide();m_viewport->setFocus();});
        resizeDocks({m_lightEditor},{qBound(280,height()*42/100,480)},Qt::Vertical);
    }
    setCorner(Qt::BottomRightCorner,Qt::RightDockWidgetArea);
    setCorner(Qt::TopRightCorner,Qt::RightDockWidgetArea);
    m_outliner->show();m_properties->show();
    if(firstOpen){resizeDocks({m_properties},{260},Qt::Horizontal);resizeDocks({m_outliner,m_properties},{220,620},Qt::Vertical);}
    setViewMode(ViewMode::Rendered);
    m_lightEditor->showDomain("lighting");
    m_lightEditor->show();m_lightEditor->raise();
    QTimer::singleShot(0,m_lightEditor,&LightGraphEditor::frameGraph);
    statusBar()->showMessage(tr("Lighting graph active."),6500);
}
void Window::openObjectGraph(const QString &domain) {openLightGraph();m_lightEditor->showDomain(domain);statusBar()->showMessage(tr("Object nodes apply to the selected target, export and final rendering."),5000);}
}
