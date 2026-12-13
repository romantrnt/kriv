#include "ui_icons.hpp"
#include "user_settings.hpp"
#include "window.hpp"
#include "ui_preferences.hpp"
#include "asset_library.hpp"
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
#include <QScrollBar>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSettings>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace kriv {
namespace {
enum CatalogRole { BuiltInKind=Qt::UserRole, AssetIndex, Category, Tags, Thumbnail };
QString catalogLabel(const QString &source) {
    static const char *labels[]={QT_TRANSLATE_NOOP("Catalog","Sofa"),QT_TRANSLATE_NOOP("Catalog","Coffee table"),QT_TRANSLATE_NOOP("Catalog","Armchair"),QT_TRANSLATE_NOOP("Catalog","Bed"),QT_TRANSLATE_NOOP("Catalog","Bookshelf"),QT_TRANSLATE_NOOP("Catalog","Floor lamp"),QT_TRANSLATE_NOOP("Catalog","Plant"),QT_TRANSLATE_NOOP("Catalog","Rug"),QT_TRANSLATE_NOOP("Catalog","Desk"),QT_TRANSLATE_NOOP("Catalog","Sideboard"),QT_TRANSLATE_NOOP("Catalog","Side table"),QT_TRANSLATE_NOOP("Catalog","Stool"),QT_TRANSLATE_NOOP("Catalog","Books"),QT_TRANSLATE_NOOP("Catalog","Vase"),QT_TRANSLATE_NOOP("Catalog","Radio"),QT_TRANSLATE_NOOP("Catalog","Picture")};
    for(const auto *label:labels)if(source==QString::fromUtf8(label))return QCoreApplication::translate("Catalog",label);
    return source;
}



QPixmap catalogImage(const QString &path,QSize limit) {
    if (path.isEmpty()) return {};
    QImageReader reader(path);
    const auto size=reader.size();
    if (!size.isValid() || size.width()>4096 || size.height()>4096) return {};
    reader.setScaledSize(size.scaled(limit,Qt::KeepAspectRatio));
    return QPixmap::fromImage(reader.read());
}

class CatalogThumbnails final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void clearCache() { m_cache.clear(); }

protected:
    void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option,index);
        const auto path=index.data(Thumbnail).toString();
        if (path.isEmpty()) return;
        auto *icon=m_cache.object(path);
        if (!icon) {
            const auto image=catalogImage(path,QSize(112,84));
            icon=new QIcon(image.isNull()?QIcon(":/assets/icons/tabler/box.svg"):QIcon(image));
            m_cache.insert(path,icon);
        }
        option->icon=*icon;
    }

private:
    mutable QCache<QString,QIcon> m_cache{160};
};
}

class CatalogList final : public QListWidget {
    Q_OBJECT
public:
    CatalogList(Document &document,QWidget *parent) : QListWidget(parent),m_document(document) {
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::CopyAction);
        setIconSize(QSize(28,23));
        setUniformItemSizes(true);
        setItemDelegate(new CatalogThumbnails(this));
        for (const auto &entry : catalog()) {
            auto *item=new QListWidgetItem(QIcon(":/assets/icons/"+QString(entry.kind)+".svg"),catalogLabel(entry.label),this);
            item->setData(BuiltInKind,entry.kind);
            item->setData(Category,QStringLiteral("Built-in"));
            item->setToolTip(tr("%1 × %2 × %3  (W × D × H)").arg(displayLength(entry.width),displayLength(entry.depth),displayLength(entry.height)));
        }
        m_builtInCount=count();
    }

    QSize minimumSizeHint() const override {
        auto result=QListWidget::minimumSizeHint();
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
    int refreshLibraries(QComboBox &category) {
        for(int i=0;i<m_builtInCount;++i){const auto &entry=catalog()[i];item(i)->setToolTip(tr("%1 × %2 × %3  (W × D × H)").arg(displayLength(entry.width),displayLength(entry.depth),displayLength(entry.height)));}
        const auto last=category.currentData().toString();
        QSet<QString> categories;
        QVector<LibraryAsset> assets;
        for (auto it=m_libraries.cbegin(); it!=m_libraries.cend(); ++it)
            for (auto asset : it->assets) {
                if (asset.category!="Built-in") categories.insert(asset.category);
                asset.tags.append(it->name);
                assets.append(std::move(asset));
            }
        auto labels=categories.values();
        labels.sort(Qt::CaseInsensitive);
        const int count=assets.size();
        setAssets(std::move(assets));
        category.clear();
        category.addItem(tr("All categories"));
        category.addItem(tr("Built-in"),QStringLiteral("Built-in"));
        for (const auto &label : labels) category.addItem(label,label);
        const int restore=category.findData(last);
        if (restore>0) category.setCurrentIndex(restore);
        return count;
    }

private:
    void setAssets(QVector<LibraryAsset> assets) {
        setCurrentItem(nullptr);
        m_prepared.reset();
        m_preparedIndex=-1;
        while (count()>m_builtInCount) delete takeItem(count()-1);
        m_assets=std::move(assets);
        setIconSize(QSize(52,39));
        QTimer::singleShot(0,this,[this]{setMinimumHeight(minimumSizeHint().height());});
        static_cast<CatalogThumbnails *>(itemDelegate())->clearCache();
        const QIcon fallback(":/assets/icons/tabler/box.svg");
        for (qsizetype i=0;i<m_assets.size();++i) {
            const auto &asset=m_assets[i];
            auto *item=new QListWidgetItem(fallback,asset.name,this);
            item->setData(AssetIndex,int(i));
            item->setData(Category,asset.category);
            item->setData(Tags,asset.tags.join(' '));
            item->setData(Thumbnail,asset.preview);
            item->setToolTip(asset.name.toHtmlEscaped()+"\n"+asset.category.toHtmlEscaped());
        }
    }

public:
    const PreparedFurniture *prepare(QString &error) {
        const auto *item=currentItem();
        if (!item || !item->data(AssetIndex).isValid()) return nullptr;
        const auto index=item->data(AssetIndex).toInt();
        if (m_prepared && m_preparedIndex==index) return &*m_prepared;
        const auto &asset=m_assets[index];
        QFile file(asset.file);
        if (!file.open(QIODevice::ReadOnly)) { error=file.errorString(); return nullptr; }
        constexpr qint64 limit=20'000'000;
        if (file.size()>limit) { error="The selected GLB exceeds 20 MB."; return nullptr; }
        const auto bytes=file.read(limit+1);
        if (file.error()!=QFileDevice::NoError) { error=file.errorString(); return nullptr; }
        auto value=m_document.prepareFurniture(bytes,asset.root,asset.metresPerUnit,asset.name,&error);
        if (!value) return nullptr;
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
    QVector<LibraryAsset> m_assets;
    int m_builtInCount=0,m_preparedIndex=-1;
    std::optional<PreparedFurniture> m_prepared;
};

namespace {
enum class Glyph { Pointer, Outline, Partition, Fit, Library, Properties, Plan, Cube, Wireframe, Solid, Material, Rendered, Section, Move, Orbit, Pan, Grid };
class ToolIconEngine final : public QIconEngine {
public:
    explicit ToolIconEngine(Glyph glyph):m_glyph(glyph){}
    QIconEngine *clone() const override { return new ToolIconEngine(m_glyph); }
    QPixmap pixmap(const QSize &size,QIcon::Mode mode,QIcon::State state) override { return scaledPixmap(size,mode,state,1); }
    QPixmap scaledPixmap(const QSize &size,QIcon::Mode mode,QIcon::State state,qreal scale) override {
        QPixmap result(size*scale);result.setDevicePixelRatio(scale);result.fill(Qt::transparent);
        QPainter painter(&result);paint(&painter,QRect(QPoint(),size),mode,state);return result;
    }
    void paint(QPainter *painter,const QRect &rect,QIcon::Mode mode,QIcon::State state) override {
        painter->save();painter->translate(rect.topLeft());painter->scale(rect.width()/24.0,rect.height()/24.0);
        auto &p=*painter;
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QApplication::palette().color(mode==QIcon::Disabled?QPalette::Disabled:QPalette::Active,
                    state==QIcon::On&&UiPreferences::instance().theme()=="graphite"?QPalette::HighlightedText:QPalette::ButtonText),1.45,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            auto poly=[&](std::initializer_list<QPointF> points) { p.drawPolyline(QPolygonF(points)); };
            switch (m_glyph) {
            case Glyph::Move:
                p.drawLine(4,12,20,12);p.drawLine(12,4,12,20);poly({{7,9},{4,12},{7,15}});poly({{17,9},{20,12},{17,15}});poly({{9,7},{12,4},{15,7}});break;
            case Glyph::Orbit:
                p.drawEllipse(QRectF(4,7,16,10));poly({{16,4},{20,8},{15,9}});p.drawLine(12,4,12,20);break;
            case Glyph::Pan:
                p.drawRoundedRect(QRectF(7,8,10,12),3,3);p.drawLine(8,8,8,4);p.drawLine(11,8,11,3);p.drawLine(14,8,14,4);poly({{7,13},{4,10},{3,12},{7,18}});break;
            case Glyph::Grid:
                for(int i:{5,12,19}){p.drawLine(i,5,i,19);p.drawLine(5,i,19,i);}break;
            case Glyph::Pointer:
                poly({{7,4},{7,18},{11,14},{15,19},{17,17},{13,12},{19,11},{7,4}});
                break;
            case Glyph::Outline:
                poly({{5,18},{5,6},{18,6},{18,13},{13,13},{13,18},{5,18}});
                for (const QPointF pt : {QPointF(5,6),QPointF(18,6),QPointF(13,18)})
                    p.drawRect(QRectF(pt-QPointF(1,1),QSizeF(2,2)));
                break;
            case Glyph::Partition:
                p.drawRect(QRectF(5,5,14,14)); p.drawLine(5,12,19,12); break;
            case Glyph::Fit:
                poly({{5,9},{5,5},{9,5}}); poly({{19,9},{19,5},{15,5}});
                poly({{5,15},{5,19},{9,19}}); poly({{19,15},{19,19},{15,19}});
                p.drawEllipse(QPointF(12,12),2.1,2.1);
                break;
            case Glyph::Library:
                p.drawRect(QRectF(4,7,16,12)); p.drawLine(4,11,20,11); p.drawLine(10,14,14,14); break;
            case Glyph::Properties:
                p.drawLine(5,7,19,7); p.drawLine(5,12,19,12); p.drawLine(5,17,19,17);
                p.setBrush(QApplication::palette().window());
                p.drawEllipse(QPointF(9,7),1.9,1.9); p.drawEllipse(QPointF(15,12),1.9,1.9);
                p.drawEllipse(QPointF(10,17),1.9,1.9);
                break;
            case Glyph::Plan:
                poly({{5,5},{19,5},{19,19},{5,19},{5,5}}); poly({{13,5},{13,12},{19,12}}); break;
            case Glyph::Cube:
                poly({{12,4},{20,8.5},{20,16},{12,20.5},{4,16},{4,8.5},{12,4}});
                poly({{4,8.5},{12,13},{20,8.5}}); p.drawLine(12,13,12,20);
                break;
            case Glyph::Wireframe:
                p.drawEllipse(QRectF(4,4,16,16));
                p.drawEllipse(QRectF(8.5,4,7,16));
                p.drawEllipse(QRectF(4,9,16,6));
                break;
            case Glyph::Solid:
                p.setBrush(p.pen().color());
                p.drawEllipse(QRectF(4,4,16,16));
                break;
            case Glyph::Material: {
                QPainterPath disc;
                disc.addEllipse(QRectF(4,4,16,16));
                p.save();
                p.setClipPath(disc);
                const auto foreground=p.pen().color();
                p.setPen(Qt::NoPen);
                for (int y=4;y<20;y+=4) for (int x=4;x<20;x+=4)
                    if ((x/4+y/4)%2==0) p.fillRect(x,y,4,4,foreground);
                p.restore();
                p.drawPath(disc);
                break;
            }
            case Glyph::Rendered: {
                const auto rim=p.pen().color();
                p.setBrush(rim);
                p.drawEllipse(QRectF(4,4,16,16));
                p.setBrush(Qt::NoBrush);
                p.drawArc(QRectF(7,7,10,10),35*16,85*16);
                break;
            }
            case Glyph::Section:
                p.drawRect(QRectF(5,5,14,14));
                p.drawLine(3,18,21,6);
                break;
            }
        painter->restore();
    }
private:Glyph m_glyph;
};
QIcon toolIcon(Glyph glyph) {return QIcon(new ToolIconEngine(glyph));}
}

Window::Window(QWidget *parent) : QMainWindow(parent),m_document(this) {
    setObjectName("kriv");
    m_document.setPlannerPlacement(false);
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
    m_coordinate->setMinimumWidth(122);
    m_coordinate->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
    statusBar()->addPermanentWidget(m_summary);
    statusBar()->addPermanentWidget(m_objectCount);
    statusBar()->addPermanentWidget(m_coordinate);
    auto display=[this](const QString &message){statusBar()->showMessage(message,4500);};
    connect(m_plan,&Plan::notice,this,display);
    connect(m_viewport,&Viewport::notice,this,display);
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
    connect(&m_document,&Document::selectionChanged,this,[this] {updateProperties(); syncOutliner();});
    connect(&m_document.undo,&QUndoStack::cleanChanged,this,[this]{setWindowModified(m_document.dirty());});
    connect(&UiPreferences::instance(),&UiPreferences::changed,this,&Window::applyUserPreferences);
    applyUserPreferences();
    const auto mode=userPreference("viewport/defaultMode").toString();
    if(mode=="solid")setViewMode(ViewMode::Solid);else if(mode=="material")setViewMode(ViewMode::MaterialPreview);
}
void Window::applyUserPreferences() {
    applyUserShortcuts(this);
    updateProperties();setSummary();
    if(auto *grid=findChild<QAction *>("show-grid"))grid->setChecked(userPreference("viewport/grid").toBool());
    if(auto *axes=findChild<QAction *>("show-datums"))axes->setChecked(userPreference("viewport/datums").toBool());
    if(m_recoveryTimer)m_recoveryTimer->setInterval(int(preferenceNumber("recovery/idleMs",250,60000)));
    if(m_rememberWorkspace){
        const auto wanted=QSettings().value("catalog/manifests").toStringList();
        for(const auto &path:m_catalog->libraries())if(!wanted.contains(path))m_catalog->detachLibrary(path);
        for(const auto &path:wanted.first(std::min<qsizetype>(32,wanted.size())))if(!m_catalog->libraries().contains(path)){QString error;auto library=loadAssetLibrary(path,error);if(library)m_catalog->attachLibrary(path,std::move(*library));}
        m_catalog->refreshLibraries(*m_catalogCategory);
    }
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
                ? tr("Close door %1 · wall %2") : tr("Open door %1 · wall %2");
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
    m_toolbar=addToolBar(tr("Tools"));
    m_toolbar->setObjectName("tools");
    m_toolbar->setMovable(false);
    m_toolbar->setFloatable(false);
    m_toolbar->setIconSize(QSize(19,19));
    auto *wordmark=new QLabel("kriv",m_toolbar);
    wordmark->setObjectName("wordmark");
    m_toolbar->addWidget(wordmark);
    m_toolbar->addSeparator();
    auto *newRoom=file->addAction(tr("&New room"),QKeySequence::New,this,[this]{startSketch(false);});
    newRoom->setObjectName("file-new");
    newRoom->setStatusTip(tr("Create a plan from wall corners"));
    file->addAction(tr("&Open…"),QKeySequence::Open,this,&Window::openDialog)->setObjectName("file-open");
    file->addAction(tr("&Save"),QKeySequence::Save,this,[this]{save();})->setObjectName("file-save");
    file->addAction(tr("Save &As…"),QKeySequence::SaveAs,this,[this]{save(true);})->setObjectName("file-save-as");
    file->addSeparator();
    auto *openLibrary=file->addAction(tr("Open furniture library…"),this,&Window::openFurnitureLibrary);
    openLibrary->setObjectName("open-furniture-library");
    auto *forgetLibrary=file->addAction(tr("Remove a furniture library…"),this,[this]{
        QSettings settings;
        auto paths=settings.value("catalog/manifests").toStringList();
        for (const auto &path : m_catalog->libraries())
            if (!paths.contains(path)) paths.append(path);
        if (paths.isEmpty()) {
            statusBar()->showMessage("No added libraries to remove.",3500);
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
    file->addAction(tr("&Quit"),QKeySequence::Quit,this,&Window::close);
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
    auto *transformAction=edit->addAction(tr("Exact transform…"),QKeySequence("T"),this,&Window::transformFurniture);
    transformAction->setObjectName("exact-transform");
    transformAction->setIcon(toolIcon(Glyph::Cube));
    edit->addAction(tr("Delete selection"),QKeySequence::Delete,&m_document,&Document::removeSelection);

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
    insert->addAction(tr("Window opening"),QKeySequence("Shift+O"),this,[this]{setViewMode(ViewMode::Plan);m_plan->armOpening(true);});
    auto *measure=insert->addAction(tr("Assign measurement…"),QKeySequence("M"),this,&Window::assignMeasurement);
    measure->setObjectName("assign-measurement");
    auto *sweep=checks->addAction(tr("Door sweep"),QKeySequence("Shift+D"),this,&Window::showDoorSweep);
    sweep->setObjectName("check-door-sweep");
    auto *passage=checks->addAction(tr("Passage width…"),QKeySequence("Shift+P"),this,&Window::showWalkable);
    passage->setObjectName("check-passage");
    auto *placement=checks->addAction(tr("Planner"));
    placement->setObjectName("placement-policy");
    placement->setCheckable(true);
    placement->setChecked(m_document.plannerPlacement());
    placement->setToolTip(tr("Planner uses snapping and checks fit. Free allows overlaps."));
    m_toolbar->addAction(placement);
    connect(placement,&QAction::toggled,this,[this](bool planner) {
        m_document.setPlannerPlacement(planner);
        m_plan->update();
        m_viewport->update();
        updatePlacementWarning();
        const auto warning=m_placementWarning->toolTip();
        statusBar()->showMessage(warning.isEmpty()
            ? (planner?tr("Planner placement enabled."):tr("Free placement enabled.")) : warning,7000);
    });

    m_toolbar->addSeparator();
    auto *fit=m_toolbar->addAction(toolIcon(Glyph::Fit),tr("Fit room"),this,[this]{m_plan->fit();m_viewport->fit();});
    fit->setObjectName("frame-room");
    fit->setShortcut(QKeySequence("F"));
    view->addAction(fit);
    auto *remember=view->addAction(tr("Save camera view"),this,[this]{
        statusBar()->showMessage(m_viewport->saveCameraView()
            ? tr("Camera stored in this project. Save the file to keep it.")
            : tr("Cannot store this camera view."),4500);
    });
    remember->setObjectName("save-camera-view");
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
    connect(interior,&QAction::triggered,this,[this](bool enabled){QString error;if(m_document.setInteriorLighting(enabled,&error))setViewMode(ViewMode::Rendered);else statusBar()->showMessage(error,4500);});
    connect(&m_document,&Document::changed,this,[this,interior]{const QSignalBlocker guard(interior);interior->setChecked(m_document.room().value("renderStyle")=="interior");interior->setEnabled(!outline(m_document.room()).isEmpty());});

    auto *frameSelection=view->addAction(tr("Frame selection"),QKeySequence("."),this,[this] {
        if (m_mode==ViewMode::Plan) m_plan->frameSelection();
        else m_viewport->frameSelection();
    });
    frameSelection->setObjectName("frame-selection");
    m_toolbar->addSeparator();

    m_swapView=m_toolbar->addAction(toolIcon(Glyph::Cube),tr("Return to 3D"));
    m_swapView->setObjectName("swap-plan-3d");
    m_swapView->setIconText("3D view");
    if(auto *button=qobject_cast<QToolButton *>(m_toolbar->widgetForAction(m_swapView)))
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    connect(m_swapView,&QAction::triggered,this,[this]{
        setViewMode(m_mode==ViewMode::Plan?m_last3D:ViewMode::Plan);
    });
    auto *planAction=view->addAction(tr("Plan"),QKeySequence("1"),this,[this]{setViewMode(ViewMode::Plan);});
    planAction->setObjectName("view-plan");
    view->addAction(tr("Return to 3D"),QKeySequence("Ctrl+1"),this,[this]{setViewMode(m_last3D);});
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
        auto *button=new QToolButton(m_shadingControls);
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
    auto *shadingOptions=new QMenu(m_shadingControls);
    auto *optionsButton=new QToolButton(m_shadingControls);
    optionsButton->setObjectName("viewport-shading-settings");
    optionsButton->setAccessibleName(tr("Viewport shading settings"));
    optionsButton->setToolTip(tr("Viewport shading settings"));
    optionsButton->setArrowType(Qt::DownArrow);
    optionsButton->setPopupMode(QToolButton::InstantPopup);
    optionsButton->setMenu(shadingOptions);
    optionsButton->setFixedSize(22,28);
    optionsButton->setStyleSheet("QToolButton::menu-indicator { image: none; }");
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
    row->insertWidget(0,[&]{auto *button=new QToolButton(m_shadingControls);button->setDefaultAction(grid);button->setFixedSize(28,28);return button;}());
    m_toolbar->addSeparator();
    auto *library=m_library->toggleViewAction();
    library->setText(tr("Furniture library")); library->setIcon(toolIcon(Glyph::Library)); library->setShortcut(QKeySequence("L"));
    auto *properties=m_properties->toggleViewAction();
    properties->setText(tr("Properties")); properties->setIcon(toolIcon(Glyph::Properties)); properties->setShortcuts({QKeySequence("N"),QKeySequence("I")});
    m_toolbar->addAction(library); m_toolbar->addAction(properties);
    view->addAction(library); view->addAction(properties);
    auto *section=view->addAction(tr("Section plane…"),QKeySequence("Shift+C"),this,&Window::editSection);
    section->setObjectName("section-plane");
    auto *lightGraph=view->addAction(tr("Lighting nodes…"),QKeySequence("Shift+L"),this,&Window::openLightGraph);
    lightGraph->setObjectName("open-light-graph");
    shadingOptions->addAction(fit);
    shadingOptions->addAction(section);
    shadingOptions->addAction(lightGraph);
    auto *materialGraph=view->addAction(tr("Material nodes…"),this,[this]{openObjectGraph("material");});materialGraph->setObjectName("open-material-graph");shadingOptions->addAction(materialGraph);
    auto *geometryGraph=view->addAction(tr("Geometry nodes…"),this,[this]{openObjectGraph("geometry");});geometryGraph->setObjectName("open-geometry-graph");shadingOptions->addAction(geometryGraph);
    auto *outliner=m_outliner->toggleViewAction();
    outliner->setShortcut(QKeySequence("Alt+O"));
    outliner->setIcon(toolIcon(Glyph::Outline));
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
    view->addAction(tr("Show workbench"),QKeySequence("Ctrl+Shift+B"),this,&Window::showWorkbench);
    view->addAction(tr("Focus canvas"),QKeySequence("Ctrl+Shift+F"),this,[this]{
        m_library->hide();
        m_outliner->hide();
        m_properties->hide();
        if (m_mode==ViewMode::Plan) m_plan->setFocus();
        else m_viewport->setFocus();
    });
    auto *strip=new QWidget(m_viewportPage);
    strip->setObjectName("viewport-toolbar");
    strip->setAutoFillBackground(true);
    auto *left=new QVBoxLayout(strip);
    left->setContentsMargins(4,4,4,4);
    left->setSpacing(2);
    auto *cameraTools=new QActionGroup(this);cameraTools->setExclusive(true);
    const QStringList labels={tr("Move object"),tr("Orbit camera"),tr("Pan camera")};
    const Glyph icons[]={Glyph::Move,Glyph::Orbit,Glyph::Pan};
    const char *names[]={"tool-move-object","tool-orbit-camera","tool-pan-camera"};
    for(int i=0;i<3;++i){auto *action=view->addAction(toolIcon(icons[i]),labels[i]);action->setObjectName(names[i]);action->setCheckable(true);action->setChecked(i==0);cameraTools->addAction(action);
        action->setToolTip(i==0?tr("Drag an object. G then X, Y or Z constrains movement. T opens exact transform."):i==1?tr("Drag to orbit the camera. The right or middle button also follows Preferences."):tr("Drag to pan the camera. Scroll to zoom."));
        connect(action,&QAction::triggered,this,[this,i]{m_viewport->setInteractionTool(i);});
        auto *button=new QToolButton(strip);button->setDefaultAction(action);button->setIconSize({19,19});button->setFixedSize(29,28);left->addWidget(button);}
    auto *transform=findChild<QAction *>("exact-transform");
    section->setIcon(toolIcon(Glyph::Section));
    for (auto *action : {fit,transform,section,properties}) {
        auto *button=new QToolButton(strip);
        button->setDefaultAction(action);
        button->setIconSize({19,19});
        button->setFixedSize(29,28);
        left->addWidget(button);
    }
    viewportLayout->addWidget(strip,0,0,Qt::AlignLeft|Qt::AlignTop);
    strip->raise();
    auto *tools=view->addAction(tr("Toolbar"),QKeySequence("Shift+T"),this,[strip](bool enabled){strip->setVisible(enabled);});
    tools->setObjectName("toggle-viewport-tools");
    tools->setCheckable(true);
    tools->setChecked(true);
    auto *paint=menuBar()->addMenu("&Paint");
    auto *brush=paint->addAction(tr("Paint wall side"));
    brush->setObjectName("paint-wall-side");
    brush->setIcon(kritaToolIcon("krita_tool_freehand"));
    brush->setCheckable(true);
    auto *palette=paint->addAction(tr("Wall palette…"),m_viewport,&Viewport::showWallPalette);
    palette->setObjectName("open-wall-palette");
    palette->setIcon(kritaToolIcon("config-popup-palette"));
    palette->setShortcut(QKeySequence("Q"));
    palette->setShortcutContext(Qt::WindowShortcut);
    palette->setEnabled(false);
    connect(brush,&QAction::toggled,this,[this,palette](bool enabled) {
        if (enabled && m_mode!=ViewMode::MaterialPreview && m_mode!=ViewMode::Rendered)
            setViewMode(ViewMode::MaterialPreview);
        m_viewport->setWallPainting(enabled);
        palette->setEnabled(enabled && m_mode!=ViewMode::Plan);
    });
    m_toolbar->addAction(brush);
    addCadActions(file,insert);
    addDraftingActions(insert);
    help->addAction(tr("Controls"),this,[this] {
        QMessageBox::information(this,tr("kriv controls"),
            "1 opens Plan, Ctrl+1 returns to 3D. Choose viewport shading at the top right. F fits the room.\n"
            "Plan: scroll to zoom, right or middle drag to pan. Click a dimension to edit in millimetres.\n"
            "D draws a room. P draws a partition. Shift holds the sketch square. Enter closes a room.\n"
            "L opens furniture. Drag furniture directly onto either canvas. N opens properties. Alt+O opens the Outliner.\n"
            "3D: drag furniture in Planner to place it on the floor or a surface. Free placement moves in the view plane.\n"
            "G moves selection; X/Y/Z constrain an axis; Enter confirms and Esc cancels. T opens exact transform.\n"
            "Use the left camera tools, or right/middle drag according to Preferences. Click XYZ for axis views; drag it to orbit; Iso restores perspective.");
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
    m_library=new QDockWidget(tr("Furniture library"),this);
    m_library->setObjectName("library");
    m_library->setAllowedAreas(Qt::LeftDockWidgetArea|Qt::RightDockWidgetArea);
    auto *content=new QWidget(m_library);
    auto *layout=new QVBoxLayout(content);
    layout->setContentsMargins(7,7,7,7);
    m_catalogCategory=new QComboBox(content);
    m_catalogCategory->setObjectName("catalog-category");
    m_catalogCategory->addItem(tr("All categories"));
    m_catalogCategory->addItem(tr("Built-in"),QStringLiteral("Built-in"));
    auto *search=new QLineEdit(content);
    search->setObjectName("catalog-search");
    search->setPlaceholderText(tr("Find furniture"));
    search->setClearButtonEnabled(true);
    m_catalog=new CatalogList(m_document,content);
    m_catalog->setObjectName("catalog-list");
    auto *preview=new QLabel(content);
    preview->setAlignment(Qt::AlignCenter);
    auto *details=new QLabel(content);
    details->setObjectName("catalog-details");
    details->setTextFormat(Qt::PlainText);
    details->setWordWrap(true);
    details->setMinimumHeight(details->fontMetrics().lineSpacing()*3+4);
    auto *place=new QPushButton(tr("Place"),content);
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
    auto showSelection=[preview,details,place](const QListWidgetItem *item) {
        const bool external=item && item->data(AssetIndex).isValid();
        const auto image=external?catalogImage(item->data(Thumbnail).toString(),QSize(184,112)):QPixmap{};
        preview->setPixmap(image);
        preview->setVisible(!image.isNull());
        details->setVisible(item!=nullptr);
        details->setText(item?(external?item->data(Category).toString():item->toolTip()):QString{});
        place->setVisible(external);
    };
    connect(search,&QLineEdit::textChanged,this,filter);
    connect(m_catalogCategory,&QComboBox::currentIndexChanged,this,filter);
    connect(m_catalog,&QListWidget::currentItemChanged,this,showSelection);
    auto measure=[this,details] {
        QString error;
        const auto *prepared=m_catalog->prepare(error);
        if (!prepared) {
            if (!error.isEmpty()) details->setText(error);
            return prepared;
        }
        const auto &item=prepared->item;
        details->setText(tr("%1 × %2 × %3  (W × D × H)").arg(displayLength(item.value("w").toDouble()),displayLength(item.value("d").toDouble()),displayLength(item.value("h").toDouble())));
        return prepared;
    };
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
    auto *addLibrary=new QPushButton(tr("Add…"),content);
    addLibrary->setObjectName("catalog-add-library");
    addLibrary->setToolTip(tr("Open furniture library…"));
    connect(addLibrary,&QPushButton::clicked,this,&Window::openFurnitureLibrary);
    layout->addWidget(addLibrary);
    layout->addWidget(m_catalogCategory);
    layout->addWidget(search);
    layout->addWidget(m_catalog);
    layout->addWidget(preview);
    layout->addWidget(details);
    layout->addWidget(place);
    m_library->setWidget(content);
    addDockWidget(Qt::LeftDockWidgetArea,m_library);
    content->setMinimumWidth(172);
    m_library->hide();
}
void Window::openFurnitureLibrary() {
    const auto path=QFileDialog::getOpenFileName(this,tr("Open furniture library"),{},tr("Asset library (*.json)"));
    if (path.isEmpty()) return;
    QString error;
    auto library=loadAssetLibrary(path,error);
    if (!library) { QMessageBox::warning(this,tr("Furniture library"),error); return; }
    const auto manifest=QFileInfo(path).canonicalFilePath();
    if (manifest.isEmpty()) return;
    const auto name=library->name;
    m_catalog->attachLibrary(manifest,std::move(*library));
    const int count=m_catalog->refreshLibraries(*m_catalogCategory);
    if (m_rememberWorkspace) {
        QSettings settings;
        auto paths=settings.value("catalog/manifests").toStringList();
        if (!paths.contains(manifest)) paths.append(manifest);
        settings.setValue("catalog/manifests",paths);
    }
    m_library->show();
    m_library->raise();
    statusBar()->showMessage(QString("%1 added. %2 models across loaded libraries").arg(name).arg(count),5000);
}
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
    const auto manifests=settings.value("catalog/manifests").toStringList();
    int unavailable=0;
    for (const auto &path : manifests.first(std::min<qsizetype>(32,manifests.size()))) {
        QString error;
        auto library=loadAssetLibrary(path,error);
        if (library) m_catalog->attachLibrary(path,std::move(*library));
        else ++unavailable;
    }
    if (!manifests.isEmpty()) m_catalog->refreshLibraries(*m_catalogCategory);
    if (unavailable) statusBar()->showMessage(QString("%1 furniture libraries unavailable. Already placed items are safe.").arg(unavailable),6000);
    const auto key=wide?"workspace/wide":"workspace/compact";
    const auto state=settings.value(key).toByteArray();
    if (!state.isEmpty() && restoreState(state,1)) return;
    showWorkbench();
}
void Window::closeEvent(QCloseEvent *event) {
    if (!canReplace()) { event->ignore(); return; }
    if (m_rememberWorkspace) {
        QSettings settings;
        settings.setValue(width()>=1120?"workspace/wide":"workspace/compact",saveState(1));
    }
    removeRecovery();
    event->accept();
}
void Window::setViewMode(ViewMode mode) {
    m_mode=mode;
    if (auto *palette=findChild<QAction *>("open-wall-palette"))
        palette->setEnabled(mode!=ViewMode::Plan && findChild<QAction *>("paint-wall-side")->isChecked());
    const auto isPlan=mode==ViewMode::Plan;
    m_swapView->setText(isPlan?tr("Return to 3D"):tr("Plan"));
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
    if(m_mode==ViewMode::Plan)setViewMode(ViewMode::Rendered);
    if (!m_finalRender) {
        m_finalRender=new FinalRenderDialog(*m_viewport,this);
        m_finalRender->setObjectName("final-render-dialog");
        m_finalRender->setAttribute(Qt::WA_DeleteOnClose);
        m_finalRender->setWindowModality(Qt::WindowModal);
        connect(m_finalRender,&QObject::destroyed,this,[this]{m_finalRender=nullptr;});
    }
    m_finalRender->show();
    m_finalRender->raise();
    m_finalRender->activateWindow();
}

}

#include "window.moc"
