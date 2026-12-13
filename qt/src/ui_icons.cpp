#include "ui_icons.hpp"
#include <QApplication>
#include <QIconEngine>
#include <QHash>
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
    QPixmap scaledPixmap(const QSize &size,QIcon::Mode mode,QIcon::State state,qreal scale) override {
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
        p.fillRect(QRect(QPoint(),size),QApplication::palette().color(mode==QIcon::Disabled?QPalette::Disabled:QPalette::Active,mode==QIcon::Selected || (state==QIcon::On && QApplication::palette().color(QPalette::Button).lightness()<128)?QPalette::HighlightedText:QPalette::ButtonText));
        return result;
    }
    void paint(QPainter *p,const QRect &rect,QIcon::Mode mode,QIcon::State state) override {
        p->drawPixmap(rect,pixmap(rect.size(),mode,state));
    }
private:QString m_resource;
};
}
QIcon outlineIcon(const QString &name) {return paletteIcon(":/assets/icons/tabler/"+name+".svg");}
QIcon furnitureIcon(const QString &kind) {
    static const QHash<QString,QString> symbols{
        {"sofa","sofa"},
        {"chair","armchair"},
        {"bed","bed"},
        {"shelf","books"},
        {"lamp","lamp"},
        {"plant","plant"},
        {"rug","rectangle"},
        {"desk","desk"},
        {"cabinet","archive"},
        {"books","books"},
        {"vase","bottle"},
        {"radio","radio"},
        {"picture","photo"},
        {"block","box"}
    };
    if(symbols.contains(kind))return outlineIcon(symbols.value(kind));
    // A generic table glyph means a data grid. Keep the actual furniture silhouettes.
    if(kind=="table" || kind=="side_table" || kind=="stool")return paletteIcon(":/assets/icons/"+kind+".svg");
    return outlineIcon("box");
}
QIcon kritaToolIcon(const QString &name) {
    return QIcon(new PaletteSvg(":/assets/icons/krita/%1_"+name+".svg"));
}
QIcon paletteIcon(const QString &resource){return QIcon(new PaletteSvg(resource));}
}
