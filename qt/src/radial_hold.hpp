// SPDX-License-Identifier: MIT
#pragma once
#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QPointer>
#include <QShortcutEvent>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <utility>

namespace kriv {
// Let Qt resolve conflicts, both bindings, layouts and multi-stroke shortcuts.
// Only an actual shortcut waits. A menu/toolbar click stays latched.
class RadialHold final : public QObject {
    struct Key {
        int code=0;
        quint32 scan=0;
        bool matches(const QKeyEvent &event) const {
            return scan && event.nativeScanCode() ? scan==event.nativeScanCode() : code==event.key();
        }
    };
    QWidget *editor;
    QPointer<QAction> wheel, palette, command;
    QPointer<QWidget> source, surface;
    QTimer timer;
    Key last, held;
    QPoint origin;
    bool opening=false, clicked=false;
    std::function<void(bool)> finish;

    void clear() {
        timer.stop();
        source.clear();surface.clear();command.clear();
        held={};last={};clicked=false;finish={};
    }
    void end(bool release) {
        const bool select=release && !clicked && !QApplication::mouseButtons() &&
            (QCursor::pos()-origin).manhattanLength()>=QApplication::startDragDistance();
        auto done=std::move(finish);
        const auto popup=surface;
        // A selection may open an editor with its own event loop.
        clear();
        if(popup && popup->isVisible() && done)done(select);
    }
public:
    explicit RadialHold(QWidget *window):QObject(window),editor(window) {
        timer.setSingleShot(true);timer.setTimerType(Qt::PreciseTimer);
        connect(&timer,&QTimer::timeout,this,[this] {
            if(!command || !command->isEnabled() || source!=QApplication::focusWidget() ||
               !editor->isActiveWindow() || !editor->isVisible()){clear();return;}
            opening=true;
            command->trigger();
            opening=false;
            if(!surface || !surface->isVisible())clear();
        });
    }
    void bind(QAction *transform,QAction *paint) {
        wheel=transform;palette=paint;
        wheel->setAutoRepeat(false);palette->setAutoRepeat(false);
        qApp->installEventFilter(this);
    }
    RadialHold *gesture(){return opening?this:nullptr;}
    QPoint anchor() const {return origin;}
    void shown(QWidget *popup,std::function<void(bool)> close) {
        surface=popup;finish=std::move(close);
    }
protected:
    bool eventFilter(QObject *object,QEvent *event) override {
        const auto type=event->type();
        if(type==QEvent::ShortcutOverride || type==QEvent::KeyPress || type==QEvent::KeyRelease) {
            auto *key=static_cast<QKeyEvent *>(event);
            if(!held.code) {
                // The displayed shortcut can differ from the physical key
                // under another layout or Shift. Prefer the incoming key.
                last=type==QEvent::ShortcutOverride?Key{key->key(),key->nativeScanCode()}:Key{};
            } else if(held.matches(*key)) {
                if(type==QEvent::KeyRelease && !key->isAutoRepeat())end(true);
                key->accept();return true;
            } else if(type==QEvent::KeyPress && key->key()==Qt::Key_Escape && timer.isActive()) {
                clear();key->accept();return true;
            }
        }
        if(type==QEvent::Shortcut && (object==wheel || object==palette)) {
            const auto *shortcut=static_cast<QShortcutEvent *>(event);
            const auto keys=shortcut->key();
            if(shortcut->isAmbiguous() || keys.isEmpty())return false;
            if(!held.code) {
                held=last.code?last:Key{keys[keys.count()-1].key()};
                source=QApplication::focusWidget();
                origin=QCursor::pos();
                command=static_cast<QAction *>(object);
                timer.start(120);
            }
            event->accept();return true;
        }
        if(!held.code || opening)return false;
        if(type==QEvent::Hide && object==surface)clear();
        else if((type==QEvent::WindowDeactivate && (object==editor || object==surface)) ||
                (type==QEvent::ApplicationStateChange && qApp->applicationState()!=Qt::ApplicationActive))end(false);
        else if(timer.isActive() && ((type==QEvent::FocusOut && object==source) ||
                type==QEvent::MouseButtonPress || type==QEvent::Shortcut))clear();
        else if(type==QEvent::MouseButtonPress)clicked=true;
        return false;
    }
};
}
