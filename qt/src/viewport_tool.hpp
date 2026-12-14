#pragma once
#include "editor_colors.hpp"
#include <QApplication>
#include <QFocusEvent>
#include <QFontMetricsF>
#include <QMenu>
#include <QPainter>
#include <QToolButton>

namespace kriv {
// Same native button, action, hit area and popup as the rest of the editor.
// Paint only the face: a QSS border or menu indicator changes the content
// rectangle and makes the glyph jump between ordinary, checked and focus.
class ViewportTool : public QToolButton {
public:
    enum class Face { Rail, Toggle, FirstMode, Mode, Menu, Options };
    explicit ViewportTool(QWidget *parent,Face role=Face::Toggle)
        : QToolButton(parent),face(role) {
        setFocusPolicy(Qt::StrongFocus);
        setAutoRaise(true);
        setAttribute(Qt::WA_Hover);
    }
protected:
    bool selectionMuted=false;
    bool event(QEvent *e) override {
        if(e->type()==QEvent::FocusIn) {
            const auto reason=static_cast<QFocusEvent *>(e)->reason();
            if(reason!=Qt::PopupFocusReason)
                keyboard=reason==Qt::TabFocusReason || reason==Qt::BacktabFocusReason || reason==Qt::ShortcutFocusReason;
        } else if(e->type()==QEvent::MouseButtonPress)keyboard=false;
        return QToolButton::event(e);
    }
    void paintEvent(QPaintEvent *) override {
        // Transparent QSS surfaces have a transparent Window role; use
        // the same application palette as the vector icon engines.
        const bool dark=editor::graphite(QApplication::palette());
        const bool rail=face==Face::Rail;
        const bool mode=face==Face::FirstMode || face==Face::Mode;
        const bool selected=isEnabled() && isChecked() && !selectionMuted;
        const bool hover=isEnabled() && underMouse();
        const bool down=isEnabled() && (isDown() || (menu() && menu()->isVisible()));
        const bool focus=isEnabled() && hasFocus() && keyboard;
        const auto ink=palette().color(selected?QPalette::HighlightedText:QPalette::ButtonText);
        // Independent switches and menu handles sit in the well. The four
        // mutually exclusive views form a continuous surface above it.
        QColor fill=mode?QColor(dark?editor::section:"#fafafa"):QColor(dark?editor::well:"#e3e3e3");
        if(rail)fill=Qt::transparent;
        if(hover)fill=QColor(dark?editor::highlight:"#d8d8d8");
        if(selected)fill=dark?QColor(hover?"#7a7a7a":editor::active):QColor(hover?"#9e9e9e":"#a8a8a8");
        if(down)fill=QColor(dark?editor::input:"#c8c8c8");

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        const QRectF cell(rect());
        const auto center=cell.center();
        // Extend the joined ends beyond the widget clip. The whole hit
        // rectangle, not the remaining area between seams, owns the icon.
        const auto plate=cell.adjusted(face==Face::Mode || face==Face::Menu?-3:0,0,mode?3:0,0);
        p.drawRoundedRect(plate,3,3);
        if(face==Face::Mode && !selected && !hover && !down)
            p.fillRect(QRectF(0,2,1,height()-4),QColor(0,0,0,dark?48:22));
        if(!isEnabled())p.setOpacity(.46);
        if(face==Face::Options) {
            // Centre the visible label and disclosure together, not the
            // font's ascent box or the label alone. Keep the native menu.
            const auto bounds=QFontMetricsF(font()).tightBoundingRect(text());
            const auto x=(width()-bounds.width()-12)/2;
            p.setPen(ink);
            p.drawText(QPointF(x-bounds.left(),center.y()-bounds.center().y()),text());
            const auto tip=QPointF(x+bounds.width()+8,center.y());
            p.setPen(QPen(ink,1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p.drawPolyline(QPolygonF{tip+QPointF(-3.5,-1.75),tip+QPointF(0,1.75),tip+QPointF(3.5,-1.75)});
        } else {
            const auto glyph=icon().pixmap(iconSize(),devicePixelRatioF(),
                selected?QIcon::Selected:QIcon::Normal,selected?QIcon::On:QIcon::Off);
            const auto size=glyph.deviceIndependentSize();
            p.drawPixmap(center-QPointF(size.width()/2,size.height()/2),glyph);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        if(rail && menu()) {
            const qreal x=width()-2,y=height()-2;
            p.drawPolygon(QPolygonF{{x-4,y},{x,y-4},{x,y}});
        }
        // The persistent tool and view have a non-colour cue. Hover and a
        // second independent switch can never impersonate the active mode.
        if(selected && rail)p.drawRoundedRect(QRectF(1.5,center.y()-5,1.5,10),.75,.75);
        if(selected && face==Face::Toggle)p.drawEllipse(QPointF(width()-3.,height()-3.),1.25,1.25);
        if(selected && mode)p.drawRoundedRect(QRectF(center.x()-3,height()-2,6,1.25),.6,.6);
        if(focus) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(ink,1));
            p.drawRoundedRect(cell.adjusted(.5,.5,-.5,-.5),3,3);
        }
    }
private:
    const Face face;
    bool keyboard=false;
};
}
