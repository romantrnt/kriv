#include "shortcut_text.hpp"
#include "viewport_tool.hpp"
#include "radial_hold.hpp"
#include "editor_shapes.hpp"
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QPainterPath>
#include <QDialog>
#include <QGroupBox>
#include "ui_icons.hpp"
#include "light_graph.hpp"
#include "user_settings.hpp"
#include "window.hpp"
#include "local_json_drop.hpp"
#include <initializer_list>
#include "ui_preferences.hpp"
#include "asset_library.hpp"
#include "library_studio.hpp"
#include "pack_browser.hpp"
#include "cad.hpp"
#include "final_render.hpp"
#include "datums_ui.hpp"
#include "wall_layers_ui.hpp"
#include "area_zones.hpp"
#include "plan.hpp"
#include "viewport.hpp"

#include <QActionGroup>
#include <QApplication>
#include <QCache>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDrag>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QImageReader>
#include <QIconEngine>
#include <QMenu>
#include <QLabel>
#include <QInputDialog>
#include <QMap>
#include <QLineEdit>
#include <QJsonDocument>
#include <QListWidget>
#include <QLocale>
#include <QScrollBar>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QThreadPool>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace kriv {
namespace {
enum CatalogRole { BuiltInKind=Qt::UserRole, AssetIndex, Category, Tags, Thumbnail, PreviewKey };
QString catalogLabel(const QString &source) {
    static const char *labels[]={QT_TRANSLATE_NOOP("Catalog","Sofa"),QT_TRANSLATE_NOOP("Catalog","Coffee table"),QT_TRANSLATE_NOOP("Catalog","Armchair"),QT_TRANSLATE_NOOP("Catalog","Bed"),QT_TRANSLATE_NOOP("Catalog","Bookshelf"),QT_TRANSLATE_NOOP("Catalog","Floor lamp"),QT_TRANSLATE_NOOP("Catalog","Plant"),QT_TRANSLATE_NOOP("Catalog","Rug"),QT_TRANSLATE_NOOP("Catalog","Desk"),QT_TRANSLATE_NOOP("Catalog","Sideboard"),QT_TRANSLATE_NOOP("Catalog","Side table"),QT_TRANSLATE_NOOP("Catalog","Stool"),QT_TRANSLATE_NOOP("Catalog","Books"),QT_TRANSLATE_NOOP("Catalog","Vase"),QT_TRANSLATE_NOOP("Catalog","Radio"),QT_TRANSLATE_NOOP("Catalog","Picture")};
    for(const auto *label:labels)if(source==QString::fromUtf8(label))return QCoreApplication::translate("Catalog",label);
    return source;
}

// Use the placement size, to the nearest millimetre, in the user's unit.
// The row needs one suffix, not three, and thin textiles must not read as 0 m.
QString compactSize(double width,double depth,double height) {
    QLocale locale;
    locale.setNumberOptions(locale.numberOptions()|QLocale::OmitGroupSeparator);
    const double unit=displayUnitScale()/1000.;
    auto number=[&](double metres){return locale.toString(qRound(metres*1000)*unit,'g',5);};
    return number(width)+QChar(0xd7)+number(depth)+QChar(0xd7)+number(height)+displayUnitSuffix();
}

class CatalogThumbnails final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void clearCache() { m_cache.clear();m_models.clear(); }
    void invalidateWidths() { m_inlineWidth=0; }
    static QIcon colourIcon(const QPixmap &image) {
        QIcon icon;
        for(auto mode:{QIcon::Normal,QIcon::Selected,QIcon::Active})icon.addPixmap(image,mode);
        return icon;
    }
    void remember(const QString &index,const QImage &frame) {
        if(frame.isNull())return;
        auto image=QPixmap::fromImage(frame.scaled(156,117,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        m_models.insert(index,new QIcon(colourIcon(image)));
    }
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        if(const auto *list=qobject_cast<const QListView *>(parent());
           list && list->viewMode()==QListView::IconMode)
            return list->gridSize().shrunkBy(QMargins(2,2,2,2));
        auto size=QStyledItemDelegate::sizeHint(option,index);
        const int lines=option.fontMetrics.height()+QFontMetrics(detailFont(option.font)).height()+6;
        size.setHeight(std::max({index.data(AssetIndex).isValid()?41:28,size.height(),lines}));
        return size;
    }

    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        const auto *list=qobject_cast<const QListView *>(parent());
        if(!list || list->viewMode()!=QListView::IconMode) {
            if(!list)QStyledItemDelegate::paint(p,option,index);
            else paintRow(p,option,index,list);
            return;
        }
        QStyleOptionViewItem item(option);
        item.decorationPosition=QStyleOptionViewItem::Top;
        initStyleOption(&item,index);
        const auto selected=item.state.testFlag(QStyle::State_Selected);
        const auto hovered=item.state.testFlag(QStyle::State_MouseOver);
        const auto focused=item.state.testFlag(QStyle::State_HasFocus);
        const auto &pal=item.palette;
        const QRect tile=item.rect.adjusted(1,1,-1,-1);
        const int h=item.fontMetrics.height()+7;
        const QRect label=tile.adjusted(4,tile.height()-h,-4,-2);
        const QRect art=tile.adjusted(3,3,-3,-h);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setRenderHint(QPainter::SmoothPixmapTransform);
        p->setClipRect(item.rect,Qt::IntersectClip);
        p->setPen(focused?QPen(pal.text(),1.):QPen(Qt::NoPen));
        p->setBrush(selected?pal.highlight():hovered?pal.midlight():QBrush(Qt::NoBrush));
        if(selected||hovered||focused)p->drawRoundedRect(QRectF(tile).adjusted(.5,.5,-.5,-.5),3,3);
        if(!art.isEmpty()) {
            const bool missing=item.icon.isNull();
            const bool asset=index.data(AssetIndex).isValid();
            const auto icon=missing?outlineIcon("cube"):item.icon;
            auto bounds=art.size();
            if(!asset)bounds=bounds.boundedTo(QSize(120,80));
            if(missing){p->setOpacity(.52);bounds=bounds.boundedTo(QSize(26,26));}
            const auto thumbnail=icon.pixmap(bounds,p->device()->devicePixelRatioF(),QIcon::Normal);
            const auto size=thumbnail.deviceIndependentSize();
            const QPointF centre=QRectF(art).center();
            p->drawPixmap(centre-QPointF(size.width()/2,size.height()/2),thumbnail);
            p->setOpacity(1.);
        }
        p->setFont(item.font);
        p->setPen(selected?pal.highlightedText().color():pal.text().color());
        const auto title=item.fontMetrics.elidedText(item.text,Qt::ElideRight,label.width());
        p->drawText(label,Qt::AlignCenter|Qt::TextSingleLine,title);
        p->restore();
    }
protected:
    void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option,index);
        const bool grid=option->decorationPosition==QStyleOptionViewItem::Top;
        if(grid) {
            option->displayAlignment=Qt::AlignHCenter|Qt::AlignVCenter;
            option->decorationAlignment=Qt::AlignCenter;
            option->decorationSize={64,46};
        }
        if(!index.data(AssetIndex).isValid()) {
            // Leave the compact list's small, authored SVGs alone.
            if(grid) {
                const auto kind=index.data(BuiltInKind).toString();
                if(!m_builtin.contains(kind))
                    m_builtin.insert(kind,colourIcon(QPixmap::fromImage(Viewport::builtinPortrait(kind))));
                if(!m_builtin.value(kind).isNull())option->icon=m_builtin.value(kind);
            }
            return;
        }
        if(!grid)option->decorationSize={52,39};
        option->features|=QStyleOptionViewItem::HasDecoration;
        const auto path=index.data(Thumbnail).toString();
        const auto *model=m_models.object(index.data(PreviewKey).toString());
        if (path.isEmpty()) {if(model)option->icon=*model;return;}
        auto *icon=m_cache.object(path);
        if (!icon) {
            const auto image=catalogImage(path,QSize(156,117));
            icon=new QIcon(image.isNull()?QIcon{}:colourIcon(image));
            m_cache.insert(path,icon);
        }
        if(!icon->isNull())option->icon=*icon;
        else if(model)option->icon=*model;
    }

private:
    static QFont detailFont(QFont font) {
        if(font.pointSizeF()>0)font.setPointSizeF(font.pointSizeF()*.82);
        else font.setPixelSize(std::max(1,qRound(font.pixelSize()*.82)));
        return font;
    }
    void paintRow(QPainter *p,QStyleOptionViewItem item,const QModelIndex &index,
                  const QListView *list) const {
        initStyleOption(&item,index);
        const bool external=index.data(AssetIndex).isValid();
        if(external){
            // Shrink the artwork, not its aspect ratio or the row's hit area.
            const int width=std::clamp(list->viewport()->width()-132,18,52);
            item.decorationSize.scale(width,39,Qt::KeepAspectRatio);
        }
        const auto *style=list->style();
        const auto dimensions=index.data(Qt::AccessibleDescriptionRole).toString();
        if(dimensions.isEmpty()){
            style->drawControl(QStyle::CE_ItemViewItem,&item,p,list);
            return;
        }
        auto text=style->subElementRect(QStyle::SE_ItemViewItemText,&item,list);
        text.setRight(std::min(text.right(),list->viewport()->rect().right())-3);
        const auto small=detailFont(item.font);
        const QFontMetrics metrics(small);
        const int needed=metrics.horizontalAdvance(dimensions);
        int inlineWidth=item.fontMetrics.horizontalAdvance(item.text)+6+needed;
        // Keep the built-in rows in one rhythm. Measure the local names
        // once per font/unit, never scan an imported pack from paint().
        if(!external){
            if(!m_inlineWidth || m_rowFont!=item.font){
                m_rowFont=item.font;
                m_inlineWidth=0;
                for(int i=0;i<catalog().size();++i){
                    const auto row=index.siblingAtRow(i);
                    const int width=item.fontMetrics.horizontalAdvance(row.data().toString())+6+
                        metrics.horizontalAdvance(row.data(Qt::AccessibleDescriptionRole).toString());
                    m_inlineWidth=std::max(m_inlineWidth,width);
                }
            }
            inlineWidth=m_inlineWidth;
        }
        const bool fits=inlineWidth<=text.width();
        // On a narrow shelf a row can use the spare height under its
        // title. Never truncate a measurement or change the row geometry.
        const bool stack=!fits && needed<=text.width() &&
                         metrics.height()+item.fontMetrics.height()<=item.rect.height();
        if(stack){text.setTop(item.rect.top());text.setBottom(item.rect.bottom());}
        const auto title=item.text;
        if(stack)item.text.clear();
        style->drawControl(QStyle::CE_ItemViewItem,&item,p,list);
        if(!fits && !stack)return;
        const bool selected=item.state.testFlag(QStyle::State_Selected);
        p->save();
        p->setClipRect(text,Qt::IntersectClip);
        p->setPen(item.palette.color(selected?QPalette::HighlightedText:QPalette::Text));
        if(stack){
            p->setFont(item.font);
            const int top=text.y()+(text.height()-metrics.height()-item.fontMetrics.height())/2;
            p->drawText(text.x(),top+item.fontMetrics.ascent(),
                        item.fontMetrics.elidedText(title,Qt::ElideRight,text.width()));
            text.setTop(top+item.fontMetrics.height());
            text.setHeight(metrics.height());
        }
        p->setOpacity(selected?.84:.72);
        p->setFont(small);
        p->drawText(text,(stack?Qt::AlignLeft:Qt::AlignRight)|Qt::AlignVCenter|Qt::TextSingleLine,dimensions);
        p->restore();
    }
    mutable QFont m_rowFont;
    mutable int m_inlineWidth=0;
    mutable QHash<QString,QIcon> m_builtin;
    mutable QCache<QString,QIcon> m_cache{160};
    mutable QCache<QString,QIcon> m_models{128};
};
}

class CatalogList final : public QListWidget {
    Q_OBJECT
public:
    CatalogList(Document &document,QWidget *parent) : QListWidget(parent),m_document(document) {
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::CopyAction);
        setIconSize(QSize(26,23));
        setUniformItemSizes(true);
        // Keep a complete last row under the cursor during native drag.
        setVerticalScrollMode(QAbstractItemView::ScrollPerItem);
        setAutoScroll(false);
        setMouseTracking(true);
        setItemDelegate(new CatalogThumbnails(this));
        for (const auto &entry : catalog()) {
            auto *item=new QListWidgetItem(furnitureIcon(entry.kind),catalogLabel(entry.label),this);
            item->setData(BuiltInKind,entry.kind);
            item->setData(Category,QStringLiteral("Built-in"));
        }
        m_builtInCount=count();
        refreshCatalogUnits();
        m_idle.setSingleShot(true);
        m_idle.setInterval(150);
        connect(&m_idle,&QTimer::timeout,this,&CatalogList::measureVisible);
        connect(verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{
            if(!m_assets.isEmpty() && viewMode()==ListMode)m_idle.start();
        });
    }
    ~CatalogList() override { m_reader.waitForDone(); }

    // Swap views without rebuilding items or touching the selection.
    // The same delegate serves both densities.
    void setThumbnails(bool enabled) {
        auto *anchor=itemAt(viewport()->rect().topLeft()+QPoint(6,6));
        if(currentItem() && visualItemRect(currentItem()).intersects(viewport()->rect()))
            anchor=currentItem();
        setViewMode(enabled?QListView::IconMode:QListView::ListMode);
        setFlow(enabled?QListView::LeftToRight:QListView::TopToBottom);
        setMovement(QListView::Static);
        setWrapping(enabled);
        setResizeMode(QListView::Adjust);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setAutoScroll(false);
        setVerticalScrollMode(enabled?QAbstractItemView::ScrollPerPixel:QAbstractItemView::ScrollPerItem);
        setIconSize(enabled?QSize(64,46):QSize(26,23));
        resizeCells();
        doItemsLayout();
        if(anchor)scrollToItem(anchor,QAbstractItemView::EnsureVisible);
        setMinimumHeight(minimumSizeHint().height());
    }
    void resizeCells() {
        if(viewMode()!=QListView::IconMode) {setGridSize({});return;}
        // A vertical scrollbar can materialise during a thumbnail update.
        // Reserve its width before choosing a grid; otherwise the last tile
        // falls onto the next line without a change in dock width.
        const int stable=maximumViewportSize().width()-verticalScrollBar()->sizeHint().width();
        const int w=std::max(1,std::min(stable,viewport()->width())-2);
        const int columns=std::max(1,w/std::max(80,fontMetrics().horizontalAdvance("MMMMMM")));
        const int cellWidth=w/columns;
        const QSize cell(cellWidth,std::clamp(cellWidth*3/5,48,88)+fontMetrics().height()+13);
        if(gridSize()!=cell)setGridSize(cell);
    }
    void resizeEvent(QResizeEvent *e) override {
        QListWidget::resizeEvent(e);
        if(viewMode()==QListView::IconMode)resizeCells();
    }
    QSize minimumSizeHint() const override {
        auto result=QListWidget::minimumSizeHint();
        if(viewMode()==QListView::IconMode) {
            result.setHeight(gridSize().height()*2+2*frameWidth());
            return result;
        }
        result.setHeight(std::max(result.height(),sizeHintForRow(0)*4+2*frameWidth()+horizontalScrollBar()->sizeHint().height()));
        return result;
    }
    bool event(QEvent *event) override {
        const bool handled=QListWidget::event(event);
        if(event->type()==QEvent::Polish||event->type()==QEvent::StyleChange||event->type()==QEvent::FontChange||event->type()==QEvent::Show)
            QTimer::singleShot(0,this,[this]{setMinimumHeight(minimumSizeHint().height());});
        return handled;
    }
    void attachLibrary(const QString &manifest,AssetLibrary library) {
        m_libraries.insert(manifest,std::move(library));
    }
    void detachLibrary(const QString &manifest) { m_libraries.remove(manifest); }
    QStringList libraries() const { return m_libraries.keys(); }
    const auto &attached() const {return m_libraries;}
    static QString detailSize(double width,double depth,double height) {
        // One shared unit keeps the last suffix with the height in a narrow dock.
        const auto scale=displayUnitScale();
        const int precision=displayPrecision();
        auto number=[&](double m){return QLocale().toString(m*scale,'f',precision);};
        return tr("%1 × %2 × %3  (W × D × H)").arg(number(width),number(depth),number(height)+displayUnitSuffix());
    }
    void refreshCatalogUnits() {
        static_cast<CatalogThumbnails *>(itemDelegate())->invalidateWidths();
        for(int i=0;i<m_builtInCount;++i){
            const auto &e=catalog()[i];
            item(i)->setToolTip(detailSize(e.width,e.depth,e.height));
            item(i)->setData(Qt::AccessibleDescriptionRole,compactSize(e.width,e.depth,e.height));
        }
        for(int i=m_builtInCount;i<count();++i){
            auto *row=item(i);
            if(m_sizes.contains(row->data(AssetIndex).toInt()))showSize(row);
        }
        if(const auto *row=currentItem()){
            if(!row->data(AssetIndex).isValid())emit unitsChanged(row->toolTip());
            else if(m_prepared && row->data(AssetIndex).toInt()==m_preparedIndex){
                const auto size=dimensions(*m_prepared);
                emit unitsChanged(detailSize(size.x(),size.y(),size.z()));
            }
        }
    }
    int refreshLibraries(QComboBox &category) {
        refreshCatalogUnits();
        const auto last=category.currentData().toString();
        QSet<QString> categories;
        QVector<LibraryAsset> assets;
        int group=0;
        for (auto it=m_libraries.cbegin(); it!=m_libraries.cend(); ++it,++group)
            for (auto asset : it->assets) {
                asset.libraryGroup=group;
                asset.cacheKey=it.key()+QChar(0)+asset.id;
                if (asset.category!="Built-in") categories.insert(asset.category);
                asset.tags.append(it->name);
                assets.append(std::move(asset));
            }
        auto labels=categories.values();
        labels.sort(Qt::CaseInsensitive);
        const int count=assets.size();
        setAssets(std::move(assets));
        category.clear();
        category.addItem(QCoreApplication::translate("LibraryStudio","All models"));
        category.addItem(tr("Built-in"),QStringLiteral("Built-in"));
        for (const auto &label : labels) category.addItem(label,label);
        const int restore=category.findData(last);
        if (restore>0) category.setCurrentIndex(restore);
        return count;
    }

signals:
    void unitsChanged(const QString &details);

private:
    static QVector3D dimensions(const PreparedFurniture &value) {
        const auto &item=value.item;
        return {float(item["w"].toDouble()),float(item["d"].toDouble()),float(item["h"].toDouble())};
    }
    void showSize(QListWidgetItem *row) {
        const int index=row->data(AssetIndex).toInt();
        const auto size=m_sizes.value(index);
        const auto &asset=m_assets.at(index);
        const auto value=size.isNull()?QString{}:compactSize(size.x(),size.y(),size.z());
        row->setData(Qt::AccessibleDescriptionRole,value);
        auto tooltip=asset.name.toHtmlEscaped()+"\n"+asset.category.toHtmlEscaped();
        if(!value.isEmpty())tooltip+="\n"+value;
        row->setToolTip(tooltip);
    }
    // A manifest does not guarantee measurements. Only read visible imports
    // after scrolling settles, one at a time, through the same validation as
    // Place. Cache dimensions, never the GLB or an inferred bounding box.
    void measureVisible() {
        if(m_reading || !isVisible() || viewMode()!=ListMode || m_assets.isEmpty())return;
        for(int y=0;y<viewport()->height();){
            auto *row=itemAt(6,y);
            if(!row)return;
            y=std::max(y+1,visualItemRect(row).bottom()+1);
            if(!row->data(AssetIndex).isValid())continue;
            const int id=row->data(AssetIndex).toInt();
            if(m_sizes.contains(id))continue;
            m_reading=true;
            m_reader.start([this,id,asset=m_assets.at(id),revision=m_revision,at=this->row(row)]{
                QString error;
                const auto model=prepareLibraryAsset(Document{},asset,error);
                const auto size=model?dimensions(*model):QVector3D{};
                QMetaObject::invokeMethod(this,[this,id,revision,at,size]{
                    m_reading=false;
                    if(revision==m_revision && !m_sizes.contains(id)){
                        m_sizes.insert(id,size);
                        if(auto *row=item(at);row && row->data(AssetIndex).toInt()==id)showSize(row);
                    }
                    if(!m_idle.isActive())measureVisible();
                },Qt::QueuedConnection);
            });
            return;
        }
    }
    void paintEvent(QPaintEvent *e) override {
        QListWidget::paintEvent(e);
        if(viewMode()==ListMode && !m_assets.isEmpty() && !m_reading && !m_idle.isActive())m_idle.start();
    }
    void setAssets(QVector<LibraryAsset> assets) {
        ++m_revision;
        m_sizes.clear();
        setCurrentItem(nullptr);
        m_prepared.reset();
        m_preparedIndex=-1;
        while (count()>m_builtInCount) delete takeItem(count()-1);
        m_assets=std::move(assets);
        // Only external rows need the larger thumbnail size.
        setUniformItemSizes(m_assets.isEmpty());
        if(viewMode()==QListView::ListMode)setIconSize(QSize(26,23));
        QTimer::singleShot(0,this,[this]{setMinimumHeight(minimumSizeHint().height());});
        static_cast<CatalogThumbnails *>(itemDelegate())->clearCache();
        const auto fallback=outlineIcon("box");
        m_families.clear();
        for(int i=0;i<m_assets.size();++i){
            const auto &a=m_assets[i];
            if(a.behavior["type"]!="textile")continue;
            auto &variants=m_families[family(a)];
            if(a.behavior["state"]=="flat" && a.behavior["placement"]=="floor")variants.prepend(i);
            else variants.append(i);
        }
        QSet<QString> seen;
        for (int row=0;row<m_assets.size();++row) {
            const auto key=family(m_assets[row]);
            if(!key.isEmpty() && seen.contains(key))continue;
            if(!key.isEmpty())seen.insert(key);
            const int i=key.isEmpty()?row:m_families.value(key).first();
            const auto &asset=m_assets[i];
            auto *item=new QListWidgetItem(fallback,asset.name,this);
            item->setData(AssetIndex,int(i));
            item->setData(Category,asset.category);
            auto terms=asset.tags;
            for(int index:m_families.value(key))terms<<m_assets[index].name<<m_assets[index].tags;
            item->setData(Tags,terms.join(' '));
            item->setData(Thumbnail,asset.preview);
            item->setData(PreviewKey,asset.cacheKey);
            item->setToolTip(asset.name.toHtmlEscaped()+"\n"+asset.category.toHtmlEscaped());
        }
    }

public:
    QString family(const LibraryAsset &asset) const {
        if(asset.behavior["type"]!="textile")return {};
        return QString::number(asset.libraryGroup)+"/"+asset.behavior["familyId"].toString();
    }
    void listVariants(QComboBox *list,const QListWidgetItem *item) const {
        QSignalBlocker blocker(list);list->clear();list->hide();
        if(!item || !item->data(AssetIndex).isValid())return;
        const int index=item->data(AssetIndex).toInt();
        const auto ids=m_families.value(family(m_assets.at(index)));
        if(ids.size()<2)return;
        for(int id:ids)list->addItem(m_assets.at(id).name,id);
        list->setCurrentIndex(list->findData(index));list->show();
    }
    void chooseVariant(int index){
        auto *row=currentItem();
        if(!row || index<0 || index>=m_assets.size() || !row->data(AssetIndex).isValid())return;
        const auto &a=m_assets[index];
        if(family(a).isEmpty() || family(a)!=family(m_assets[row->data(AssetIndex).toInt()]))return;
        row->setData(AssetIndex,index);row->setData(Thumbnail,a.preview);row->setData(PreviewKey,a.cacheKey);
        row->setText(a.name);
        showSize(row);
    }
    bool matchesTextile(const QJsonObject &selected) const {
        auto *row=currentItem();
        if(!row || !row->data(AssetIndex).isValid() || selected["behavior"].toObject()["type"]!="textile")return false;
        const auto &a=m_assets[row->data(AssetIndex).toInt()];
        if(a.id==selected["catalogId"].toString() || a.behavior["familyId"]!=selected["behavior"].toObject()["familyId"])return false;
        for(int index:m_families.value(family(a)))if(m_assets[index].id==selected["catalogId"].toString())return true;
        return false;
    }
    const PreparedFurniture *prepare(QString &error) {
        auto *item=currentItem();
        if (!item || !item->data(AssetIndex).isValid()) return nullptr;
        const auto index=item->data(AssetIndex).toInt();
        if (m_prepared && m_preparedIndex==index) return &*m_prepared;
        const auto &asset=m_assets[index];
        auto value=prepareLibraryAsset(m_document,asset,error);
        m_sizes.insert(index,value?dimensions(*value):QVector3D{});
        showSize(item);
        if(!value)return nullptr;
        m_prepared=std::move(value);
        m_preparedIndex=index;
        return &*m_prepared;
    }

protected:
    void startDrag(Qt::DropActions) override {
        const auto *item=currentItem();
        if (!item) return;
        QMimeData *data=nullptr;
        if (item->data(AssetIndex).isValid()) {
            QString error;
            const auto *prepared=prepare(error);
            if (!prepared) { QMessageBox::warning(this,tr("Furniture library"),error); return; }
            data=new CatalogAssetDrag(*prepared);
        } else {
            data=new QMimeData;
            data->setData(FurnitureMime,item->data(BuiltInKind).toString().toUtf8());
        }
        auto *drag=new QDrag(this);
        drag->setMimeData(data);
        const auto preview=catalogImage(item->data(Thumbnail).toString(),QSize(52,39));
        drag->setPixmap(preview.isNull()?item->icon().pixmap(34,27):preview);
        drag->setHotSpot(QPoint(17,13));
        const auto token=data->data(FurnitureMime);
        drag->exec(Qt::CopyAction);
        CatalogAssetDrag::invalidate(token);
    }

private:
    Document &m_document;
    QMap<QString,AssetLibrary> m_libraries;
    QHash<QString,QVector<int>> m_families;
    QVector<LibraryAsset> m_assets;
    QHash<int,QVector3D> m_sizes;
    QTimer m_idle;
    QThreadPool m_reader;
    int m_revision=0;
    bool m_reading=false;
    int m_builtInCount=0,m_preparedIndex=-1;
    std::optional<PreparedFurniture> m_prepared;
};

namespace {
enum class Glyph { Pointer, Outline, Partition, Fit, Library, Properties, Plan, Cube, Wireframe, Solid, Material, Rendered, Section, Move, Orbit, Pan, Grid };
// A single object in four states, rather than unrelated cube, light,
// and mode symbols. The lighting switch keeps its distinct sun glyph.
class ShadingGlyph final : public QIconEngine {
    Glyph material;
public:
    explicit ShadingGlyph(Glyph mode):material(mode){}
    QIconEngine *clone() const override {return new ShadingGlyph(material);}
    QPixmap pixmap(const QSize &size,QIcon::Mode mode,QIcon::State state) override {
        return scaledPixmap(size,mode,state,1.);
    }
    QPixmap scaledPixmap(const QSize &size,QIcon::Mode mode,QIcon::State state,qreal scale) override {
        QPixmap icon(size*scale);icon.fill(Qt::transparent);icon.setDevicePixelRatio(scale);
        QPainter painter(&icon);paint(&painter,QRect(QPoint(),size),mode,state);
        return icon;
    }
    void paint(QPainter *p,const QRect &bounds,QIcon::Mode mode,QIcon::State) override {
        const auto ink=QApplication::palette().color(mode==QIcon::Disabled?QPalette::Disabled:QPalette::Active,
                                                     mode==QIcon::Selected?QPalette::HighlightedText:QPalette::ButtonText);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(QRectF(bounds).center());
        const auto scale=qMin(bounds.width(),bounds.height())/18.;
        p->scale(scale,scale);p->setPen(QPen(ink,1.25));p->setBrush(Qt::NoBrush);
        constexpr qreal r=7.5;
        const QRectF disc(-r,-r,2*r,2*r);
        if(material==Glyph::Wireframe) {
            p->drawEllipse(QRectF(-3.5,-r,7,2*r));
            p->drawLine(QLineF(-r,0,r,0));
            p->drawLine(QLineF(-6,-4.4,6,-4.4));
            p->drawLine(QLineF(-6,4.4,6,4.4));
        } else if(material==Glyph::Solid) {
            p->setBrush(ink);
        } else if(material==Glyph::Material) {
            QPainterPath half;half.moveTo(0,0);half.arcTo(disc,90,180);half.closeSubpath();
            p->fillPath(half,ink);
            auto reflected=ink;reflected.setAlpha(80);
            QPainterPath side;side.moveTo(0,0);side.arcTo(disc,-90,48);side.closeSubpath();
            p->fillPath(side,reflected);
        } else {
            QRadialGradient gloss(-3,-3,12.);
            auto mid=ink;mid.setAlpha(136);
            auto dim=ink;dim.setAlpha(20);
            gloss.setColorAt(0,ink);gloss.setColorAt(.26,mid);gloss.setColorAt(.8,dim);
            gloss.setColorAt(1,mid);
            p->setBrush(gloss);
        }
        p->drawEllipse(disc);
        p->restore();
    }
};
QIcon toolIcon(Glyph glyph) {
    if(glyph>=Glyph::Wireframe && glyph<=Glyph::Rendered)return QIcon(new ShadingGlyph(glyph));
    static const char *const names[]={"pointer","polygon","wall","zoom-scan","sofa","adjustments-horizontal","layout-dashboard","cube","cube-3d-sphere","box","sphere","sun","cut","arrows-move","cube-3d-sphere","hand-stop","grid-4x4"};
    static_assert(std::size(names)==static_cast<int>(Glyph::Grid)+1);
    return outlineIcon(names[static_cast<int>(glyph)]);
}
}

Window::Window(QWidget *parent) : QMainWindow(parent),m_document(this) {
    setObjectName("kriv");
    m_document.setPlannerPlacement(userPreference("viewport/defaultPlacement").toString()=="planner");
    setWindowIcon(QIcon(":/assets/branding/kriv-mark.svg"));
    setDockOptions(AnimatedDocks|AllowTabbedDocks);
    resize(1260,820);
    setMinimumSize(620,420);
    m_plan=new Plan(m_document,this);
    m_viewportPage=new QWidget(this);
    m_viewport=new Viewport(m_document,m_viewportPage);
    auto *viewportLayout=new QGridLayout(m_viewportPage);
    viewportLayout->setContentsMargins(0,0,0,0);
    viewportLayout->addWidget(m_viewport,0,0);
    m_stack=new QStackedWidget(this);
    m_stack->addWidget(m_plan);
    m_stack->addWidget(m_viewportPage);
    setCentralWidget(m_stack);
    buildLibrary();
    buildProperties();
    buildOutliner();
    actions();
    buildWorkspaceShell();
    m_summary=new QLabel(this);
    m_summary->setObjectName("finished-area-summary");
    m_summary->setContentsMargins(12,0,0,0);
    m_coordinate=new QLabel(this);
    m_coordinate->setObjectName("workspace-coordinate");
    m_objectCount=new QLabel(this);
    m_objectCount->setObjectName("workspace-object-count");
    m_objectCount->setContentsMargins(12,0,0,0);
    m_placementWarning=new QLabel(this);
    m_placementWarning->setObjectName("placement-warning");
    m_placementWarning->hide();
    statusBar()->addPermanentWidget(m_placementWarning);
    m_coordinate->setMinimumWidth(132);
    m_coordinate->setContentsMargins(0,0,10,0);
    m_coordinate->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    statusBar()->addPermanentWidget(m_summary);
    statusBar()->addPermanentWidget(m_objectCount);
    statusBar()->addPermanentWidget(m_coordinate);
    auto display=[this](const QString &message){statusBar()->showMessage(message,4500);};
    connect(m_plan,&Plan::notice,this,display);
    connect(m_viewport,&Viewport::notice,this,display);
    // Each connection tracks its own hint. Leaving a tool or undoing a
    // light switch must not clear a newer diagnostic from another source.
    const auto contextualHint=[this,display,previous=QString()](const QString &hint) mutable {
        if(!hint.isEmpty())display(hint);
        else if(!previous.isEmpty() && statusBar()->currentMessage()==previous)statusBar()->clearMessage();
        previous=hint;
    };
    connect(m_viewport,&Viewport::paintHint,this,contextualHint);
    connect(m_viewport,&Viewport::supportHint,this,contextualHint);
    connect(m_viewport,&Viewport::lightHint,this,contextualHint);
    connect(m_plan,&Plan::coordinate,this,[this](QPointF point){
        m_coordinate->setText(QString("%1, %2").arg(displayLength(point.x()),displayLength(point.y())));
    });
    connect(m_plan,&Plan::sketchReady,this,[this](const QPolygonF &polygon){
        QString error;
        if (m_document.newRoom(polygon,&error)) {
            m_plan->drawRoom(false);
            m_selectAction->setChecked(true);
            statusBar()->showMessage(tr("Outline closed."),2400);
        } else statusBar()->showMessage(error,4500);
    });
    connect(m_plan,&Plan::openingEdit,this,&Window::editOpening);
    connect(m_plan,&Plan::sketchCanceled,this,[this]{m_selectAction->setChecked(true);});
    connect(&m_document,&Document::changed,this,&Window::setSummary);
    connect(&m_document,&Document::editBlocked,this,[this](const QString &reason){statusBar()->showMessage(reason,7000);});
    connect(&m_document,&Document::selectionChanged,this,[this] {updateProperties(); syncOutliner();});
    connect(&m_document.undo,&QUndoStack::cleanChanged,this,[this]{setWindowModified(m_document.dirty());});
    connect(&UiPreferences::instance(),&UiPreferences::changed,this,&Window::applyUserPreferences);
    applyUserPreferences();
    const auto mode=userPreference("viewport/defaultMode").toString();
    if(mode=="solid")setViewMode(ViewMode::Solid);else if(mode=="material")setViewMode(ViewMode::MaterialPreview);
}
void Window::applyUserPreferences() {
    qApp->setProperty("krivReduceMotion",userPreference("interface/reduceMotion").toBool());
    applyUserShortcuts(this);
    auto hint=[this](QWidget *widget,const char *id,QString label){
        if(auto *a=findChild<QAction *>(id);widget && a){
            const auto keys=kriv::shortcutText(a->shortcut());
            widget->setToolTip(keys.isEmpty()?label:label+"  ("+keys+")");
        }
    };
    hint(m_editorMode,"swap-plan-3d",tr("Plan / 3D"));
    hint(findChild<QComboBox *>("placement-mode"),"placement-policy",tr("Planner uses snapping and checks fit. Free allows overlaps."));
    hint(findChild<QToolButton *>("section-handles"),"toggle-section-handles",tr("Show or hide handles while keeping the cut active"));
    hint(findChild<QToolButton *>("catalog-browse"),"browse-furniture-library",
         QCoreApplication::translate("LibraryStudio","Browse models…"));
    m_viewport->setPlannerGestures(userPreference("navigation/reveal").toBool(),
        userPreference("navigation/turnWheel").toBool(),preferenceNumber("navigation/turnDegrees",1,90));
    updateProperties();setSummary();
    if(auto *grid=findChild<QAction *>("show-grid"))grid->setChecked(userPreference("viewport/grid").toBool());
    if(auto *axes=findChild<QAction *>("show-datums"))axes->setChecked(userPreference("viewport/datums").toBool());
    if(m_recoveryTimer)m_recoveryTimer->setInterval(int(preferenceNumber("recovery/idleMs",250,60000)));
    m_catalog->refreshCatalogUnits();
    if(m_rememberWorkspace){
        auto wanted=enabledManifests(QSettings());
        wanted=wanted.first(std::min<qsizetype>(32,wanted.size()));
        const auto loaded=m_catalog->libraries();
        bool librariesChanged=false;
        for(const auto &path:loaded)if(path!=studio::Model::manifestPath() && !wanted.contains(path)){
            m_catalog->detachLibrary(path);librariesChanged=true;
        }
        for(const auto &path:wanted)if(!loaded.contains(path)){
            QString error;
            if(auto library=loadAssetLibrary(path,error)){
                m_catalog->attachLibrary(path,std::move(*library));librariesChanged=true;
            }
        }
        // Profile changes that do not add/remove assets must not recreate
        // catalog rows and discard the current scroll or selection.
        if(librariesChanged)m_catalog->refreshLibraries(*m_catalogCategory);
    }
    syncPlannerActions();
    m_plan->update();m_viewport->update();
}
void Window::actions() {
    auto *file=menuBar()->addMenu(tr("&File"));
    auto *edit=menuBar()->addMenu(tr("&Edit"));
    auto *view=menuBar()->addMenu(tr("&View"));
    auto *insert=menuBar()->addMenu(tr("&Insert"));
    auto *checks=menuBar()->addMenu(tr("&Check"));
    auto *motions=menuBar()->addMenu("&Motion");motions->setObjectName("motion-menu");
    motions->menuAction()->setVisible(false);
    connect(&m_document,&Document::changed,this,[this,motions] {
        bool available=!m_document.data().value("motions").toArray().isEmpty();
        for (const auto &o:roomOpenings(m_document.room())) if(!o.ref.window) {available=true;break;}
        motions->menuAction()->setVisible(available);
    });
    connect(motions,&QMenu::aboutToShow,this,[this,motions] {
        motions->clear();
        int number=0;
        for (const auto &door:roomOpenings(m_document.room())) {
            if (door.ref.window || !door.data.value("motionId").toString().isEmpty()) continue;
            const auto label=door.data.value("angle").toDouble()>0
                ? tr("Close door %1 on wall %2") : tr("Open door %1 on wall %2");
            auto *action=motions->addAction(label.arg(++number).arg(door.ref.wall+1));
            action->setObjectName(QString("toggle-door-%1-%2").arg(door.ref.wall).arg(door.ref.index));
            connect(action,&QAction::triggered,this,[this,ref=door.ref] {
                QString reason;
                if (!m_document.toggleDoor(ref,&reason)) statusBar()->showMessage(reason,6500);
            });
        }
        for (const auto &entry:m_document.data().value("motions").toArray()) {
            const auto binding=entry.toObject();
            const auto id=binding.value("id").toString();
            auto *action=motions->addAction(binding.value("label").toString().left(100).replace("&","&&"));
            action->setCheckable(true);
            action->setChecked(binding.value("active").toBool());
            connect(action,&QAction::triggered,this,[this,id] {
                if (!m_document.toggleMotion(id)) statusBar()->showMessage("Motion unavailable. Check the original placement and linked parts.",5000);
            });
        }
    });
    auto *help=menuBar()->addMenu(tr("&Help"));
    // A non-native menu owns its corner controls for their entire lifetime.
    // Never give the main-window toolbar layout an empty row to restore.
    m_toolbar=new QToolBar(tr("Tools"),menuBar());
    if(menuBar()->isNativeMenuBar())addToolBar(m_toolbar);
    // restoreState() can find nested QToolBars too. The menu corner
    // must never claim an old top-level "tools" row: it would be laid
    // out below its own parent and the commands would be clipped.
    m_toolbar->setObjectName(menuBar()->isNativeMenuBar()?"tools":"menu-commands");
    m_toolbar->setProperty("workspaceCommands",true);
    m_toolbar->setMovable(false);
    m_toolbar->setFloatable(false);
    m_toolbar->setIconSize(QSize(16,16));
    auto *wordmark=new QLabel("kriv",m_toolbar);
    wordmark->setObjectName("wordmark");
    m_toolbar->addWidget(wordmark);
    m_toolbar->addSeparator();
    auto *project=file->addAction(outlineIcon("file-plus"),tr("New project…"),QKeySequence::New,this,&Window::newProject);
    project->setObjectName("new-project");
    auto *newRoom=file->addAction(tr("&New room"),this,[this]{startSketch(false);});
    newRoom->setObjectName("file-new");
    newRoom->setStatusTip(tr("Create a plan from wall corners"));
    file->addAction(tr("&Open…"),QKeySequence::Open,this,&Window::openDialog)->setObjectName("file-open");
    file->addAction(tr("&Save"),QKeySequence::Save,this,[this]{save();})->setObjectName("file-save");
    file->addAction(tr("Save &As…"),QKeySequence::SaveAs,this,[this]{save(true);})->setObjectName("file-save-as");
    file->addSeparator();
    auto *browse=file->addAction(outlineIcon("layout-grid"),QCoreApplication::translate("LibraryStudio","Browse models…"),
                                 QKeySequence("Ctrl+Shift+L"),this,&Window::openLibraryStudio);
    browse->setObjectName("browse-furniture-library");
    // These bindings are discoverable under Controls even when the model
    // editor is closed. Only its own native workspace activates them.
    const auto localCommand=[this](const char *id,const char *text,const QKeySequence &key){
        auto *binding=new QAction(QCoreApplication::translate("LibraryStudio",text),this);
        binding->setObjectName(id);binding->setShortcut(key);
    };
    localCommand("library-find","Library: find models",QKeySequence::Find);
    localCommand("library-edit-model","Library: edit model",QKeySequence("Ctrl+E"));
    localCommand("library-save-place","Library: save and place",QKeySequence("Ctrl+Return"));
    auto *openLibrary=file->addAction(tr("Open furniture library…"),this,&Window::openFurnitureLibrary);
    openLibrary->setObjectName("open-furniture-library");
    auto *forgetLibrary=file->addAction(tr("Remove a furniture library…"),this,[this]{
        QSettings settings;
        auto paths=settings.value("catalog/manifests").toStringList();
        for (const auto &path : m_catalog->libraries())
            if (path!=studio::Model::manifestPath() && !paths.contains(path)) paths.append(path);
        if (paths.isEmpty()) {
            statusBar()->showMessage(tr("No added libraries to remove."),3500);
            return;
        }
        bool ok=false;
        const auto selected=QInputDialog::getItem(this,"Remove a furniture library",
            "Remove from the browser; existing furniture stays in your projects.",paths,0,false,&ok);
        if (!ok) return;
        m_catalog->detachLibrary(selected);
        m_catalog->refreshLibraries(*m_catalogCategory);
        if (m_rememberWorkspace) {
            paths.removeAll(selected);
            clearDisabledManifest(settings,selected);
            settings.setValue("catalog/manifests",paths);
        }
    });
    forgetLibrary->setObjectName("forget-furniture-library");
    file->addAction(tr("Import furniture GLB…"),this,&Window::importFurniture);
    file->addAction(tr("Export Blender scene…"),this,&Window::exportBlender);
    auto *render=file->addAction(tr("Render image…"),QKeySequence("F12"),this,&Window::renderImage);
    render->setObjectName("final-render");
    file->addSeparator();
    auto *example=file->addAction(tr("Open &example"),this,[this]{openPath(":/assets/demo.kriv");});
    example->setObjectName("open-example");
    file->addSeparator();
    file->addAction(tr("&Quit"),QKeySequence::Quit,this,&Window::close)->setObjectName("file-quit");
    auto *undo=m_document.undo.createUndoAction(this,tr("&Undo"));
    auto *redo=m_document.undo.createRedoAction(this,tr("&Redo"));
    undo->setShortcuts(QKeySequence::Undo); redo->setShortcuts(QKeySequence::Redo);
    undo->setObjectName("edit-undo"); redo->setObjectName("edit-redo");
    edit->addAction(undo); edit->addAction(redo);
    edit->addSeparator();
    auto *preferences=edit->addAction(tr("Preferences…"),QKeySequence("Ctrl+,"),this,[this]{UiPreferences::instance().showDialog(this);});
    preferences->setObjectName("interface-preferences-action");
    preferences->setMenuRole(QAction::PreferencesRole);
    edit->addSeparator();
    auto *transformAction=edit->addAction(tr("Exact transform…"),QKeySequence("Ctrl+T"),this,&Window::transformFurniture);
    transformAction->setObjectName("exact-transform");
    transformAction->setIcon(toolIcon(Glyph::Cube));
    edit->addAction(outlineIcon("trash"),tr("Delete selection"),QKeySequence::Delete,&m_document,&Document::removeSelection)->setObjectName("edit-delete");

    auto *group=new QActionGroup(this);
    group->setExclusive(true);
    m_selectAction=m_toolbar->addAction(toolIcon(Glyph::Pointer),tr("Select"));
    m_drawAction=m_toolbar->addAction(toolIcon(Glyph::Outline),tr("Draw room"));
    m_partitionAction=m_toolbar->addAction(toolIcon(Glyph::Partition),tr("Draw partition"));
    for (auto *action : {m_selectAction,m_drawAction,m_partitionAction}) {
        action->setCheckable(true); group->addAction(action); insert->addAction(action);
    }
    m_selectAction->setObjectName("tool-select");m_drawAction->setObjectName("tool-room");m_partitionAction->setObjectName("tool-partition");
    m_selectAction->setChecked(true);
    m_selectAction->setShortcut(QKeySequence("V"));
    m_drawAction->setShortcut(QKeySequence("D"));
    m_partitionAction->setShortcut(QKeySequence("P"));
    connect(m_selectAction,&QAction::triggered,this,[this]{m_plan->drawRoom(false);});
    connect(m_drawAction,&QAction::triggered,this,[this]{startSketch(false);});
    connect(m_partitionAction,&QAction::triggered,this,[this]{startSketch(true);});

    insert->addSeparator();
    auto *wallLayers=insert->addAction(tr("Wall layers…"),this,[this]{showWallLayers(m_document,m_plan->selectedWall(),this);});
    wallLayers->setObjectName("edit-wall-layers");
    auto *datumsAction=insert->addAction(tr("Construction axes and levels…"),this,[this]{showDatumsEditor(m_document,this);});
    datumsAction->setObjectName("edit-datums");
    auto *datumVisibility=view->addAction(tr("Construction axes"));datumVisibility->setObjectName("show-datums");datumVisibility->setCheckable(true);datumVisibility->setChecked(true);
    connect(datumVisibility,&QAction::toggled,m_plan,&Plan::showConstructionAxes);
    auto *door=insert->addAction(tr("Door opening"),QKeySequence("O"),this,[this]{setViewMode(ViewMode::Plan);m_plan->armOpening(false);});
    door->setObjectName("insert-door");
    insert->addAction(outlineIcon("window"),tr("Window opening"),QKeySequence("Shift+O"),this,[this]{setViewMode(ViewMode::Plan);m_plan->armOpening(true);})->setObjectName("insert-window");
    auto *measure=insert->addAction(tr("Assign measurement…"),QKeySequence("M"),this,&Window::assignMeasurement);
    measure->setObjectName("assign-measurement");
    auto *sweep=checks->addAction(tr("Door sweep"),QKeySequence("Shift+D"),this,&Window::showDoorSweep);
    sweep->setObjectName("check-door-sweep");
    auto *passage=checks->addAction(tr("Passage width…"),QKeySequence("Shift+P"),this,&Window::showWalkable);
    passage->setObjectName("check-passage");
    auto *placement=checks->addAction(tr("Planner"));
    placement->setObjectName("placement-policy");
    placement->setShortcut(QKeySequence("Alt+2"));
    placement->setAutoRepeat(false);
    placement->setCheckable(true);
    placement->setChecked(m_document.plannerPlacement());
    placement->setToolTip(tr("Planner uses snapping and checks fit. Free allows overlaps."));
    m_toolbar->addAction(placement);
    connect(placement,&QAction::toggled,this,[this](bool planner) {
        // A deliberate change of placement workflow leaves a latched camera
        // tool. Moving the view with middle mouse does not change tools.
        if(m_mode!=ViewMode::Plan && m_viewport->cameraToolActive())
            findChild<QAction *>("tool-move-object")->trigger();
        else m_viewport->cancelInteraction();
        m_document.setPlannerPlacement(planner);
        updateProperties();
        m_plan->update();
        m_viewport->update();
        updatePlacementWarning();
        const auto warning=m_placementWarning->toolTip();
        statusBar()->showMessage(warning.isEmpty()
            ? (planner?tr("Planner placement enabled."):tr("Free placement enabled.")) : warning,warning.isEmpty()?1200:7000);
    });

    m_toolbar->addSeparator();
    auto *fit=m_toolbar->addAction(toolIcon(Glyph::Fit),tr("Fit room"),this,[this]{m_plan->fit();m_viewport->fit();});
    fit->setObjectName("frame-room");
    fit->setShortcut(QKeySequence("F"));
    view->addAction(fit);
    auto *restore=view->addAction(tr("Reset perspective"),QKeySequence("Alt+0"),this,[this]{
        if(m_mode==ViewMode::Plan)setViewMode(m_last3D);
        m_viewport->isometricView();
    });
    restore->setObjectName("restore-perspective");restore->setAutoRepeat(false);
    auto *roomFocus=view->addMenu(tr("Focus on room"));roomFocus->setObjectName("focus-room");
    auto *remember=view->addAction(tr("Save camera view"),this,[this]{
        statusBar()->showMessage(m_viewport->saveCameraView()
            ? tr("Camera stored in this project. Save the file to keep it.")
            : tr("Cannot store this camera view."),4500);
    });
    remember->setObjectName("save-camera-view");
    auto *fly=view->addAction(tr("Fly camera"),QKeySequence("Shift+F"));
    fly->setObjectName("fly-camera");
    fly->setAutoRepeat(false);fly->setCheckable(true);
    fly->setShortcutContext(Qt::WidgetWithChildrenShortcut);m_viewport->addAction(fly);
    fly->setEnabled(m_mode!=ViewMode::Plan);
    fly->setToolTip(tr("WASD move, Q/E change height, mouse look, wheel changes speed and Shift boosts. Enter keeps the view; Esc restores it."));
    connect(fly,&QAction::triggered,this,[this,fly](bool active){
        if(active && m_mode!=ViewMode::Plan && m_viewport->startFlyCamera())return;
        if(active)statusBar()->showMessage(tr("Finish the current tool before entering Fly camera."),2500);
        m_viewport->finishFlyCamera();fly->setChecked(false);
    });
    connect(m_viewport,&Viewport::flyCameraChanged,fly,&QAction::setChecked);
    auto *recall=view->addAction(tr("Recall camera view"),this,[this]{
        if (!m_viewport->recallCameraView()) {
            statusBar()->showMessage(tr("The saved camera is no longer clear of the walls."),4500);
            return;
        }
        setViewMode(ViewMode::Rendered);
    });
    recall->setObjectName("recall-camera-view");
    auto *forget=view->addAction(tr("Remove saved view"),this,[this]{m_document.setSavedCamera({});});
    forget->setObjectName("remove-camera-view");
    const auto updateSavedView=[this,recall,forget] {
        const bool saved=m_document.data().contains("photoView");
        recall->setEnabled(saved);
        forget->setEnabled(saved);
    };
    connect(&m_document,&Document::changed,this,updateSavedView);
    updateSavedView();
    auto *placeCamera=view->addAction(tr("Place camera"),this,[this]{setViewMode(ViewMode::Plan);m_plan->armCameraPlacement();});placeCamera->setObjectName("place-camera");
    connect(m_plan,&Plan::cameraPlaced,this,[this](QPointF eye,QPointF target){
        if(m_viewport->placeCamera(eye,target)){setViewMode(ViewMode::Rendered);statusBar()->showMessage(tr("Camera placed."),3000);}
        else statusBar()->showMessage(tr("Place the camera clear of walls."),5000);
    });
    auto *eye=view->addAction(tr("Eye level"),this,[this]{setViewMode(ViewMode::Rendered);m_viewport->eyeLevel();});eye->setObjectName("eye-level");
    auto *interior=view->addAction(tr("Interior lighting"));interior->setObjectName("interior-lighting");interior->setCheckable(true);
    connect(interior,&QAction::triggered,this,[this](bool enabled){QString error;if(m_document.setInteriorLighting(enabled,&error))previewSceneLighting();else statusBar()->showMessage(error,4500);});
    connect(&m_document,&Document::changed,this,[this,interior]{const QSignalBlocker guard(interior);interior->setChecked(m_document.room().value("renderStyle")=="interior");interior->setEnabled(!outline(m_document.room()).isEmpty());});

    auto *soft=view->addAction(outlineIcon("sun"),tr("Window light"));soft->setObjectName("window-light");soft->setCheckable(true);
    connect(soft,&QAction::triggered,this,&Window::useWindowLight);
    connect(&m_document,&Document::changed,this,[this,soft]{
        soft->setEnabled(!outline(m_document.room()).isEmpty());
        soft->setChecked(m_document.room()["renderStyle"]=="interior" && m_document.room().contains("windowLook"));
    });
    auto *frameSelection=view->addAction(tr("Frame selection"),QKeySequence("."),this,[this] {
        if (m_mode==ViewMode::Plan) m_plan->frameSelection();
        else m_viewport->frameSelection();
    });
    frameSelection->setObjectName("frame-selection");
    m_toolbar->addSeparator();

    m_swapView=m_toolbar->addAction(toolIcon(Glyph::Cube),tr("Return to 3D"));
    m_swapView->setObjectName("swap-plan-3d");
    m_swapView->setText(tr("Plan / 3D"));
    m_swapView->setShortcut(QKeySequence("Alt+1"));
    m_swapView->setAutoRepeat(false);
    view->addAction(m_swapView);
    m_swapView->setIconText("3D view");
    if(auto *button=qobject_cast<QToolButton *>(m_toolbar->widgetForAction(m_swapView)))
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_swapView,&QAction::triggered,this,[this]{
        setViewMode(m_mode==ViewMode::Plan?m_last3D:ViewMode::Plan);
    });
    auto *planAction=view->addAction(tr("Plan"),QKeySequence("1"),this,[this]{setViewMode(ViewMode::Plan);});
    planAction->setObjectName("view-plan");
    view->addAction(outlineIcon("cube"),tr("Return to 3D"),QKeySequence("Ctrl+1"),this,[this]{setViewMode(m_last3D);})->setObjectName("return-to-3d");
    auto *shading=view->addMenu(tr("Viewport shading"));
    auto *group3D=new QActionGroup(this);
    m_shadingControls=new QFrame(m_viewportPage);
    m_shadingControls->setObjectName("viewport-shading");
    m_shadingControls->setAutoFillBackground(true);
    auto *row=new QHBoxLayout(m_shadingControls);
    row->setSpacing(2);
    row->setContentsMargins(4,4,4,4);
    const auto addShading=[&](ViewMode mode,const QString &label,const char *name,Glyph glyph,const char *shortcut){
        auto *action=shading->addAction(toolIcon(glyph),label);
        action->setCheckable(true);
        action->setObjectName(name);
        if (*shortcut) action->setShortcut(QKeySequence(shortcut));
        m_modes.append(action);
        group3D->addAction(action);
        connect(action,&QAction::triggered,this,[this,mode]{setViewMode(mode);});
        auto *button=new ViewportTool(m_shadingControls,mode==ViewMode::Wireframe
            ?ViewportTool::Face::FirstMode:ViewportTool::Face::Mode);
        button->setDefaultAction(action);
        button->setAccessibleName(label);
        button->setIconSize({20,20});
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setMinimumHeight(28);
        row->addWidget(button);
    };
    addShading(ViewMode::Wireframe,tr("Wireframe"),"view-wireframe",Glyph::Wireframe,"4");
    addShading(ViewMode::Solid,tr("Solid"),"view-solid",Glyph::Solid,"2");
    addShading(ViewMode::MaterialPreview,tr("Material"),"view-material",Glyph::Material,"5");
    addShading(ViewMode::Rendered,tr("Rendered"),"view-rendered",Glyph::Rendered,"3");
    m_modes[1]->setChecked(true);
    auto *compare=shading->addAction(tr("Compare with Rendered"),QKeySequence("Alt+3"),this,[this]{
        setViewMode(m_mode==ViewMode::Rendered?m_compareView:ViewMode::Rendered);
    });
    compare->setObjectName("swap-rendered");
    compare->setAutoRepeat(false);
    auto *shadingOptions=new QMenu(m_shadingControls);
    auto *optionsButton=new ViewportTool(m_shadingControls,ViewportTool::Face::Menu);
    optionsButton->setObjectName("viewport-shading-settings");
    optionsButton->setAccessibleName(tr("Viewport shading settings"));
    optionsButton->setToolTip(tr("Viewport shading settings"));
    // Use the shared trailing menu indicator. Mirroring the whole button also
    // mirrors its popup, putting shortcuts before commands in LTR languages.
    optionsButton->setPopupMode(QToolButton::InstantPopup);
    optionsButton->setMenu(shadingOptions);
    optionsButton->setIcon(outlineIcon("chevron-down"));
    optionsButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    optionsButton->setIconSize({16,16});
    optionsButton->setFixedSize(20,20);
    row->addWidget(optionsButton);
    auto *viewportLayout=static_cast<QGridLayout *>(m_viewportPage->layout());
    viewportLayout->addWidget(m_shadingControls,0,0,Qt::AlignRight|Qt::AlignTop);
    m_shadingControls->raise();
    view->addSeparator();
    auto *grid=view->addAction(tr("Grid"));
    grid->setObjectName("show-grid");
    grid->setCheckable(true);
    grid->setChecked(true);
    connect(grid,&QAction::toggled,m_plan,&Plan::showGrid);
    connect(grid,&QAction::toggled,m_viewport,&Viewport::showGrid);
    grid->setIcon(toolIcon(Glyph::Grid));grid->setToolTip(tr("Working grid in Plan and 3D"));
    row->insertWidget(0,[&]{auto *button=new ViewportTool(m_shadingControls);button->setDefaultAction(grid);button->setFixedSize(28,28);return button;}());
    m_toolbar->addSeparator();
    auto *library=m_library->toggleViewAction();
    library->setText(tr("Furniture library")); library->setIcon(toolIcon(Glyph::Library)); library->setShortcut(QKeySequence("L"));
    auto *properties=m_properties->toggleViewAction();
    properties->setText(tr("Properties")); properties->setIcon(toolIcon(Glyph::Properties)); properties->setShortcuts({QKeySequence("N"),QKeySequence("I")});
    m_toolbar->addAction(library); m_toolbar->addAction(properties);
    view->addAction(library); view->addAction(properties);
    auto *section=view->addAction(tr("Section plane…"),QKeySequence("Shift+C"),this,&Window::editSection);
    section->setObjectName("section-plane");
    section->setAutoRepeat(false);
    auto *cutToSelection=view->addAction(tr("Cut to selection"),this,[this]{
        if(m_mode==ViewMode::Plan)return;
        if(m_viewport->sectionAtSelection())m_viewport->setFocus();
        else statusBar()->showMessage(tr("Finish the current edit and select a visible object."),3500);
    });
    cutToSelection->setObjectName("cut-to-selection");
    cutToSelection->setAutoRepeat(false);
    cutToSelection->setToolTip(tr("Cut just in front of this object and pin the plane while arranging furniture."));
    auto *handles=view->addAction(tr("Section handles"),QKeySequence("Alt+4"),this,[this](bool visible){
        m_viewport->showSectionHandles(visible);
    });
    handles->setObjectName("toggle-section-handles");
    handles->setAutoRepeat(false);handles->setCheckable(true);
    auto *lightGraph=view->addAction(tr("Lighting nodes…"),QKeySequence("Shift+L"),this,[this]{toggleGraph("lighting");});
    lightGraph->setObjectName("open-light-graph");
    shadingOptions->addAction(fit);
    shadingOptions->addAction(section);
    shadingOptions->addAction(lightGraph);
    auto *materialGraph=view->addAction(tr("Material nodes…"),this,[this]{toggleGraph("material");});materialGraph->setObjectName("open-material-graph");shadingOptions->addAction(materialGraph);
    auto *geometryGraph=view->addAction(tr("Geometry nodes…"),this,[this]{toggleGraph("geometry");});geometryGraph->setObjectName("open-geometry-graph");shadingOptions->addAction(geometryGraph);
    for(auto *entry:{materialGraph,geometryGraph,lightGraph,section})entry->setCheckable(true);
    materialGraph->setShortcut(QKeySequence("Shift+M"));
    geometryGraph->setShortcut(QKeySequence("Shift+G"));
    for(auto *a:{materialGraph,geometryGraph,lightGraph})a->setAutoRepeat(false);
    auto *outliner=m_outliner->toggleViewAction();
    outliner->setShortcut(QKeySequence("Alt+O"));
    outliner->setIcon(outlineIcon("list-tree"));
    outliner->setIconText(tr("Scene"));
    outliner->setToolTip(tr("Show or hide the scene tree (Alt+O)"));
    m_toolbar->addAction(outliner);
    view->addAction(outliner);
    library->setIconText(tr("Library"));
    properties->setIconText(tr("Properties"));
    for (auto *action : {library,properties,outliner})
        if(auto *button=qobject_cast<QToolButton *>(m_toolbar->widgetForAction(action)))
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    view->addSeparator();
    view->addAction(tr("Show workbench"),QKeySequence("Ctrl+Shift+B"),this,&Window::showWorkbench)->setObjectName("show-workbench");
    auto *focus=view->addAction(outlineIcon("focus-2"),tr("Focus canvas"));
    focus->setObjectName("focus-canvas");focus->setCheckable(true);
    focus->setShortcut(QKeySequence("Ctrl+Shift+F"));
    focus->setToolTip(tr("Hide panels temporarily. Press again to restore your layout."));
    connect(focus,&QAction::toggled,this,[this](bool enabled){
        auto *tools=findChild<QAction *>("toggle-viewport-tools");
        if(enabled){
            m_beforeFocus=saveState(1);m_restoreTools=tools && tools->isChecked();
            for(auto *dock:findChildren<QDockWidget *>(QString{},Qt::FindDirectChildrenOnly))dock->hide();
            if(tools)tools->setChecked(false);
        }else if(!m_beforeFocus.isEmpty()){
            restoreState(m_beforeFocus,1);m_beforeFocus.clear();
            if(tools)tools->setChecked(m_restoreTools);
        }
        if(m_mode==ViewMode::Plan)m_plan->setFocus();else m_viewport->setFocus();
    });
    auto *cameraTools=new QActionGroup(this);cameraTools->setExclusive(true);
    const QStringList labels={tr("Move object"),tr("Orbit camera"),tr("Pan camera")};
    const Glyph icons[]={Glyph::Move,Glyph::Orbit,Glyph::Pan};
    const char *names[]={"tool-move-object","tool-orbit-camera","tool-pan-camera"};
    for(int i=0;i<3;++i){auto *action=view->addAction(toolIcon(icons[i]),labels[i]);action->setObjectName(names[i]);action->setCheckable(true);action->setChecked(i==0);cameraTools->addAction(action);
        action->setToolTip(i==0?tr("Drag the item in Planner. In Free, drag an arrow for one axis or a square for two."):i==1?tr("Orbit with the middle mouse button by default. Change it in Preferences under Navigation."):tr("Drag to pan. By default Shift and the middle button also pan. Scroll to zoom."));
        connect(action,&QAction::triggered,this,[this,i] {
            if(auto *brush=findChild<QAction *>("paint-wall-side"))brush->setChecked(false);
            m_viewport->setInteractionTool(i);
            syncPlannerActions();
        });
    }
    auto *turn=view->addAction(outlineIcon("rotate-3d"),tr("Rotate object"));
    turn->setCheckable(true);turn->setShortcut(QKeySequence("R"));turn->setObjectName("tool-turn-object");
    turn->setToolTip(tr("Drag the ring to rotate. Hold Shift for 15° steps."));
    cameraTools->addAction(turn);
    auto *moveTool=findChild<QAction *>("tool-move-object");
    connect(turn,&QAction::triggered,this,[this,moveTool]{
        if(m_mode!=ViewMode::Plan && m_viewport->interactionTool()==3){moveTool->trigger();return;}
        if(m_mode==ViewMode::Plan)setViewMode(m_last3D);
        findChild<QAction *>("paint-wall-side")->setChecked(false);
        m_viewport->setInteractionTool(3);
        syncPlannerActions();
        statusBar()->showMessage(tr("Select an object and drag its ring. Shift snaps, Esc cancels."),5000);
    });
    auto *grab=edit->addAction(outlineIcon("arrows-move"),tr("Move selection in 3D"),QKeySequence("G"),this,[this,moveTool]{
        if(m_document.selectedObject().isEmpty())return;
        if(m_mode==ViewMode::Plan)setViewMode(m_last3D);
        moveTool->trigger();m_viewport->startMove();
    });
    grab->setObjectName("grab-selection");grab->setShortcutContext(Qt::WidgetShortcut);
    m_viewport->addAction(grab);
    auto syncGrab=[this,grab]{grab->setEnabled(!m_document.selectedObject().isEmpty());};
    connect(&m_document,&Document::selectionChanged,this,syncGrab);syncGrab();
    auto *hold=new RadialHold(this);
    auto *wheel=edit->addAction(outlineIcon("transform"),tr("Transform wheel"),QKeySequence("T"),this,[this,turn,transformAction,moveTool,hold]{
        if(auto *palette=findChild<QAction *>("open-wall-palette");palette && palette->isEnabled()){
            palette->trigger();return;
        }
        if(m_document.selectedObject().isEmpty()){
            QWidget *canvas=m_mode==ViewMode::Plan?static_cast<QWidget *>(m_plan):static_cast<QWidget *>(m_viewport);
            m_viewport->openTransformWheel(turn,transformAction,moveTool,canvas,hold->gesture());return;
        }
        if(m_mode==ViewMode::Plan)setViewMode(m_last3D);
        m_viewport->openTransformWheel(turn,transformAction,moveTool,nullptr,hold->gesture());
    });
    wheel->setObjectName("transform-wheel-action");
    auto *copyItem=edit->addAction(outlineIcon("cube-plus"),tr("Duplicate furniture"),QKeySequence("Ctrl+D"),this,[this,moveTool]{
        if(m_document.selectedObject().isEmpty()){
            statusBar()->showMessage(tr("Select furniture to duplicate."),4000);return;
        }
        if(m_mode==ViewMode::Plan)setViewMode(m_last3D);
        moveTool->trigger();m_viewport->startDuplicate();
    });
    copyItem->setObjectName("duplicate-furniture");
    section->setIcon(toolIcon(Glyph::Section));
    auto *tools=view->addAction(tr("Toolbar"));
    tools->setShortcut(QKeySequence("Shift+T"));
    tools->setObjectName("toggle-viewport-tools");
    tools->setCheckable(true);
    tools->setChecked(true);
    // Keep the panel states first in both View menus. Reorder the existing
    // actions (including the user-assigned shortcuts) without deleting them.
    view->setObjectName("main-view-commands");
    const auto originalViewActions=view->actions();
    for(auto *a:originalViewActions)view->removeAction(a);
    const auto viewGroup=[view](std::initializer_list<QAction *> items) {
        if(!view->isEmpty())view->addSeparator();
        for(auto *entry:items)if(entry){
            // Qt uses the same slot for the icon and the check mark. Preserve
            // the icon on every toolbar but reserve this slot for real state.
            if(entry->isCheckable())entry->setIconVisibleInMenu(false);
            view->addAction(entry);
        }
    };
    viewGroup({tools,library,outliner,properties,focus,findChild<QAction *>("show-workbench")});
    viewGroup({materialGraph,geometryGraph,lightGraph});
    viewGroup({m_swapView,planAction,findChild<QAction *>("return-to-3d"),placement,shading->menuAction()});
    for(auto *a:shading->actions())if(a->isCheckable())a->setIconVisibleInMenu(false);
    viewGroup({grid,datumVisibility,section,cutToSelection,handles});
    viewGroup({fit,frameSelection,restore,roomFocus->menuAction(),moveTool,turn,findChild<QAction *>("tool-orbit-camera"),findChild<QAction *>("tool-pan-camera")});
    viewGroup({placeCamera,eye,remember,recall,forget});
    viewGroup({interior,soft});
    for(auto *a:originalViewActions)
        if(!a->isSeparator() && !view->actions().contains(a))view->addAction(a);
    auto *paint=new QMenu("&Paint",menuBar());
    menuBar()->insertMenu(help->menuAction(),paint);
    auto *brush=paint->addAction(tr("Paint wall side"));
    brush->setObjectName("paint-wall-side");
    brush->setIcon(kritaToolIcon("krita_tool_freehand"));
    brush->setCheckable(true);
    auto *palette=paint->addAction(tr("Wall palette…"),this,[this,hold]{m_viewport->showWallPalette(hold->gesture());});
    palette->setObjectName("open-wall-palette");
    palette->setIcon(kritaToolIcon("config-popup-palette"));
    palette->setShortcut(QKeySequence("Q"));
    palette->setShortcutContext(Qt::WindowShortcut);
    palette->setEnabled(false);
    hold->bind(wheel,palette);
    // A single physical press must not toggle a panel or restart an edit.
    // Text fields, navigation, undo/redo and wheel arrows still repeat.
    for(auto *action:{library,properties,outliner,tools,focus,turn,grab,copyItem,brush,grid,
                       datumVisibility,interior,soft,render,transformAction})action->setAutoRepeat(false);
    auto *canvas=paint->addAction(outlineIcon("rectangle"),tr("Wall canvas"),m_viewport,&Viewport::openWallCanvas);
    canvas->setObjectName("open-wall-canvas");canvas->setEnabled(false);
    canvas->setToolTip(tr("Select a wall side to edit it flat. Double-click opens the palette."));
    connect(brush,&QAction::toggled,this,[this,palette,canvas](bool enabled) {
        if (enabled && m_mode!=ViewMode::MaterialPreview && m_mode!=ViewMode::Rendered)
            setViewMode(ViewMode::MaterialPreview);
        if(enabled) {
            // Paint must own the left button even if Orbit/Pan was previously active.
            findChild<QAction *>("tool-move-object")->setChecked(true);
            m_viewport->setInteractionTool(0);
        }
        m_viewport->setWallPainting(enabled);
        palette->setEnabled(enabled && m_mode!=ViewMode::Plan);
        canvas->setEnabled(enabled && m_mode!=ViewMode::Plan);
    });
    m_toolbar->addAction(brush);
    addCadActions(file,insert);
    addDraftingActions(insert);
    help->addAction(tr("Controls"),this,[this] {
        setProperty("openControls",true);UiPreferences::instance().showDialog(this);setProperty("openControls",false);
    })->setObjectName("controls-dialog");
    help->addAction(tr("Default gestures"),this,[this] {
        QMessageBox::information(this,tr("kriv controls"),
            QStringList{
                tr("Plan and 3D   Alt+1 swaps views. Scroll to zoom. F fits the room. L, Alt+O and N toggle the library, scene and properties."),
                tr("Plan   Drag with the middle or right button to pan. Click a dimension to edit it in millimetres. D draws a room, P a partition. Shift keeps edges square. Enter closes the room."),
                tr("3D   Middle drag orbits. Shift + middle drag pans. Right-click for actions. Click an axis to align the view or drag the navigator to orbit."),
                tr("3D Planner   Click to select. Alt-click switches lights. Drag to place. Hold Ctrl for smooth movement on the same surface. Hold Alt while dragging a rug onto a wall to hang it. The wheel rotates held furniture or adjusts a mount gap."),
                tr("Free   Alt+2 changes placement mode. Drag a Move arrow or plane. G starts a move, X, Y or Z locks the axis. R rotates. Enter confirms and Esc cancels."),
                tr("Hold T, point to a command and release. Release in the centre to cancel. Ctrl+T opens exact input. While painting, hold Q for brushes or double-click to keep the palette open. Change shortcuts in Help → Controls.")
            }.join(QStringLiteral("\n\n")));
    });
}
QString Window::objectLabel(const QJsonObject &item) const {
    const auto name=item.value("name").toString();
    if(!item.contains("asset")) {
        for(const auto &entry:catalog())if(item.value("kind")==entry.kind&&name==QString::fromUtf8(entry.label))return catalogLabel(name);
        // Legacy default table is identifiable in the shipped seed. Other user names remain verbatim.
        if(item.value("kind")=="table"&&name=="Table") {
            static const QJsonArray defaults=[] {QFile f(":/assets/demo.kriv");return f.open(QIODevice::ReadOnly)?QJsonDocument::fromJson(f.readAll()).object().value("objects").toArray():QJsonArray{};}();
            for(const auto &raw:defaults){const auto seed=raw.toObject();if(seed.value("id")==item.value("id")&&seed.value("kind")==item.value("kind")&&seed.value("name")==name)return tr("Table");}
        }
    }
    return name;
}
QListWidget *Window::libraryList() const { return m_catalog; }
void Window::buildLibrary() {
    // Own the drop at dock level: its caption and folder button sit
    // outside the content widget, including when the dock is floating.
    m_library=new LocalJsonDropTarget<QDockWidget>(this,[this](const QString &path){
        return openFurnitureLibraryPath(path);
    });
    m_library->setWindowTitle(tr("Furniture library"));
    m_library->setObjectName("library");
    m_library->setAllowedAreas(Qt::LeftDockWidgetArea|Qt::RightDockWidgetArea);
    auto *content=new QWidget(m_library);
    content->setAutoFillBackground(true);
    auto *layout=new QVBoxLayout(content);
    layout->setContentsMargins(6,5,6,6);
    layout->setSpacing(4);
    m_catalogCategory=new QComboBox(content);
    m_catalogCategory->setObjectName("catalog-category");
    m_catalogCategory->setAccessibleName(tr("All categories"));
    connect(m_catalogCategory,&QComboBox::currentTextChanged,m_catalogCategory,&QWidget::setToolTip);
    m_catalogCategory->addItem(QCoreApplication::translate("LibraryStudio","All models"));
    m_catalogCategory->addItem(tr("Built-in"),QStringLiteral("Built-in"));
    auto *search=new LibrarySearch(content);
    search->setObjectName("catalog-search");
    search->addAction(outlineIcon("search"),QLineEdit::LeadingPosition);
    search->setAccessibleName(tr("Find furniture"));
    search->setPlaceholderText(tr("Search"));
    search->setClearButtonEnabled(true);
    m_catalog=new CatalogList(m_document,content);
    m_catalog->setObjectName("catalog-list");
    m_catalog->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_catalog,&QListWidget::customContextMenuRequested,this,[this](QPoint at){
        const auto index=QPersistentModelIndex(m_catalog->indexAt(at));
        if(!index.isValid())return;
        const auto target=m_document.selection();
        const auto previous=m_catalog->verticalScrollBar()->value();
        m_catalog->setCurrentIndex(index);
        m_catalog->verticalScrollBar()->setValue(previous);
        auto *menu=new QMenu(m_catalog);menu->setObjectName("catalog-context");
        connect(menu,&QMenu::aboutToHide,menu,&QObject::deleteLater);
        auto apply=[this,index,target](bool replace){
            if(!index.isValid() || index!=m_catalog->currentIndex() || (replace && m_document.selection()!=target))return;
            QString error;
            const auto kind=index.data(BuiltInKind).toString();
            bool ok=false;
            if(!kind.isEmpty()){
                ok=replace?m_document.replaceFurniture({{},m_document.candidate(kind,{})},&error,target)
                          :m_document.placeBuiltin(kind,&error);
            }else if(const auto *source=m_catalog->prepare(error)){
                ok=replace?m_document.replaceFurniture(*source,&error,target)
                          :m_document.placeFurniture(*source,{},&error);
            }
            if(!ok)statusBar()->showMessage(error,6000);
        };
        menu->addAction(tr("Place"),this,[apply]{apply(false);});
        auto *swap=menu->addAction(tr("Replace selected item"),this,[apply]{apply(true);});
        swap->setObjectName("catalog-replace-selection");
        swap->setEnabled(!m_document.selectedObject().isEmpty());
        swap->setToolTip(tr("In 3D, hold Alt while dragging onto an item to replace it."));
        menu->setToolTipsVisible(true);menu->popup(m_catalog->viewport()->mapToGlobal(at));
    });

    auto *preview=new QLabel(content);
    preview->setObjectName("catalog-supplied-preview");
    preview->setAlignment(Qt::AlignCenter);
    preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    preview->setFixedHeight(132);
    auto *sample=new Document(content);
    sample->newModel();sample->setPlannerPlacement(false);
    auto *modelPreview=new Viewport(*sample,content);
    modelPreview->setObjectName("catalog-model-preview");
    modelPreview->setFixedHeight(132);
    modelPreview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    modelPreview->frameCatalogueItem();
    modelPreview->hide();
    auto *details=new QLabel(content);
    details->setObjectName("catalog-details");
    connect(m_catalog,&CatalogList::unitsChanged,details,[details](QString text){
        details->setText(text.replace("  (","\n("));
    });
    details->setTextFormat(Qt::PlainText);
    details->setWordWrap(true);
    details->setMinimumHeight(details->fontMetrics().lineSpacing()*2+6);
    details->setAlignment(Qt::AlignCenter);
    auto *caption=new QLabel(content);caption->setTextFormat(Qt::PlainText);
    caption->setObjectName("catalog-title");caption->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    caption->setWordWrap(true);caption->setAlignment(Qt::AlignCenter);
    auto *place=new QPushButton(outlineIcon("cube-plus"),tr("Place"),content);
    place->setObjectName("catalog-place");
    auto filter=[this,search] {
        const auto words=search->text().simplified().split(' ',Qt::SkipEmptyParts);
        const auto category=m_catalogCategory->currentData().toString();
        for (int index=0;index<m_catalog->count();++index) {
            auto *item=m_catalog->item(index);
            const auto itemCategory=item->data(Category).toString();
            const auto searchable=item->text()+' '+itemCategory+' '+item->data(Tags).toString();
            const bool found=std::all_of(words.cbegin(),words.cend(),[&](const QString &word) {
                return searchable.contains(word,Qt::CaseInsensitive);
            });
            item->setHidden(!found || (!category.isEmpty() && category!=itemCategory));
        }
        if (m_catalog->currentItem() && m_catalog->currentItem()->isHidden()) m_catalog->setCurrentItem(nullptr);
    };
    auto *variants=new QComboBox(content);variants->setObjectName("catalog-variants");
    variants->setAccessibleName(tr("Textile variant"));variants->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    auto *replaceTextile=new QPushButton(tr("Replace selected textile"),content);replaceTextile->setObjectName("replace-textile");
    auto syncVariant=[this,variants,replaceTextile]{
        m_catalog->listVariants(variants,m_catalog->currentItem());
        replaceTextile->setVisible(m_catalog->matchesTextile(m_document.selectedObject()));
    };
    connect(m_catalog,&QListWidget::currentItemChanged,this,syncVariant);
    connect(&m_document,&Document::selectionChanged,this,syncVariant);
    connect(&m_document,&Document::changed,this,syncVariant);
    syncVariant();
    auto *toggleModel=new QToolButton(content);toggleModel->setObjectName("catalog-3d");
    toggleModel->setText(tr("3D preview"));toggleModel->setCheckable(true);
    auto showSelection=[preview,details,place,sample,modelPreview,toggleModel,caption](const QListWidgetItem *item) {
        caption->setVisible(item!=nullptr);caption->setText(item?item->text():QString());
        const bool external=item && item->data(AssetIndex).isValid();
        sample->newModel();
        const auto dpr=preview->devicePixelRatioF();
        auto image=external?catalogImage(item->data(Thumbnail).toString(),QSize(std::max(140,preview->parentWidget()->width()-16),132)*dpr):QPixmap{};
        if(!image.isNull())image.setDevicePixelRatio(dpr);
        preview->setPixmap(image);
        toggleModel->setChecked(false);toggleModel->setVisible(!image.isNull());
        const bool builtin=item && !external && sample->place(sample->candidate(item->data(BuiltInKind).toString(),{}));
        if(builtin) {
            modelPreview->setAccessibleName(item->text());
            modelPreview->frameCatalogueItem();
        }
        modelPreview->setVisible(builtin);
        // Reserve the same space during deferred GLB measurement so the
        // clicked row cannot scroll away between press and release.
        preview->setVisible(external);
        details->setVisible(item!=nullptr);
        details->setText(item?(external?item->data(Category).toString():QString(item->toolTip()).replace("  (","\n(")):QString{});
        place->setVisible(external);
    };
    // A preview never owns scrolling. When the initial selection opens
    // the detail area below the list, reveal a clipped row once on the
    // same event. No timer may pull the list back after a wheel gesture.
    connect(search,&QLineEdit::textChanged,this,filter);
    connect(m_catalogCategory,&QComboBox::currentIndexChanged,this,filter);
    connect(m_catalog,&QListWidget::currentItemChanged,this,[this,showSelection,layout](QListWidgetItem *item){
        auto *bar=m_catalog->verticalScrollBar();
        const int top=bar->value();
        showSelection(item);
        if(!item || !m_catalog->isVisible())return;
        layout->activate();
        if(bar->value()!=top)bar->setValue(top);
        const auto target=m_catalog->visualItemRect(item);
        if(target.bottom()>m_catalog->viewport()->height() && target.top()>=0)
            m_catalog->scrollToItem(item,QAbstractItemView::EnsureVisible);
    });
    auto measure=[this,details,sample,modelPreview,preview] {
        QString error;
        const auto *prepared=m_catalog->prepare(error);
        if (!prepared) {
            if (!error.isEmpty()) details->setText(error);
            return prepared;
        }
        const auto &item=prepared->item;
        if((preview->isHidden() || preview->pixmap().isNull()) && modelPreview->isHidden()) {
            if(sample->objects().isEmpty()){
                if(!sample->placeFurniture(*prepared,QPointF{},&error)){details->setText(error);return prepared;}
                modelPreview->setAccessibleName(item.value("name").toString());
                modelPreview->frameCatalogueItem();
            }
            preview->hide();modelPreview->show();
            const QPersistentModelIndex row(m_catalog->currentIndex());
            const auto id=row.data(PreviewKey).toString();
            if(preview->pixmap().isNull())QTimer::singleShot(65,modelPreview,[this,row,id,modelPreview]{
                if(!row.isValid() || row!=m_catalog->currentIndex() || !modelPreview->isVisible() || !modelPreview->ready())return;
                auto *delegate=static_cast<CatalogThumbnails *>(m_catalog->itemDelegate());
                if(id.isEmpty() || row.data(PreviewKey).toString()!=id)return;
                const auto image=modelPreview->grabFramebuffer();
                if(!row.isValid() || row.data(PreviewKey).toString()!=id)return;
                delegate->remember(id,image);
                const auto dirty=m_catalog->visualRect(row).intersected(m_catalog->viewport()->rect());
                if(!dirty.isEmpty())m_catalog->viewport()->update(dirty);
            });
        }
        details->setText(CatalogList::detailSize(item["w"].toDouble(),item["d"].toDouble(),item["h"].toDouble()).replace("  (","\n("));
        return prepared;
    };
    connect(toggleModel,&QToolButton::clicked,this,[toggleModel,modelPreview,preview,measure](bool checked){
        if(checked){
            preview->hide();
            if(!measure() || modelPreview->isHidden()){toggleModel->setChecked(false);preview->show();}
        }else {modelPreview->hide();preview->show();}
    });
    auto *measureSelection=new QTimer(content);
    measureSelection->setSingleShot(true);
    measureSelection->setInterval(120);
    connect(measureSelection,&QTimer::timeout,this,[measure] { measure(); });
    connect(m_catalog,&QListWidget::currentItemChanged,this,[measureSelection,details](QListWidgetItem *item) {
        measureSelection->stop();
        if (item && item->data(AssetIndex).isValid()) {
            details->setText(tr("Measuring this model…"));
            measureSelection->start();
        }
    });
    connect(variants,&QComboBox::activated,this,[this,variants,showSelection,syncVariant,measureSelection](int i){
        m_catalog->chooseVariant(variants->itemData(i).toInt());
        showSelection(m_catalog->currentItem());syncVariant();measureSelection->start();
    });
    connect(replaceTextile,&QPushButton::clicked,this,[this,details,measure]{
        if(!m_catalog->matchesTextile(m_document.selectedObject()))return;
        if(const auto *source=measure()){
            QString reason;if(!m_document.replaceTextile(*source,&reason))details->setText(reason);
        }
    });
    connect(m_catalog,&QListWidget::itemDoubleClicked,this,[measure,measureSelection] {
        measureSelection->stop();
        measure();
    });
    connect(place,&QPushButton::clicked,this,[this,measure,details] {
        const auto *prepared=measure();
        if (!prepared) return;
        QString error;
        if (m_document.placeFurniture(*prepared,{},&error))
            statusBar()->showMessage(tr("Placed %1.").arg(prepared->item.value("name").toString()),5000);
        else details->setText(error);
    });
    showSelection(nullptr);
    auto *addLibrary=new ViewportTool(content,ViewportTool::Face::Rail);
    addLibrary->setObjectName("catalog-add-library");
    addLibrary->setToolTip(tr("Open furniture library…"));
    connect(addLibrary,&QPushButton::clicked,this,&Window::openFurnitureLibrary);
    auto *categories=new QHBoxLayout;
    categories->setSpacing(4);
    addLibrary->setText(QString());
    addLibrary->setIcon(outlineIcon("folders"));
    addLibrary->setAccessibleName(tr("Open furniture library…"));
    addLibrary->setFixedSize(25,25);
    m_catalogCategory->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    categories->addWidget(m_catalogCategory,1);
    auto *browse=new ViewportTool(content,ViewportTool::Face::Rail);
    browse->setObjectName("catalog-browse");browse->setFixedSize(25,25);
    browse->setIcon(outlineIcon("zoom-scan"));
    browse->setAccessibleName(QCoreApplication::translate("LibraryStudio","Browse models…"));
    browse->setToolTip(browse->accessibleName()+"  (Ctrl+Shift+L)");
    connect(browse,&QToolButton::clicked,this,&Window::openLibraryStudio);
    categories->addWidget(browse);
    // Align the list mode with Browse, directly above the results.
    layout->addLayout(categories);
    auto *searchRow=new QHBoxLayout;
    searchRow->setSpacing(4);
    auto *tiles=new ViewportTool(content,ViewportTool::Face::Rail);
    tiles->setObjectName("catalog-tiles");
    tiles->setCheckable(true);
    tiles->setAccessibleName(tr("Thumbnail grid"));
    tiles->setToolTip(tr("Switch to grid"));
    tiles->setFixedSize(25,25);
    tiles->setIcon(outlineIcon("layout-grid"));
    connect(tiles,&QToolButton::toggled,tiles,[tiles](bool grid){
        tiles->setToolTip(grid?tr("Switch to list"):tr("Switch to grid"));
    });
    connect(tiles,&QToolButton::toggled,m_catalog,&CatalogList::setThumbnails);
    searchRow->addWidget(search,1);
    searchRow->addWidget(tiles);
    layout->addLayout(searchRow);
    layout->addWidget(m_catalog,1);
    layout->addWidget(variants);
    layout->addWidget(replaceTextile);
    layout->addWidget(preview);
    layout->addWidget(modelPreview);
    layout->addWidget(caption);
    layout->addWidget(details);
    auto *placementRow=new QHBoxLayout;placementRow->setContentsMargins(0,0,0,0);placementRow->setSpacing(3);
    placementRow->addWidget(toggleModel);placementRow->addWidget(place,1);layout->addLayout(placementRow);
    m_library->setWidget(content);
    addDockWidget(Qt::LeftDockWidgetArea,m_library);
    content->setMinimumWidth(172);
    m_library->hide();
}
void Window::openLibraryStudio(){
    if(auto *existing=findChild<QDialog *>("library-studio");existing && existing->isVisible()){
        existing->raise();existing->activateWindow();return;
    }
    QVector<studio::Entry> entries;
    for(const auto &item:catalog()){
        const auto kind=QString::fromLatin1(item.kind);
        LibraryAsset asset{kind,catalogLabel(item.label),studio::builtinCategory(kind),{},{},{},1.,0};
        if(kind=="lamp")asset.light={{"height",.83},{"on",true}};
        if(kind=="rug")asset.behavior={{"type","textile"},{"state","flat"},{"placement","floor"},
                                      {"turn",0},{"familyId","rug"}};
        entries.append({":builtin",tr("Built-in"),kind,asset});
    }
    const auto path=studio::Model::manifestPath();
    for(auto i=m_catalog->attached().cbegin();i!=m_catalog->attached().cend();++i){
        const auto title=i.key()==path?QCoreApplication::translate("LibraryStudio","My models"):i->name;
        for(const auto &asset:i->assets)entries.append({i.key(),title,{},asset});
    }
    auto *selected=m_catalog->currentItem();
    const auto initial=selected?selected->data(PreviewKey).toString():QString{};
    const auto kind=selected?selected->data(BuiltInKind).toString():QString{};
    const auto key=kind.isEmpty()?initial:QString(":builtin")+QChar(0)+kind;
    auto place=[this](const studio::Entry &entry,QString &error){
        if(entry.kind.isEmpty()){
            auto prepared=prepareLibraryAsset(m_document,entry.asset,error);
            if(!prepared || !m_document.placeFurniture(*prepared,{},&error))return false;
        } else if(!m_document.placeBuiltin(entry.kind,&error))return false;
        statusBar()->showMessage(tr("Placed %1.").arg(entry.asset.name),5000);
        return true;
    };
    auto saved=[this,path](const AssetLibrary &library){
        const auto *selected=m_catalog->currentItem();
        const auto key=selected?selected->data(PreviewKey).toString():QString{};
        const auto kind=selected?selected->data(BuiltInKind).toString():QString{};
        auto *bar=m_catalog->verticalScrollBar();
        const auto scroll=bar->value();
        m_catalog->attachLibrary(path,library);
        m_catalog->refreshLibraries(*m_catalogCategory);
        for(int i=0;i<m_catalog->count();++i){
            auto *item=m_catalog->item(i);
            if((!key.isEmpty() && item->data(PreviewKey).toString()==key) ||
               (!kind.isEmpty() && item->data(BuiltInKind).toString()==kind)){
                m_catalog->setCurrentRow(i);break;
            }
        }
        bar->setValue(scroll);
    };
    auto import=[this](const QString &path){
        QVector<studio::Entry> imported;
        auto *source=findChild<QDialog *>("library-studio");
        if(!openFurnitureLibraryPath(path,source))return imported;
        const auto manifest=QFileInfo(path).canonicalFilePath();
        const auto it=m_catalog->attached().constFind(manifest);
        if(it==m_catalog->attached().cend())return imported;
        for(const auto &asset:it->assets)imported.append({manifest,it->name,{},asset});
        return imported;
    };
    auto *dialog=studio::createLibraryStudio(this,std::move(entries),key,Viewport::builtinGeometry,place,saved,import);
    dialog->open();
}
void Window::openFurnitureLibrary() {
    const auto path=QFileDialog::getOpenFileName(this,tr("Open furniture library"),{},tr("Asset library (*.json)"));
    if (!path.isEmpty()) openFurnitureLibraryPath(path);
}
bool Window::openFurnitureLibraryPath(const QString &path,QWidget *source) {
    auto reject=[&](const QString &error){
        QMessageBox::warning(source?source:this,tr("Furniture library"),error.toHtmlEscaped());
        return false;
    };
    const auto manifest=QFileInfo(path).canonicalFilePath();
    QString error;
    auto library=loadAssetLibrary(manifest,error);
    if(!library)return reject(error);
    if(m_rememberWorkspace){
        // Match Preferences and startup. A successful import must not
        // disappear on the next launch as an unregistered 33rd pack.
        QSettings settings;
        const auto previous=settings.value("catalog/manifests");
        const auto disabled=settings.value("catalog/disabled");
        auto paths=previous.toStringList();
        if(!paths.contains(manifest)){
            if(paths.size()>=32)return reject(tr("Remove a library in Preferences before adding another. The limit is 32."));
            paths.append(manifest);
            settings.setValue("catalog/manifests",paths);
        }
        clearDisabledManifest(settings,manifest);
        settings.sync();
        if(settings.status()!=QSettings::NoError){
            if(previous.isValid())settings.setValue("catalog/manifests",previous);
            else settings.remove("catalog/manifests");
            if(disabled.isValid())settings.setValue("catalog/disabled",disabled);
            else settings.remove("catalog/disabled");
            return reject(tr("Could not save the library in your profile."));
        }
    }
    const auto name=library->name;
    m_catalog->attachLibrary(manifest,std::move(*library));
    const int count=m_catalog->refreshLibraries(*m_catalogCategory);
    if(!source){m_library->show();m_library->raise();}
    statusBar()->showMessage(tr("%1 added. %2 models across loaded libraries").arg(name).arg(count),5000);
    return true;
}
#include "welcome.inc"
bool Window::openPath(const QString &path) {
    if (!canReplace()) return false;
    QString error;
    QElapsedTimer timer; timer.start();
    if (!m_document.load(path,&error)) {
        QMessageBox::warning(this,tr("Open document"),error);
        return false;
    }
    removeRecovery();
    m_lastOpenMs=timer.elapsed();
    rememberProject(path);
    m_plan->drawRoom(false);
    m_selectAction->setChecked(true);
    m_plan->fit(); m_viewport->fit();
    return true;
}
void Window::openDialog() {
    const auto path=QFileDialog::getOpenFileName(this,tr("Open document"),{},tr("kriv documents (*.kriv);;All files (*)"));
    if (!path.isEmpty()) openPath(path);
}
bool Window::savePath(const QString &path) {
    QString error;
    QElapsedTimer timer; timer.start();
    if (!m_document.save(path,&error)) {
        QMessageBox::warning(this,tr("Save room"),error);
        return false;
    }
    removeRecovery();
    m_lastSaveMs=timer.elapsed();
    rememberProject(path);
    statusBar()->showMessage(tr("Saved %1").arg(QFileInfo(path).fileName()),3200);
    return true;
}
bool Window::save(bool choosePath) {
    auto path=m_document.path();
    if (path.isEmpty() || choosePath)
        path=QFileDialog::getSaveFileName(this,tr("Save room"),m_document.name()+".kriv",tr("kriv rooms (*.kriv)"));
    if (path.isEmpty()) return false;
    if (!path.endsWith(".kriv",Qt::CaseInsensitive)) path+=".kriv";
    return savePath(path);
}
bool Window::canReplace() {
    if (!m_document.dirty()) return true;
    const auto choice=QMessageBox::warning(this,tr("Unsaved room"),tr("Save changes to “%1”?").arg(m_document.name()),
        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Save);
    return choice==QMessageBox::Discard || (choice==QMessageBox::Save && save());
}
void Window::showWorkbench() {
    if(auto *focus=findChild<QAction *>("focus-canvas"))focus->setChecked(false);
    if(auto *tools=findChild<QAction *>("toggle-viewport-tools")) tools->setChecked(true);
    m_library->show();
    m_outliner->show();
    m_properties->show();
    resizeDocks({m_library,m_properties},{216,284},Qt::Horizontal);
}
void Window::restoreWorkspace() {
    m_rememberWorkspace=true;
    // At high scale leave the small canvas usable while keeping named toolbar access.
    const bool wide=width()>=1120;
    QSettings settings;
    const auto manifests=enabledManifests(settings);
    int unavailable=0;
    for (const auto &path : manifests.first(std::min<qsizetype>(32,manifests.size()))) {
        QString error;
        auto library=loadAssetLibrary(path,error);
        if (library) m_catalog->attachLibrary(path,std::move(*library));
        else ++unavailable;
    }
    const auto local=studio::Model::manifestPath();
    if(QFileInfo::exists(local)){
        QString error;
        if(auto library=loadAssetLibrary(local,error))m_catalog->attachLibrary(local,std::move(*library));
        else ++unavailable;
    }
    if (!m_catalog->libraries().isEmpty()) m_catalog->refreshLibraries(*m_catalogCategory);
    if (unavailable) statusBar()->showMessage(tr("%1 furniture libraries unavailable. Already placed items are safe.").arg(unavailable),6000);
    const auto key=wide?"workspace/wide":"workspace/compact";
    const auto state=settings.value(key).toByteArray();
    if (!state.isEmpty() && restoreState(state,1)) return;
    showWorkbench();
}
void Window::closeEvent(QCloseEvent *event) {
    // A running job has its own cooperative shutdown and atomic save.
    // Cancel it before considering the user's unsaved project.
    if(m_finalRender){
        const bool busy=m_finalRender->running();
        m_finalRender->reject();
        if(busy || m_finalRender){event->ignore();return;}
    }
    if (!canReplace()) { event->ignore(); return; }
    if (m_rememberWorkspace) {
        QSettings settings;
        settings.setValue(width()>=1120?"workspace/wide":"workspace/compact",m_beforeFocus.isEmpty()?saveState(1):m_beforeFocus);
    }
    removeRecovery();
    event->accept();
}
void Window::setViewMode(ViewMode mode) {
    if(mode!=m_mode && m_viewport)m_viewport->cancelInteraction();
    if(mode==ViewMode::Rendered && m_mode!=mode)m_compareView=m_mode;
    if(m_mode!=mode)m_viewport->finishFlyCamera();
    m_mode=mode;
    if(auto *fly=findChild<QAction *>("fly-camera"))fly->setEnabled(mode!=ViewMode::Plan);
    if(mode==ViewMode::Plan || mode==ViewMode::Wireframe || mode==ViewMode::Solid)
        if(auto *paint=findChild<QAction *>("paint-wall-side")) paint->setChecked(false);
    if (auto *palette=findChild<QAction *>("open-wall-palette"))
        palette->setEnabled(mode!=ViewMode::Plan && findChild<QAction *>("paint-wall-side")->isChecked());
    const auto isPlan=mode==ViewMode::Plan;
    m_swapView->setToolTip(isPlan?tr("Return to 3D"):tr("Plan"));
    m_swapView->setIconText(isPlan?"3D view":tr("Plan"));
    m_swapView->setIcon(toolIcon(isPlan?Glyph::Cube:Glyph::Plan));
    if (isPlan) {
        m_stack->setCurrentWidget(m_plan);
        m_plan->setFocus();
    } else {
        m_plan->cancelCadPlacement();
        m_last3D=mode;
        const int index=mode==ViewMode::Wireframe?0:mode==ViewMode::Solid?1:mode==ViewMode::MaterialPreview?2:3;
        m_modes[index]->setChecked(true);
        m_viewport->setShading(mode);
        m_stack->setCurrentWidget(m_viewportPage);
        m_viewport->setFocus();
    }
    updateWorkspacePresentation();
}
void Window::newProject() {
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Create new project"));
    dialog.setObjectName("new-project-dialog");
    auto *layout=new QGridLayout(&dialog);
    auto *templates=new QListWidget(&dialog);
    templates->setObjectName("project-templates");
    templates->setMinimumWidth(148);
    templates->setMaximumWidth(210);
    templates->setSpacing(3);
    struct Template { QString label,icon; double width,depth,height,wall; };
    const Template options[]={
        {tr("Room"),"polygon",4,3,2.7,.20},
        {tr("Studio"),"sofa",6,4.5,2.8,.20},
        {tr("Workshop"),"desk",8,6,3.2,.25},
        {tr("Empty model"),"cube",0,0,0,0}
    };
    for(const auto &entry:options)new QListWidgetItem(outlineIcon(entry.icon),entry.label,templates);
    layout->addWidget(templates,0,0,2,1);
    auto *box=new QGroupBox(tr("Interior dimensions"),&dialog);
    auto *form=new QFormLayout(box);
    const double units=displayUnitScale();
    auto field=[&](QString label,const char *id,double lo,double hi) {
        auto *spin=new QDoubleSpinBox(box);
        spin->setObjectName(id);
        spin->setDecimals(units==1?4:1);
        spin->setRange(lo*units,hi*units);
        spin->setSingleStep(.01*units);
        spin->setSuffix(displayUnitSuffix());
        spin->setMinimumWidth(140);
        form->addRow(label,spin);
        return spin;
    };
    auto *width=field(tr("Inside width"),"inside-width",1,50);
    auto *depth=field(tr("Inside depth"),"inside-depth",1,50);
    auto *height=field(tr("Ceiling height"),"new-height",2,6);
    auto *wall=field(tr("Wall thickness"),"new-thickness",.06,.50);
    layout->addWidget(box,0,1);
    auto *summary=new QLabel(&dialog);
    summary->setObjectName("project-summary");
    summary->setWordWrap(true);
    layout->addWidget(summary,1,1);
    auto refresh=[=] {
        summary->setText(templates->currentRow()==3
            ?tr("Start with a profile (G) or draw a room (D).")
            :tr("Finished area %L1 m²").arg((width->value()/units)*(depth->value()/units),0,'f',2));
    };
    for(auto *spin:{width,depth})connect(spin,&QDoubleSpinBox::valueChanged,&dialog,refresh);
    connect(templates,&QListWidget::currentRowChanged,&dialog,[=](int i) {
        if(i<0 || i>=4)return;
        box->setEnabled(i!=3);
        if(i!=3) {
            const auto &entry=options[i];
            width->setValue(entry.width*units);
            depth->setValue(entry.depth*units);
            height->setValue(entry.height*units);
            wall->setValue(entry.wall*units);
        }
        refresh();
    });
    templates->setCurrentRow(0);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel,&dialog);
    auto *create=buttons->addButton(tr("Create"),QDialogButtonBox::AcceptRole);
    create->setObjectName("create-project");
    create->setDefault(true);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    layout->addWidget(buttons,2,0,1,2);
    layout->setColumnStretch(1,1);
    width->setFocus();
    width->selectAll();
    if(dialog.exec()!=QDialog::Accepted || !canReplace())return;
    QString error;
    if(templates->currentRow()==3)m_document.newModel();
    else if(!m_document.newRectangle(width->value()/units,depth->value()/units,
                                     height->value()/units,wall->value()/units,&error)) {
        QMessageBox::warning(this,tr("Create new project"),error);
        return;
    }
    removeRecovery();
    if(m_recoveryTimer && m_document.dirty())m_recoveryTimer->start();
    setViewMode(ViewMode::Plan);
    if(auto *placement=findChild<QAction *>("placement-policy"))
        placement->setChecked(userPreference("viewport/defaultPlacement").toString()=="planner");
    emit startupDefaultsRequested();
    m_plan->drawRoom(false);
    m_selectAction->setChecked(true);
    m_plan->fit();
    m_viewport->fit();
}
void Window::startSketch(bool partition) {
    if (!partition && !m_document.canAddFirstRoom() && !canReplace()) { m_selectAction->setChecked(true); return; }
    setViewMode(ViewMode::Plan);
    if (partition) {
        m_partitionAction->setChecked(true);
        m_plan->drawPartition();
    } else {
        m_drawAction->setChecked(true);
        m_plan->drawRoom(true);
    }
}
void Window::setSummary() {
    const auto filled=finishedArea(m_document.room());
    setWindowTitle(m_document.name()+"[*]");
    setWindowModified(m_document.dirty());
    const auto count=m_document.objects().size();
    const auto objects=tr("%n object(s)",nullptr,count);
    m_summary->setToolTip(areazones::description(areazones::report(m_document.room()),displayPrecision()));
    m_objectCount->setText(objects);
    m_summary->setVisible(!outline(m_document.room()).isEmpty());
    m_summary->setText(tr("%L1 m² finished").arg(filled,0,'f',displayPrecision()));
    m_objectCount->setToolTip(QString("%1 exact drafting entities").arg(m_document.drafting().size()));
    updateProperties();
    rebuildOutliner();
    updatePlacementWarning();
}
void Window::updatePlacementWarning() {
    QString warning;
    if (m_document.plannerPlacement()) {
        for (const auto &value : m_document.objects()) {
            const auto item=value.toObject();
            if (isCad(item) && !item.value("roomPlaced").toBool()) continue;
            QString reason;
            if (m_document.fits(item,&reason)) continue;
            warning=item.value("name").toString()+": "+reason;
            break;
        }
    }
    m_placementWarning->setText(warning.isEmpty()?QString{}:tr("Placement conflict"));
    m_placementWarning->setToolTip(warning.toHtmlEscaped());
    m_placementWarning->setVisible(!warning.isEmpty());
}
void Window::renderImage() {
    m_viewport->finishFlyCamera();
    if(m_finalRender){m_finalRender->setFocus();return;}
    if(m_viewport->holdingItem() || !m_viewport->placementPreview().isEmpty()){
        statusBar()->showMessage(tr("Finish placement or press Esc before opening Photo."),3000);return;
    }
    const auto previous=m_mode;
    const auto last3D=m_last3D;
    const auto comparison=m_compareView;
    if(previous==ViewMode::Plan)setViewMode(ViewMode::Rendered);
    const auto camera=m_viewport->workingCamera();
    const auto docks=saveState(1);
    QList<QPointer<QWidget>> chrome;
    auto park=[&chrome](QWidget *widget){
        if(widget && !widget->isHidden()){chrome<<widget;widget->hide();}
    };
    // Reuse the main editor surface rather than overlaying a modal window.
    // Save the dock layout first, including splitters, tabs and float state.
    park(m_toolbar);park(menuBar());park(statusBar());
    park(m_editorHeaderGroup);park(findChild<QWidget *>("viewport-toolbar"));
    for(auto *dock:findChildren<QDockWidget *>(QString{},Qt::FindDirectChildrenOnly))dock->hide();
    auto *page=new FinalRenderDialog(*m_viewport,m_stack,&m_document);
    m_finalRender=page;page->setObjectName("final-render-dialog");
    m_stack->addWidget(page);m_stack->setCurrentWidget(page);
    connect(page,&QDialog::finished,this,[this,page,camera,previous,last3D,comparison,docks,chrome](int){
        if(m_finalRender!=page)return;
        m_finalRender=nullptr;
        page->setObjectName({});m_stack->removeWidget(page);page->deleteLater();
        camera();
        for(const auto &control:chrome)if(control)control->show();
        restoreState(docks,1);
        setViewMode(previous);m_last3D=last3D;m_compareView=comparison;
        if(previous!=ViewMode::Plan)m_viewport->update();
    });
    page->show();
    page->findChild<QToolButton *>("back-to-editor")->setFocus(Qt::OtherFocusReason);
}

}

#include "window.moc"
