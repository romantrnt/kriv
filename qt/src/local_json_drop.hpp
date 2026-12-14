#pragma once

#include <QDragEnterEvent>
#include <QFileInfo>
#include <QMimeData>
#include <QWidget>

#include <functional>
#include <utility>

namespace kriv {
template<class Base> class LocalJsonDropTarget : public Base {
public:
    LocalJsonDropTarget(QWidget *parent,std::function<void(const QString &)> receive)
        : Base(parent),m_receive(std::move(receive)) { this->setAcceptDrops(true); }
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
            event->accept();
            m_receive(path);
        } else Base::dropEvent(event);
    }
private:
    static QString localJson(const QMimeData *mime) {
        const auto urls=mime->urls();
        if(urls.size()!=1 || !urls.first().isLocalFile() || !urls.first().host().isEmpty())return {};
        const QFileInfo file(urls.first().toLocalFile());
        return file.isAbsolute() && file.isFile() && file.suffix().compare("json",Qt::CaseInsensitive)==0
            ?file.absoluteFilePath():QString{};
    }
    std::function<void(const QString &)> m_receive;
};

}
