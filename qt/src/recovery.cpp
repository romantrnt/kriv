#include "user_settings.hpp"
#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QDir>
#include <QDateTime>
#include <QLocale>
#include <QPushButton>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QMessageBox>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QUuid>

namespace kriv {
constexpr qint64 recoveryLimit=40'000'000+96; // Allow the snapshot identity alongside the document.
void Window::enableRecovery() {
    const auto root=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/recovery";
    if (!QDir().mkpath(root)) {
        statusBar()->showMessage("The recovery directory could not be created.",6000);
        return;
    }
    QDir dir(root);
    const bool requestedDocument=!m_document.path().isEmpty();
    const auto files=dir.entryInfoList({"*.kriv"},QDir::Files,QDir::Time);
    for (const auto &file : files) {
        auto lock=std::make_unique<QLockFile>(file.filePath()+".lock");
        lock->setStaleLockTime(0);
        if (!lock->tryLock(0)) continue;
        QFile savedSnapshot(file.filePath());
        if (!savedSnapshot.open(QIODevice::ReadOnly) || savedSnapshot.size()>recoveryLimit) continue;
        const auto snapshot=QJsonDocument::fromJson(savedSnapshot.readAll()).object();
        savedSnapshot.close();
        if (snapshot.isEmpty() || (requestedDocument && !m_document.matchesRecovery(snapshot))) continue;
        QMessageBox choice(QMessageBox::Question,"Recover room",requestedDocument?
                           "This room has unsaved edits from a previous session.":
                           "A room has unsaved edits from a previous session.",
                           QMessageBox::NoButton,this);
        choice.setInformativeText(QLocale().toString(file.lastModified().toLocalTime(),QLocale::ShortFormat));
        auto *restore=choice.addButton("Restore as unsaved copy",QMessageBox::AcceptRole);
        auto *remove=choice.addButton("Discard recovery",QMessageBox::DestructiveRole);
        choice.addButton("Later",QMessageBox::RejectRole);
        choice.exec();
        if (choice.clickedButton()==remove) {
            if (!QFile::remove(file.filePath())) statusBar()->showMessage("Could not discard the recovery file.",6500);
        } else if (choice.clickedButton()==restore) {
            QString error;
            if (m_document.recover(snapshot,&error)) {
                m_recoveryPath=file.filePath();
                m_recoveryLock=std::move(lock);
                m_plan->fit(); m_viewport->fit();
                statusBar()->showMessage("Recovered as an unsaved copy. Save to choose a destination.",8500);
            } else {
                QMessageBox::warning(this,"Recover room",error);
            }
        }
        break;
    }
    if (m_recoveryPath.isEmpty()) {
        m_recoveryPath=dir.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces)+".kriv");
        m_recoveryLock=std::make_unique<QLockFile>(m_recoveryPath+".lock");
        m_recoveryLock->setStaleLockTime(0);
        if (!m_recoveryLock->tryLock(0)) { m_recoveryPath.clear(); return; }
    }
    m_recoveryTimer=new QTimer(this);
    m_recoveryTimer->setObjectName("recovery-timer");
    m_recoveryTimer->setSingleShot(true);
    m_recoveryTimer->setInterval(int(preferenceNumber("recovery/idleMs",250,60000)));
    connect(m_recoveryTimer,&QTimer::timeout,this,&Window::writeRecovery);
    connect(&m_document,&Document::changed,this,[this]{m_recoveryTimer->start();});
    connect(&m_document.undo,&QUndoStack::cleanChanged,this,[this]{m_recoveryTimer->start();});
}
void Window::writeRecovery() {
    if (m_recoveryPath.isEmpty()) return;
    if (!m_document.dirty()) {
        QFile::remove(m_recoveryPath);
        return;
    }
    const auto bytes=QJsonDocument(m_document.recoverySnapshot()).toJson(QJsonDocument::Compact);
    if (bytes.size()>recoveryLimit) {
        statusBar()->showMessage("This document exceeds the 40 MB recovery limit.",6500);
        return;
    }
    QSaveFile file(m_recoveryPath);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit())
        statusBar()->showMessage("Unable to update the recovery copy.",6500);
}
void Window::removeRecovery() {
    if (m_recoveryTimer) m_recoveryTimer->stop();
    if (!m_recoveryPath.isEmpty()) QFile::remove(m_recoveryPath);
}
}
