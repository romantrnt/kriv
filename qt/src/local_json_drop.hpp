#pragma once

#include <QDragEnterEvent>
#include <QFileInfo>
#include <QLineEdit>
#include <QMimeData>
#include <QWidget>

#include <functional>
#include <type_traits>
#include <utility>

namespace kriv {
// File managers also advertise text/plain. Leave URI drops to the panel
// while retaining native text selection, paste and text-only drags.
class LibrarySearch final : public QLineEdit {
public:
    using QLineEdit::QLineEdit;
protected:
    void dragEnterEvent(QDragEnterEvent *event) override {
        if(event->mimeData()->hasUrls())event->ignore();
        else QLineEdit::dragEnterEvent(event);
    }
};

template<class Base> class LocalJsonDropTarget : public Base {
public:
    template<class Receiver> LocalJsonDropTarget(QWidget *parent,Receiver receive)
        : Base(parent),m_receive([receive=std::move(receive)](const QString &path) mutable {
            // Legacy notifications are fire-and-forget. An importer can
            // return false to tell the drag source that nothing was added.
            if constexpr(std::is_void_v<std::invoke_result_t<Receiver &,const QString &>>) {
                receive(path);
                return true;
            } else return receive(path);
        }) { this->setAcceptDrops(true); }
protected:
    void dragEnterEvent(QDragEnterEvent *event) override {
        if(!localJson(event->mimeData()).isEmpty() && event->possibleActions().testFlag(Qt::CopyAction)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        } else Base::dragEnterEvent(event);
    }
    void dragMoveEvent(QDragMoveEvent *event) override {
        if(!localJson(event->mimeData()).isEmpty() && event->possibleActions().testFlag(Qt::CopyAction)) {
            event->setDropAction(Qt::CopyAction);
            event->accept();
        } else Base::dragMoveEvent(event);
    }
    void dropEvent(QDropEvent *event) override {
        const auto path=localJson(event->mimeData());
        if(!path.isEmpty() && event->possibleActions().testFlag(Qt::CopyAction)) {
            event->setDropAction(Qt::CopyAction);
            event->setAccepted(m_receive(path));
        } else Base::dropEvent(event);
    }
private:
    static QString localJson(const QMimeData *mime) {
        const auto urls=mime->urls();
        if(urls.size()!=1)return {};
        const auto &url=urls.first();
        if(!url.isValid() || !url.isLocalFile() || !url.authority().isEmpty() ||
           url.hasQuery() || url.hasFragment())return {};
        const auto path=url.toLocalFile();
        if(path.startsWith("//") || path.startsWith("\\\\") || path.contains(QChar::Null))return {};
        const QFileInfo file(path);
        return file.isAbsolute() && file.isFile() && file.suffix().compare("json",Qt::CaseInsensitive)==0
            ?file.absoluteFilePath():QString{};
    }
    std::function<bool(const QString &)> m_receive;
};

}
