#include "ui_icons.hpp"
#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>
#include <utility>
namespace kriv {
namespace {
class PaletteSvg final : public QIconEngine {
public:
    explicit PaletteSvg(QString resource):m_resource(std::move(resource)){}
    QIconEngine *clone() const override { return new PaletteSvg(m_resource); }
    QPixmap pixmap(const QSize &size,QIcon::Mode mode,QIcon::State state) override {
        return scaledPixmap(size,mode,state,1);
    }
    QPixmap scaledPixmap(const QSize &size,QIcon::Mode mode,QIcon::State,qreal scale) override {
        QPixmap result(size*scale);result.setDevicePixelRatio(scale);result.fill(Qt::transparent);
        QPainter p(&result);
        if(m_resource.contains("%1")) {
            const bool dark=QApplication::palette().color(QPalette::Button).lightness()<128;
            QSvgRenderer authored(m_resource.arg(dark?"light":"dark"));
            if(mode==QIcon::Disabled)p.setOpacity(.45);
            authored.render(&p,QRectF(QPointF(),size));
            return result;
        }
        QSvgRenderer svg(m_resource);svg.render(&p,QRectF(QPointF(),size));
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(QRect(QPoint(),size),QApplication::palette().color(mode==QIcon::Disabled?QPalette::Disabled:QPalette::Active,QPalette::ButtonText));
        return result;
    }
    void paint(QPainter *p,const QRect &rect,QIcon::Mode mode,QIcon::State state) override {
        p->drawPixmap(rect,pixmap(rect.size(),mode,state));
    }
private:QString m_resource;
};
}
QIcon kritaToolIcon(const QString &name) {
    return QIcon(new PaletteSvg(":/assets/icons/krita/%1_"+name+".svg"));
}
QIcon paletteIcon(const QString &resource){return QIcon(new PaletteSvg(resource));}
}
