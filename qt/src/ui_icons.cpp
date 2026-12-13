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
    // Preserve the original kriv author colours. Rasterize once at high DPI
    // instead of relying on a deployed SVG icon-engine plugin or tinting art.
    static QHash<QString,QIcon> icons;
    static const QStringList builtins={"sofa","table","chair","bed","shelf","lamp","plant","rug",
                                       "desk","cabinet","side_table","stool","books","vase","radio","picture"};
    if(builtins.contains(kind)) {
        if(!icons.contains(kind)) {
            QSvgRenderer asset(":/assets/icons/"+kind+".svg");
            if(!asset.isValid())return outlineIcon("box");
            QIcon original;
            for(int scale:{1,2,3,4}) {
                QPixmap pixmap(26*scale,23*scale);
                pixmap.fill(Qt::transparent);
                QPainter painter(&pixmap);
                asset.render(&painter);
                painter.end();
                for(auto mode:{QIcon::Normal,QIcon::Active,QIcon::Selected})
                    original.addPixmap(pixmap,mode);
            }
            icons.insert(kind,original);
        }
        return icons.value(kind);
    }
    return outlineIcon("box");
}
QIcon kritaToolIcon(const QString &name) {
    return QIcon(new PaletteSvg(":/assets/icons/krita/%1_"+name+".svg"));
}
QIcon paletteIcon(const QString &resource){return QIcon(new PaletteSvg(resource));}
}
