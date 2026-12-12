#include "window.hpp"
#include "light_graph.hpp"
#include "viewport.hpp"
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QMessageBox>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>

namespace kriv {
namespace {
bool writeFile(const QString &path,const QByteArray &bytes) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size() && file.commit();
}
}
Window::~Window() {
    if (m_blender && m_blender->state()!=QProcess::NotRunning) {
        m_blender->disconnect(this);
        m_blender->terminate();
        if (!m_blender->waitForFinished(600)) {
            m_blender->kill();
            m_blender->waitForFinished(600);
        }
    }
}
void Window::openLightGraph() {
    if (m_blender && m_blender->state()!=QProcess::NotRunning) {
        statusBar()->showMessage("The lighting graph is open in Blender. In its Node menu, choose Apply to kriv.",8500);
        return;
    }
    auto blender=qEnvironmentVariable("KRIV_BLENDER");
    QSettings settings;
    if (blender.isEmpty()) blender=settings.value("blenderExecutable").toString();
    if (blender.isEmpty()) blender=QStandardPaths::findExecutable("blender");
    if (!QFileInfo(blender).isExecutable()) {
        blender=QFileDialog::getOpenFileName(this,"Select an installed Blender executable");
        if (blender.isEmpty()) return;
        if (!QFileInfo(blender).isExecutable()) {
            QMessageBox::warning(this,"Lighting graph","Choose an executable Blender installation.");
            return;
        }
        settings.setValue("blenderExecutable",blender);
    }

    m_graphDirectory=std::make_unique<QTemporaryDir>();
    if (!m_graphDirectory->isValid()) {
        QMessageBox::warning(this,"Lighting graph","Unable to create the Blender exchange directory.");
        return;
    }
    auto file=[this](const QString &name){ return m_graphDirectory->filePath(name); };
    QFile resource(":/assets/edit_light_in_blender.py");
    auto graph=m_document.room().value("lightGraph").toObject();
    if (!validLightGraph(graph)) graph=defaultLightGraph();
    const auto request=QJsonDocument(graph).toJson(QJsonDocument::Compact);
    QString error;
    if (!resource.open(QIODevice::ReadOnly) || !writeFile(file("edit.py"),resource.readAll()) ||
        !writeFile(file("request.json"),request) || !m_viewport->exportBlender(file("room.glb"),&error)) {
        QMessageBox::warning(this,"Lighting graph",error.isEmpty()?"Unable to prepare the Blender scene.":error);
        return;
    }
    if (!m_blender) {
        m_blender=new QProcess(this);
        m_blender->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_blender,&QProcess::readyRead,this,[this] {
            m_blenderOutput.append(m_blender->readAll());
            m_blenderOutput=m_blenderOutput.right(8192);
        });
        connect(m_blender,&QProcess::errorOccurred,this,[this](QProcess::ProcessError status) {
            if (status==QProcess::FailedToStart)
                statusBar()->showMessage("Blender could not start. Check the executable path.",8500);
        });
        connect(m_blender,&QProcess::finished,this,[this](int code,QProcess::ExitStatus status) {
            if (m_graphWatching) receiveLightGraph();
            m_graphWatching=false;
            if (code!=0 || status!=QProcess::NormalExit) {
                qWarning().noquote()<<"Blender lighting editor exited:"<<code<<m_blenderOutput;
                statusBar()->showMessage("The Blender editor exited before completing the exchange.",8500);
            }
        });
        m_graphWatcher=new QFileSystemWatcher(this);
        connect(m_graphWatcher,&QFileSystemWatcher::directoryChanged,this,[this] { receiveLightGraph(); });
    }
    const auto previous=m_graphWatcher->directories();
    if (!previous.isEmpty()) m_graphWatcher->removePaths(previous);
    m_graphWatcher->addPath(m_graphDirectory->path());
    m_graphWatching=true;
    m_lastGraphPacket.clear();
    m_expectedGraph=m_document.room().value("lightGraph").toObject();
    m_blenderOutput.clear();
    m_blender->setProgram(blender);
    m_blender->setArguments({"--factory-startup","--disable-autoexec","--python-exit-code","7","--python",file("edit.py"),"--",
                             "--input",file("room.glb"),"--request",file("request.json"),"--response",file("response.json")});
    m_blender->start();
    statusBar()->showMessage("Starting Blender. In the Shader Editor choose Node → Apply to kriv.",8500);
}
void Window::receiveLightGraph() {
    if (!m_graphWatching || !m_graphDirectory) return;
    QFile response(m_graphDirectory->filePath("response.json"));
    if (!response.open(QIODevice::ReadOnly) || response.size()>120000) return;
    const auto payload=response.readAll();
    if (payload==m_lastGraphPacket) return;
    m_lastGraphPacket=payload;
    const auto packet=QJsonDocument::fromJson(payload).object();
    const auto graph=packet.value("graph").toObject();
    if (m_document.room().value("lightGraph").toObject()!=m_expectedGraph) {
        statusBar()->showMessage("The room's light graph changed. Close and reopen the Blender editor to apply again.",8500);
        return;
    }
    if (m_document.setLightGraph(graph)) {
        m_expectedGraph=graph;
        statusBar()->showMessage("Applied Blender lighting graph. Undo restores the previous light.",8500);
    } else {
        statusBar()->showMessage("The Blender light graph could not be applied.",8500);
    }
}
}
