// SPDX-License-Identifier: MIT
#include "shortcut_text.hpp"
#include "local_json_drop.hpp"
#include "library_studio.hpp"
#include "library_preview.hpp"
#include "ui_icons.hpp"
#include "editor_colors.hpp"

#include <QApplication>
#include <QAction>
#include <QBoxLayout>
#include <QCache>
#include <QCheckBox>
#include <QColorDialog>
#include <QCloseEvent>
#include <QQuaternion>
#include <QTextDocument>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFontMetrics>
#include <QHeaderView>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <limits>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <algorithm>
#include <cmath>

namespace kriv::studio {
namespace {
QString label(const char *text){return QCoreApplication::translate("LibraryStudio",text);}
QToolButton *tool(const QString &id,const QString &icon,const QString &title){
    auto *button=new QToolButton;
    button->setObjectName(id);button->setAccessibleName(title);button->setToolTip(title);
    button->setIcon(outlineIcon(icon));button->setIconSize({16,16});button->setFixedSize(26,25);
    return button;
}
QPushButton *action(const QString &id,const QString &icon,const QString &title) {
    auto *button=new QPushButton(outlineIcon(icon),title);button->setObjectName(id);
    button->setAutoDefault(false);button->setMinimumHeight(25);
    return button;
}
QLabel *plain(const QString &text={}) {
    auto *title=new QLabel(text);title->setTextFormat(Qt::PlainText);
    return title;
}
// Imported names are unbounded. Keep the two lines and action targets
// stationary while browsing, but expose the complete strings to hover and AT.
class BrowserLabel final : public QLabel {
public:
    BrowserLabel(){
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    }
    void showText(const QString &value){
        setText(value);setToolTip(Qt::convertFromPlainText(value));
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setPen(palette().color(foregroundRole()));
        p.drawText(rect(),Qt::AlignVCenter|Qt::AlignLeft|Qt::TextSingleLine,
                   fontMetrics().elidedText(text(),Qt::ElideRight,width()));
    }
};
QWidget *panel(const char *name="studioPanel") {
    auto *widget=new QWidget;widget->setObjectName(name);widget->setAttribute(Qt::WA_StyledBackground);return widget;
}
QVBoxLayout *column(QWidget *parent,int margin=6) {
    auto *layout=new QVBoxLayout(parent);
    layout->setContentsMargins(margin,margin,margin,margin);layout->setSpacing(5);return layout;
}
QHBoxLayout *line(int gap=4) {
    auto *layout=new QHBoxLayout;layout->setContentsMargins(0,0,0,0);layout->setSpacing(gap);return layout;
}
QString dimensions(const QVector3D &s) {
    return label("%1 × %2 × %3 mm").arg(qRound(s.x()*1000)).arg(qRound(s.z()*1000)).arg(qRound(s.y()*1000));
}
struct Load {
    Evaluation model;
    QByteArray bytes;
    QString error;
};
Load load(const Entry &entry,const Builtin &builtin) {
    Load result;
    if(!entry.kind.isEmpty()){
        auto mesh=builtin(entry.kind);
        if(mesh.isEmpty()){result.error=label("The built-in model is unavailable.");return result;}
        result.bytes=furnitureGlb(entry.asset.name,mesh,{});
    } else {
        QFile file(entry.asset.file);
        if(!file.open(QIODevice::ReadOnly)){result.error=file.errorString();return result;}
        result.bytes=file.read(20'000'001);
        if(file.error()!=QFileDevice::NoError){result.error=file.errorString();return result;}
    }
    const auto &asset=entry.asset;
    if(!asset.sha256.isEmpty() && QCryptographicHash::hash(result.bytes,QCryptographicHash::Sha256).toHex()!=asset.sha256.toLatin1()){
        result.error=label("This model does not match its catalogue checksum.");return result;
    }
    auto roots=readGlb(result.bytes,&result.error);
    if(!result.error.isEmpty())return result;
    if(asset.root<0 || asset.root>=roots.size() || roots[asset.root].architecture || roots[asset.root].mesh.isEmpty()){
        result.error=label("Select a furniture mesh.");return result;
    }
    auto &root=roots[asset.root];
    const auto centre=root.minimum+(root.maximum-root.minimum)*.5f;
    auto &model=result.model;
    model.maximum=(root.maximum-root.minimum)*float(.5*asset.metresPerUnit);
    model.minimum=-model.maximum;
    for(int i=0;i<3;++i)if(!std::isfinite(model.maximum[i]) || model.maximum[i]>15){
        result.error=label("The model exceeds 30 m.");return result;
    }
    model.mesh=std::move(root.mesh);model.materials=std::move(root.materials);
    for(auto &v:model.mesh){
        v.x=(v.x-centre.x())*asset.metresPerUnit;
        v.y=(v.y-centre.y())*asset.metresPerUnit;
        v.z=(v.z-centre.z())*asset.metresPerUnit;
    }
    return result;
}
QImage thumbnail(const Entry &entry,const Builtin &builtin) {
    if(!entry.asset.preview.isEmpty()){
        const auto path=entry.asset.preview;
        const auto format=QImageReader::imageFormat(path).toLower();
        if(format=="jpeg" || format=="jpg" || format=="png" || format=="webp"){
            QImageReader reader(path,format);reader.setAutoDetectImageFormat(false);
            const auto size=reader.size();
            if(!size.isEmpty() && size.width()<=4096 && size.height()<=4096){
                reader.setScaledSize(size.scaled(384,288,Qt::KeepAspectRatio));
                const auto frame=reader.read();if(!frame.isNull())return frame;
            }
        }
    }
    return portrait(load(entry,builtin).model);
}

// Paint only visible rows. Loading creates neither a widget nor a selection
// change; a late thumbnail cannot resize a tile or scroll a user's library.
class Tiles final : public QStyledItemDelegate {
public:
    Tiles(QListWidget *list,const QVector<Entry> &entries,Builtin builtin)
        :QStyledItemDelegate(list),m_list(list),m_entries(entries),m_builtin(std::move(builtin)){
        m_cache.setMaxCost(160);m_workers.setMaxThreadCount(2);
    }
    ~Tiles() override {m_workers.clear();m_workers.waitForDone();}
    void resetEntries(){
        // Re-importing a manifest can give the same row a different model.
        ++m_generation;m_cache.clear();m_waiting.clear();
    }
    QSize sizeHint(const QStyleOptionViewItem &,const QModelIndex &) const override {
        return m_list->gridSize().shrunkBy({2,2,2,2});
    }
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        const int id=index.data(Qt::UserRole).toInt();
        if(id<0 || id>=m_entries.size())return;
        const auto &e=m_entries[id];
        // A transparent item view supplies a transparent black Window role.
        // Use the actual window, not that role, for theme and tile contrast.
        const auto palette=m_list->window()->palette();
        const bool dark=editor::graphite(palette);
        const bool active=option.state.testFlag(QStyle::State_Selected);
        const bool hover=option.state.testFlag(QStyle::State_MouseOver);
        const auto rect=option.rect.adjusted(2,2,-2,-2);
        const auto height=option.fontMetrics.height();
        const bool rows=m_list->viewMode()==QListView::ListMode;
        const auto art=rows?QRect(rect.x()+4,rect.y()+2,65,rect.height()-4):rect.adjusted(6,6,-6,-height-8);
        const auto caption=rows?rect.adjusted(76,1,-6,-1):rect.adjusted(5,rect.height()-height-6,-5,-3);
        p->save();p->setRenderHint(QPainter::Antialiasing);p->setPen(Qt::NoPen);
        p->setBrush(active?(dark?QColor(editor::highlight):palette.highlight().color()):
            hover?(dark?QColor(editor::section):palette.midlight().color()):
            dark?QColor(editor::panel):palette.window().color());
        p->drawRoundedRect(rect,4,4);
        if(const auto *image=m_cache.object(id)){
            if(image->isNull())outlineIcon("file-3d").paint(p,art,Qt::AlignCenter,QIcon::Disabled);
            else {
                const auto fit=image->size().scaled(art.size(),Qt::KeepAspectRatio);
                QRect target({},fit);target.moveCenter(art.center());
                p->setRenderHint(QPainter::SmoothPixmapTransform);p->drawPixmap(target,*image);
            }
        } else {
            schedule(id,index);
            p->setBrush(dark?QColor(editor::section):palette.mid().color());
            p->drawEllipse(art.center(),3,3);
        }
        p->setPen(active && !dark?palette.highlightedText().color():palette.text().color());
        const int width=rows?caption.width()*2/3:caption.width();
        p->drawText(caption,rows?Qt::AlignVCenter|Qt::AlignLeft:Qt::AlignCenter,
                    option.fontMetrics.elidedText(e.asset.name,Qt::ElideRight,width));
        if(rows){
            if(!active)p->setPen(palette.placeholderText().color());
            p->drawText(caption,Qt::AlignVCenter|Qt::AlignRight,
                        option.fontMetrics.elidedText(e.asset.category,Qt::ElideRight,caption.width()/3-4));
        }
        p->restore();
    }
private:
    // During a fast scroll only two reads can be outstanding. Before
    // launching another decode, drop requests for rows that left the view.
    void schedule(int id,const QModelIndex &index) const {
        if(m_pending.contains(id))return;
        m_waiting.insert(id,index);
        if(m_dispatch)return;
        m_dispatch=true;
        QTimer::singleShot(20,this,[this]{m_dispatch=false;dispatch();});
    }
    void dispatch() const {
        while(!m_waiting.isEmpty() && m_pending.size()<2){
            const int id=m_waiting.firstKey();
            const auto index=m_waiting.take(id);
            if(!index.isValid() || m_cache.contains(id) || !m_list->isVisible() ||
               !m_list->visualRect(index).intersects(m_list->viewport()->rect()))continue;
            m_pending.insert(id);
            QPointer<Tiles> guard(const_cast<Tiles *>(this));
            m_workers.start([guard,id,entry=m_entries.at(id),builtin=m_builtin,generation=m_generation] {
                const auto image=thumbnail(entry,builtin);
                QMetaObject::invokeMethod(qApp,[guard,id,image,generation]{
                    if(!guard)return;
                    guard->m_pending.remove(id);
                    if(generation==guard->m_generation)
                        guard->m_cache.insert(id,new QPixmap(QPixmap::fromImage(image)));
                    if(auto *item=guard->m_list->item(id);item && !item->isHidden()){
                        const auto dirty=guard->m_list->visualItemRect(item).intersected(guard->m_list->viewport()->rect());
                        if(!dirty.isEmpty())guard->m_list->viewport()->update(dirty);
                    }
                    guard->dispatch();
                },Qt::QueuedConnection);
            });
        }
    }
    QListWidget *m_list;
    const QVector<Entry> &m_entries;
    Builtin m_builtin;
    int m_generation=0;
    mutable QCache<int,QPixmap> m_cache;
    mutable QSet<int> m_pending;
    mutable QMap<int,QPersistentModelIndex> m_waiting;
    mutable bool m_dispatch=false;
    mutable QThreadPool m_workers;
};

// Preserve ordinary spin-box keyboard and text selection. The axis label is
// a second, continuous control with a single undo step and an Esc rollback.
class AxisScrub final : public QLabel {
public:
    AxisScrub(const QString &axis,QDoubleSpinBox *field):QLabel(axis),m_field(field){
        setFocusPolicy(Qt::ClickFocus);setAlignment(Qt::AlignCenter);
        setCursor(Qt::SizeHorCursor);setFixedWidth(20);
        setToolTip(label("Drag to adjust. Shift: fine. Ctrl: coarse. Esc: cancel."));
    }
    std::function<void(double,bool)> change;
protected:
    void mousePressEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton || !m_field->isEnabled())return;
        setFocus();m_active=true;m_x=e->globalPosition().x();
        m_value=m_field->value();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if(!m_active || !change)return;
        const double rate=e->modifiers().testFlag(Qt::ShiftModifier)?.1:
                          e->modifiers().testFlag(Qt::ControlModifier)?10.:1.;
        const auto x=e->globalPosition().x();
        m_value=std::clamp(m_value+(x-m_x)*rate,m_field->minimum(),m_field->maximum());
        m_x=x;change(m_value,false);
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(m_active && change && e->button()==Qt::LeftButton){m_active=false;change(m_value,true);}
    }
    void keyPressEvent(QKeyEvent *e) override {
        if(m_active && e->key()==Qt::Key_Escape){
            m_active=false;if(change)change(std::numeric_limits<double>::quiet_NaN(),true);
        } else QLabel::keyPressEvent(e);
    }
private:
    QDoubleSpinBox *m_field;
    bool m_active=false;
    double m_x=0,m_value=0;
};

class Grid final : public QListWidget {
public:
    Grid() {
        setSelectionMode(SingleSelection);setMouseTracking(true);setUniformItemSizes(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);setObjectName("studio-grid");
        layoutItems(true,154);
    }
    void layoutItems(bool tiles,int tileWidth) {
        auto *anchor=itemAt(QPoint(7,7));
        if(currentItem() && visualItemRect(currentItem()).intersects(viewport()->rect()))anchor=currentItem();
        m_width=tileWidth;
        setViewMode(tiles?IconMode:ListMode);
        setFlow(tiles?LeftToRight:TopToBottom);setWrapping(tiles);
        setMovement(Static);setResizeMode(Adjust);setDragEnabled(false);
        setVerticalScrollMode(ScrollPerPixel);sizeCells();
        if(anchor)scrollToItem(anchor,EnsureVisible);
    }
protected:
    void resizeEvent(QResizeEvent *e) override {
        // Keep a visible selection in view as cards wrap. If the user
        // scrolled away from it, do not pull them back to that selection.
        const auto selected=currentIndex();
        const bool keep=selected.isValid() && QRect(QPoint(),e->oldSize()).contains(visualRect(selected));
        QListWidget::resizeEvent(e);sizeCells();
        if(keep && !viewport()->rect().contains(visualRect(selected)))scrollTo(selected,EnsureVisible);
    }
private:
    int m_width=154;
    void sizeCells() {
        // QListView may reserve scrollbar space before the bar appears.
        // Deriving cell width from the live viewport can then make it
        // appear and disappear every layout pass on wider native styles.
        const int available=std::max(60,maximumViewportSize().width()-verticalScrollBar()->sizeHint().width()-2);
        // Use the nearest fit. Two 151 px cards beat a single 302 px card
        // when the preferred size is 154. The slider still controls density.
        const int columns=std::clamp(qRound(double(available)/m_width),1,std::max(1,available/103));
        const int width=available/columns;
        // If a caption only just misses the bottom edge, give the image
        // a little less height rather than cutting through the label.
        const int natural=int(width*.66)+fontMetrics().height()+15;
        const int room=viewport()->height();
        const int rows=std::max(1,qRound(double(room)/natural));
        const int height=std::clamp(room/rows,natural-natural/12,natural);
        const auto target=viewMode()==IconMode?QSize(width,height):QSize(available,53);
        if(gridSize()!=target)setGridSize(target);
    }
};

// Never let editor shortcuts operate on the parent document. Window-modal
// sheets have their own native focus chain and do not spin a nested event loop.
class Studio final : public LocalJsonDropTarget<QDialog> {
public:
    Studio(QWidget *parent,QVector<Entry> entries,const QString &key,Builtin builtin,Place place,Saved saved,Import import)
        :LocalJsonDropTarget<QDialog>(parent,[this,import=std::move(import)](const QString &path){
            if(editing()||!import)return false;
            auto incoming=import(path);
            if(incoming.isEmpty())return false;
            const auto manifest=incoming.first().manifest;
            if(m_entries.removeIf([&](const Entry &entry){return entry.manifest==manifest;}))
                m_tiles->resetEntries();
            const auto key=incoming.first().key();
            m_entries.append(incoming);
            populate(key);
            return true;
        }),m_entries(std::move(entries)),m_builtin(std::move(builtin)),
         m_place(std::move(place)),m_saved(std::move(saved)){
        setObjectName("library-studio");setWindowTitle(label("Furniture library"));
        setWindowModality(Qt::WindowModal);setAttribute(Qt::WA_DeleteOnClose);
        setWindowFlag(Qt::WindowContextHelpButtonHint,false);
        setWindowFlag(Qt::WindowMaximizeButtonHint,true);
        const auto available=parent->screen()->availableGeometry().size()-QSize(24,88);
        resize(parent->size().expandedTo({1000,670}).boundedTo({1450,920}).boundedTo(available));
        setStyleSheet(editor::style(R"(
            QDialog#library-studio, QStackedWidget#studio-pages { background:@desktop@; }
            QWidget#studioPanel { background:@panel@; border-radius:4px; }
            QWidget#studioTop { background:@header@; border-radius:4px; }
            QWidget#studioFoot { background:@row@; border-radius:4px; }
            QWidget#studioWell { background:@well@; border-radius:4px; }
            QSplitter::handle { background:@desktop@; }
            QSplitter::handle:hover { background:@highlight@; }
            QListWidget, QTreeWidget, QScrollArea, QScrollArea > QWidget > QWidget { background:transparent; border:none; }
            QListWidget::item, QTreeWidget::item { min-height:22px; padding:0 3px; border-radius:0; }
            QListWidget::item:hover, QTreeWidget::item:hover { background:@section@; }
            QListWidget::item:selected, QTreeWidget::item:selected { background:@highlight@; color:@ink@; }
            QLineEdit, QComboBox, QDoubleSpinBox, QPushButton, QToolButton { border-radius:3px; min-height:16px; padding:2px 4px; }
            QPushButton { padding:2px 7px; border:1px solid transparent; background:@value@; }
            QPushButton#studio-edit { padding:2px; background:transparent; }
            QPushButton#studio-edit:hover { background:@highlight@; }
            QPushButton#studio-edit:pressed { background:@input@; }
            QPushButton#studio-place { font-weight:600; padding:3px 9px; }
            QPushButton:hover { background:@active@; }
            QPushButton:pressed, QPushButton[primary="true"]:pressed { background:@input@; }
            QPushButton:focus { border:1px solid palette(placeholder-text); }
            QPushButton:disabled { background:@row@; color:palette(placeholder-text); }
            QPushButton[primary="true"] { background:@active@; }
            QPushButton[primary="true"]:hover { background:palette(midlight); }
            QToolButton:checked { background:@active@; }
            QLineEdit, QComboBox { background:@input@; }
            QDoubleSpinBox { background:@value@; border:none; padding:3px 5px; border-radius:0; }
            QDoubleSpinBox[edge="first"] { border-top-left-radius:3px; border-top-right-radius:3px; }
            QDoubleSpinBox[edge="last"] { border-bottom-left-radius:3px; border-bottom-right-radius:3px; }
            QDoubleSpinBox:hover, QDoubleSpinBox:focus { background:@active@; }
            QLabel[muted="true"] { color:palette(placeholder-text); }
            QLabel[heading="true"] { padding:2px 0; font-weight:600; }
        )",editor::graphite(palette())));
        auto *layout=column(this,4);
        m_pages=new QStackedWidget;m_pages->setObjectName("studio-pages");
        layout->addWidget(m_pages,1);
        buildBrowser();buildEditor();populate(key);
        connect(m_pages,&QStackedWidget::currentChanged,this,[this](int page){
            setWindowTitle(page?label("Object editor"):label("Furniture library"));
        });
        // Mirror the active profile, including cleared shortcuts and second
        // bindings, without invoking the scene's QAction or its undo stack.
        auto bind=[this,parent](const char *id,QKeySequence fallback,QWidget *hint,QString title,auto run){
            auto *source=parent->findChild<QAction *>(id);
            const auto keys=source?source->shortcuts():QList<QKeySequence>{fallback};
            auto *shortcut=new QShortcut(this);
            shortcut->setKeys(keys);
            connect(shortcut,&QShortcut::activated,this,run);
            QStringList labels;
            for(const auto &k:keys)if(!k.isEmpty())labels.append(kriv::shortcutText(k));
            if(hint)hint->setToolTip(labels.isEmpty()?title:title+"  ("+labels.join(" / ")+")");
            return labels.value(0);
        };
        bind("library-find",QKeySequence::Find,m_search,label("Search models, tags and categories"),
             [this]{if(!editing()){m_search->setFocus();m_search->selectAll();}});
        bind("library-edit-model",QKeySequence("Ctrl+E"),m_edit,label("Edit a copy without changing the source"),
             [this]{request(BrowserAction::Edit);});
        bind("file-save",QKeySequence::Save,findChild<QPushButton *>("studio-save"),label("Save to My models without replacing the original"),
             [this]{if(editing())saveCopy(false);});
        bind("library-save-place",QKeySequence("Ctrl+Return"),findChild<QPushButton *>("studio-save-place"),
             label("Save && place").replace("&&","&"),[this]{if(editing())saveCopy(true);});
        bind("edit-undo",QKeySequence::Undo,m_undo,label("Undo"),[this]{history(-1);});
        bind("edit-redo",QKeySequence::Redo,m_redo,label("Redo"),[this]{history(1);});
        bind("duplicate-furniture",QKeySequence("Ctrl+D"),m_duplicate,label("Duplicate part"),
             [this]{if(editing() && m_part>=0)append(-1);});
        bind("edit-delete",QKeySequence::Delete,m_remove,label("Remove part"),[this]{if(editing())removePart();});
        m_frameKey=bind("frame-room",QKeySequence("F"),findChild<QToolButton *>("studio-fit"),label("Frame model"),
             [this]{(editing()?m_canvas:m_sample)->resetView();});
    }
    ~Studio() override {m_loader.clear();m_loader.waitForDone();}
    void reject() override {
        if(editing()){back();return;}
        QDialog::reject();
    }
    void done(int result) override {
        // A dismissed browser cannot place or edit a late worker result.
        ++m_request;m_loading=false;m_pending=BrowserAction::None;
        QDialog::done(result);
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        // In a narrow window the title bar already identifies the editor.
        // Leave the editable model name and both save actions on one line.
        if(!m_editorTitle)return;
        auto *bar=m_editorTitle->parentWidget()->layout();
        const int room=bar->minimumSize().width()+
            (m_editorTitle->isHidden()?m_editorTitle->sizeHint().width()+bar->spacing():0);
        m_editorTitle->setVisible(width()>=room+80);
    }
    void closeEvent(QCloseEvent *event) override {
        if(editing() && !discard()){event->ignore();return;}
        QDialog::reject();
        event->accept();
    }
    void keyPressEvent(QKeyEvent *event) override {
        if(event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter){
            if(!editing()){
                if(!event->isAutoRepeat())request(focusWidget()==m_edit?BrowserAction::Edit:BrowserAction::Place);
            }else if(focusWidget())focusWidget()->clearFocus();
            event->accept();return;
        }
        QDialog::keyPressEvent(event);
    }
private:
    QVector<Entry> m_entries;
    Builtin m_builtin;
    Place m_place;
    Saved m_saved;
    QStackedWidget *m_pages=nullptr;
    QTreeWidget *m_sources=nullptr,*m_categories=nullptr;
    Grid *m_grid=nullptr;
    QLineEdit *m_search=nullptr,*m_name=nullptr;
    QComboBox *m_category=nullptr;
    BrowserLabel *m_title=nullptr,*m_sourceLine=nullptr;
    QLabel *m_facts=nullptr,*m_status=nullptr,*m_count=nullptr,*m_hint=nullptr;
    Tiles *m_tiles=nullptr;
    Preview *m_sample=nullptr,*m_canvas=nullptr;
    QPushButton *m_edit=nullptr,*m_placeButton=nullptr;
    QThreadPool m_loader;
    enum class BrowserAction { None,Edit,Place };
    BrowserAction m_pending=BrowserAction::None;
    int m_request=0,m_current=-1;
    bool m_loading=false;
    QByteArray m_bytes;
    std::optional<Model> m_model;
    QTreeWidget *m_parts=nullptr;
    QToolButton *m_undo=nullptr,*m_redo=nullptr,*m_duplicate=nullptr,*m_remove=nullptr;
    QLineEdit *m_partName=nullptr;
    QCheckBox *m_visible=nullptr,*m_lock=nullptr,*m_fitWidth=nullptr,*m_keepWidth=nullptr;
    QComboBox *m_guides=nullptr;
    QString m_editorHint;
    QDoubleSpinBox *m_values[3][3]{};
    QWidget *m_offset=nullptr;
    QLabel *m_extents=nullptr,*m_message=nullptr,*m_editorTitle=nullptr;
    QPushButton *m_finish=nullptr;
    int m_part=-1;
    struct Step { Assembly assembly;int selected; };
    QVector<Step> m_past,m_future;
    std::optional<Step> m_beforeDrag;
    QVector3D m_gestureSize;
    Assembly m_initial;
    QString m_defaultName,m_defaultGroup,m_frameKey;
    bool editing() const {return m_pages->currentIndex()==1;}
    static QTreeWidget *tree(const QString &name) {
        auto *view=new QTreeWidget;view->setObjectName(name);
        view->setHeaderHidden(true);view->setColumnCount(2);view->setRootIsDecorated(false);
        view->header()->setStretchLastSection(false);
        view->header()->setSectionResizeMode(0,QHeaderView::Stretch);
        view->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        view->setUniformRowHeights(true);view->setIndentation(13);
        view->setTextElideMode(Qt::ElideRight);
        view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        return view;
    }
    static QTreeWidgetItem *row(QTreeWidget *list,const QString &text,const QString &icon,int n,const QVariant &value) {
        auto *item=new QTreeWidgetItem(list,{text,n<0?QString():QString::number(n)});
        if(!icon.isEmpty())item->setIcon(0,outlineIcon(icon));
        item->setData(0,Qt::UserRole,value);item->setToolTip(0,text);
        item->setForeground(1,list->palette().placeholderText());
        return item;
    }
    static QLabel *heading(const QString &text){
        auto *title=plain(text);title->setProperty("heading",true);return title;
    }
    static QSplitter *split(QVBoxLayout *layout){
        auto *body=new QSplitter;body->setChildrenCollapsible(false);
        body->setHandleWidth(5);layout->addWidget(body,1);return body;
    }
    static void distribute(QSplitter *body,int a,int b,int c){
        body->setStretchFactor(0,0);body->setStretchFactor(1,1);body->setStretchFactor(2,0);
        body->setSizes({a,b,c});
    }
    void buildBrowser(){
        auto *page=new QWidget;m_pages->addWidget(page);
        auto *layout=column(page,0);
        auto *top=panel("studioTop");auto *bar=line();top->setLayout(bar);bar->setContentsMargins(5,3,5,3);
        auto *scene=action("studio-scene","arrow-back-up",label("Scene"));
        connect(scene,&QPushButton::clicked,this,&QDialog::reject);
        bar->addWidget(scene);bar->addSpacing(5);bar->addWidget(heading(label("Library")));
        bar->addStretch(1);
        m_search=new LibrarySearch;m_search->setObjectName("studio-search");
        m_search->setPlaceholderText(label("Search models, tags and categories"));
        m_search->setToolTip(label("Search models, tags and categories"));
        m_search->setMinimumWidth(fontMetrics().horizontalAdvance(m_search->placeholderText())+50);
        m_search->setClearButtonEnabled(true);m_search->addAction(outlineIcon("search"),QLineEdit::LeadingPosition);
        bar->addWidget(m_search,3);bar->addStretch(1);
        auto *scale=new QSlider(Qt::Horizontal);scale->setRange(103,220);scale->setValue(154);
        scale->setFixedWidth(84);scale->setToolTip(label("Thumbnail size"));scale->setAccessibleName(scale->toolTip());
        bar->addWidget(scale);
        auto *tiles=tool("studio-tiles","layout-grid",label("Tiles"));
        auto *list=tool("studio-list","list-tree",label("List"));
        tiles->setCheckable(true);list->setCheckable(true);tiles->setChecked(true);
        bar->addWidget(tiles);bar->addWidget(list);layout->addWidget(top);
        auto *body=split(layout);
        auto *rail=panel();auto *sources=column(rail);rail->setMinimumWidth(134);
        sources->addWidget(heading(label("Libraries")));
        m_sources=tree("studio-sources");sources->addWidget(m_sources);
        sources->addSpacing(4);
        sources->addWidget(heading(label("Categories")));
        m_categories=tree("studio-categories");sources->addWidget(m_categories,3);
        body->addWidget(rail);
        auto *well=panel("studioWell");auto *cards=column(well,3);
        m_grid=new Grid;m_grid->setMinimumWidth(150);
        m_tiles=new Tiles(m_grid,m_entries,m_builtin);m_grid->setItemDelegate(m_tiles);
        cards->addWidget(m_grid,1);body->addWidget(well);
        auto *details=panel();auto *info=column(details);
        // Long catalogue strings elide within a stable header. Keep room
        // for translated command labels and typical two-part breadcrumbs.
        details->setMinimumWidth(286);
        auto *commands=line(3);
        m_title=new BrowserLabel;m_title->setProperty("heading",true);m_title->setObjectName("studio-title");
        commands->addWidget(m_title,1);
        m_edit=action("studio-edit","pencil",{});m_edit->setFixedWidth(26);
        m_edit->setAccessibleName(label("Edit model"));
        m_placeButton=action("studio-place","cube-plus",label("Place"));
        m_placeButton->setToolTip(label("Place in the scene")+"  (Enter)");
        m_placeButton->setProperty("primary",true);
        commands->addWidget(m_edit);commands->addWidget(m_placeButton);info->addLayout(commands);
        m_facts=plain();m_facts->setObjectName("studio-dimensions");
        m_facts->setToolTip(label("Overall width × depth × height"));info->addWidget(m_facts);
        m_sourceLine=new BrowserLabel;m_sourceLine->setObjectName("studio-origin");
        m_sourceLine->setForegroundRole(QPalette::PlaceholderText);info->addWidget(m_sourceLine);
        m_status=plain();m_status->setObjectName("studio-feedback");
        m_status->setWordWrap(true);m_status->hide();info->addWidget(m_status);
        m_sample=new Preview;m_sample->setObjectName("studio-preview");
        m_sample->setToolTip(label("Drag to orbit. Shift-drag to pan. Double-click to edit."));
        m_sample->activated=[this]{request(BrowserAction::Edit);};
        info->addWidget(m_sample,1);
        body->addWidget(details);
        body->setStretchFactor(0,0);body->setStretchFactor(1,1);body->setStretchFactor(2,1);
        int railWidth=186;
        for(const auto &entry:std::as_const(m_entries))if(!entry.kind.isEmpty())
            railWidth=std::max(railWidth,fontMetrics().horizontalAdvance(entry.asset.category)+62);
        body->setSizes({std::min(railWidth,220),676,336});
        auto *foot=panel("studioFoot");auto *status=line(12);
        foot->setLayout(status);status->setContentsMargins(10,3,10,3);
        m_count=plain();m_count->setObjectName("studio-count");
        m_hint=plain(label("Double-click to edit    |    Enter to place"));
        m_hint->setObjectName("studio-hint");m_hint->setProperty("muted",true);
        status->addWidget(m_count);status->addStretch();status->addWidget(m_hint);
        layout->addWidget(foot);
        connect(m_search,&QLineEdit::textChanged,this,[this]{filter();});
        connect(m_sources,&QTreeWidget::currentItemChanged,this,[this]{categories();filter();});
        connect(m_categories,&QTreeWidget::currentItemChanged,this,[this]{filter();});
        connect(m_grid,&QListWidget::currentItemChanged,this,[this]{preview();});
        connect(m_grid,&QListWidget::itemDoubleClicked,this,[this]{
            request(BrowserAction::Edit);
        });
        connect(m_edit,&QPushButton::clicked,this,[this]{openEditor();});
        connect(m_placeButton,&QPushButton::clicked,this,[this]{placeCurrent();});
        const auto mode=[this,tiles,list,scale](bool grid){
            tiles->setChecked(grid);list->setChecked(!grid);scale->setEnabled(grid);
            m_grid->layoutItems(grid,scale->value());
        };
        connect(tiles,&QToolButton::clicked,this,[mode]{mode(true);});
        connect(list,&QToolButton::clicked,this,[mode]{mode(false);});
        connect(scale,&QSlider::valueChanged,this,[mode]{mode(true);});
        m_loader.setMaxThreadCount(1);
    }

    static QString selectedValue(QTreeWidget *list){
        const auto *item=list->currentItem();return item?item->data(0,Qt::UserRole).toString():QString();
    }
    void populate(const QString &key){
        int target=0;
        m_current=-1;
        QMap<QString,int> counts;
        QMap<QString,QString> libraries;
        {
            QSignalBlocker a(m_grid),b(m_sources);
            m_grid->clear();m_sources->clear();
            for(int i=0;i<m_entries.size();++i){
                const auto &entry=m_entries.at(i);
                if(entry.key()==key)target=i;
                ++counts[entry.manifest];libraries.insert(entry.manifest,entry.library);
                auto *tile=new QListWidgetItem(entry.asset.name,m_grid);
                tile->setData(Qt::UserRole,i);
                tile->setToolTip(Qt::convertFromPlainText(entry.asset.name+"\n"+entry.library+" / "+entry.asset.category));
            }
            auto *all=row(m_sources,label("All models"),"layout-grid",m_entries.size(),QString{});
            const auto local=Model::manifestPath();
            auto *mine=row(m_sources,label("My models"),"archive",counts.value(local),local);
            for(auto it=libraries.cbegin();it!=libraries.cend();++it)if(it.key()!=local)
                row(m_sources,it.value(),it.key()==":builtin"?"cube":"folders",counts.value(it.key()),it.key());
            m_sources->ensurePolished();
            const auto rows=std::min(m_sources->topLevelItemCount(),8);
            m_sources->setMaximumHeight(rows*m_sources->sizeHintForRow(0)+2*m_sources->frameWidth());
            const bool personal=target<m_entries.size() && m_entries.at(target).manifest==local;
            m_sources->setCurrentItem(personal?mine:all);
        }
        categories();filter(target);
    }
    void categories(){
        const auto source=selectedValue(m_sources);
        const QSignalBlocker guard(m_categories);
        m_categories->clear();
        QMap<QString,int> counts;
        int n=0;
        for(const auto &e:std::as_const(m_entries))if(source.isEmpty() || e.manifest==source){
            ++counts[e.asset.category];++n;
        }
        auto *all=row(m_categories,label("All categories"),"filter",n,QString{});
        for(auto it=counts.cbegin();it!=counts.cend();++it)
            row(m_categories,it.key(),{},it.value(),it.key());
        m_categories->setCurrentItem(all);
    }
    void filter(int target=-1){
        const auto source=selectedValue(m_sources),category=selectedValue(m_categories);
        const auto terms=m_search->text().simplified().split(' ',Qt::SkipEmptyParts);
        int first=-1,count=0;
        if(target<0)target=m_grid->currentRow();
        {
            QSignalBlocker guard(m_grid);m_grid->setUpdatesEnabled(false);
            for(int i=0;i<m_entries.size();++i){
                const auto &e=m_entries.at(i);
                bool match=(source.isEmpty() || e.manifest==source) && (category.isEmpty() || category==e.asset.category);
                if(match && !terms.isEmpty()){
                    const auto text=e.asset.name+' '+e.asset.category+' '+e.asset.tags.join(' ')+' '+e.library+' '+e.kind;
                    for(const auto &term:terms)if(!text.contains(term,Qt::CaseInsensitive)){match=false;break;}
                }
                if(match){++count;if(first<0)first=i;}
                m_grid->item(i)->setHidden(!match);
            }
            if(target<0 || target>=m_grid->count() || m_grid->item(target)->isHidden())target=first;
            m_grid->setCurrentRow(target);m_grid->setUpdatesEnabled(true);
        }
        const auto tally=count==m_entries.size()?QString::number(count):QString("%1 / %2").arg(count).arg(m_entries.size());
        m_count->setText(label("Models: %1").arg(tally));
        if(target>=0)m_grid->scrollToItem(m_grid->currentItem(),QAbstractItemView::EnsureVisible);
        // Keep the current orbit and ready actions when filtering the same item.
        if(target!=m_current || !m_placeButton->isEnabled())preview();
    }
    void feedback(const QString &text){
        m_status->setText(text);m_status->setVisible(!text.isEmpty());
        m_hint->setVisible(text.isEmpty());
    }
    void request(BrowserAction action){
        if(editing() || m_current<0)return;
        // Enter, Ctrl+E or a double click can arrive during the 35 ms debounce.
        // Consume once, only for this selection, never on a later result.
        if(m_loading){m_pending=action;return;}
        if(action==BrowserAction::Edit && m_edit->isEnabled())openEditor();
        else if(action==BrowserAction::Place)placeCurrent();
    }
    void preview(const QString &failure={}){
        m_current=m_grid->currentRow();m_loader.clear();m_bytes.clear();
        const int serial=++m_request;
        m_pending=BrowserAction::None;m_loading=m_current>=0;
        m_placeButton->setEnabled(false);m_edit->setEnabled(false);
        m_sample->display({});feedback(failure);
        if(m_current<0){
            m_title->showText(label("No models"));m_facts->clear();m_sourceLine->showText({});
            feedback(selectedValue(m_sources)==Model::manifestPath() && m_search->text().isEmpty()?
                     label("Use Edit model to make your first copy."):label("Try a different search or category."));
            return;
        }
        const auto entry=m_entries.at(m_current);
        m_title->showText(entry.asset.name);m_facts->setText(label("Preparing preview…"));
        m_sourceLine->showText(entry.library+" / "+entry.asset.category);
        // A fast keyboard pass should not parse all the GLBs it crosses.
        QTimer::singleShot(35,this,[this,serial,entry]{
            if(serial!=m_request)return;
            QPointer<Studio> owner(this);
            m_loader.start([owner,serial,entry,builtin=m_builtin]{
                auto data=load(entry,builtin);
                QMetaObject::invokeMethod(qApp,[owner,serial,data=std::move(data)]() mutable {
                    if(!owner || owner->m_request!=serial)return;
                    owner->m_loading=false;
                    const auto action=owner->m_pending;owner->m_pending=BrowserAction::None;
                    if(!data.error.isEmpty()){
                        owner->m_facts->clear();owner->feedback(data.error);return;
                    }
                    owner->m_bytes=std::move(data.bytes);
                    owner->m_facts->setText(dimensions(data.model.extent()));
                    owner->m_sample->display(std::move(data.model));
                    owner->m_edit->setEnabled(true);owner->m_placeButton->setEnabled(true);
                    if(owner->isVisible())owner->request(action);
                },Qt::QueuedConnection);
            },1);
        });
    }
    void placeCurrent(){
        if(m_current<0 || !m_placeButton->isEnabled())return;
        QString error;
        auto entry=m_entries.at(m_current);
        if(entry.kind.isEmpty())entry.asset.sha256=QString::fromLatin1(QCryptographicHash::hash(m_bytes,QCryptographicHash::Sha256).toHex());
        if(m_place(entry,error))accept();
        else feedback(error);
    }
    QWidget *transformFields(int group,const QString &text){
        auto *block=panel("studioWell");auto *fields=column(block,5);
        auto *header=line();header->addWidget(plain(text),1);
        if(group==1){
            m_lock=new QCheckBox(label("Link"));m_lock->setObjectName("studio-link");
            m_lock->setToolTip(label("Keep proportions when resizing"));header->addWidget(m_lock);
        }
        fields->addLayout(header);
        auto *stack=new QVBoxLayout;stack->setSpacing(1);fields->addLayout(stack);
        for(int axis=0;axis<3;axis++){
            auto *field=new QDoubleSpinBox;
            field->setObjectName(QString("studio-%1-%2").arg(QStringList{"move","size","rotate"}[group],QString("xyz").mid(axis,1)));
            field->setProperty("edge",axis==0?"first":axis==2?"last":"");
            field->setAccessibleName(text+" "+QString("XYZ").mid(axis,1));
            field->setKeyboardTracking(false);field->setAccelerated(true);
            field->setRange(group==1?.01:group==2?-3600:-30000,group==2?3600:30000);
            field->setDecimals(group==2?1:2);field->setSingleStep(group==2?5:1);
            field->setSuffix(group==2?QString("°"):label(" mm"));field->setAlignment(Qt::AlignRight);
            auto *row=line();
            auto *axisName=new AxisScrub(QString("XYZ").mid(axis,1),field);
            axisName->setObjectName(field->objectName()+"-drag");
            axisName->change=[this,group,axis](double value,bool done){
                gesture(done,[&]{if(std::isfinite(value))applyValue(group,axis,value,m_gestureSize);});
            };
            if(editor::graphite(palette()))axisName->setStyleSheet("color:"+QStringList{"#e57476","#96c66b","#78a6ee"}[axis]);
            row->addWidget(axisName);row->addWidget(field,1);stack->addLayout(row);
            m_values[group][axis]=field;
            connect(field,&QDoubleSpinBox::valueChanged,this,[this,group,axis](double value){editValue(group,axis,value);});
        }
        if(group==1){
            auto *fit=line();
            m_fitWidth=new QCheckBox(label("Fit width"));m_fitWidth->setObjectName("studio-fit-width");
            m_fitWidth->setToolTip(label("Adjust X without scaling the side parts. Includes hidden parts."));
            m_guides=new QComboBox;m_guides->setObjectName("studio-width-guides");
            m_guides->setAccessibleName(label("Width guides"));
            m_guides->setToolTip(label("Use one guide for a chair, two for a sofa with two cushions."));
            for(int i=1;i<=Model::maxWidthGuides;++i)m_guides->addItem(label("Guides: %1").arg(i));
            m_keepWidth=new QCheckBox(label("Keep width"));m_keepWidth->setObjectName("studio-keep-width");
            m_keepWidth->setToolTip(label("Never stretch this part when fitting the whole model."));
            fit->addWidget(m_fitWidth);fit->addWidget(m_keepWidth);
            fit->addStretch(1);fit->addWidget(m_guides);fields->addLayout(fit);
            connect(m_keepWidth,&QCheckBox::clicked,this,[this](bool on){
                if(m_part>=0)change([&]{m_model->state.pieces[m_part].keepWidth=on;},true);
            });
            connect(m_fitWidth,&QCheckBox::toggled,this,[this](bool on){
                if(on)m_lock->setChecked(false);
                setWidthMode();
            });
            connect(m_lock,&QCheckBox::toggled,this,[this](bool on){
                if(on && m_part<0)m_fitWidth->setChecked(false);
            });
            connect(m_guides,&QComboBox::currentIndexChanged,this,[this]{setWidthMode();});
        }
        return block;
    }
    void buildEditor(){
        auto *page=new QWidget;m_pages->addWidget(page);
        auto *layout=column(page,0);
        auto *top=panel("studioTop");auto *bar=line(3);top->setLayout(bar);bar->setContentsMargins(5,3,5,3);
        auto *browser=action("studio-back","arrow-back-up",label("Library"));
        connect(browser,&QPushButton::clicked,this,[this]{back();});
        bar->addWidget(browser);bar->addSpacing(6);
        m_editorTitle=heading(label("Object editor"));m_editorTitle->hide();bar->addWidget(m_editorTitle);
        bar->addSpacing(8);
        m_undo=tool("studio-undo","arrow-back-up",label("Undo"));
        m_redo=tool("studio-redo","arrow-forward-up",label("Redo"));
        connect(m_undo,&QToolButton::clicked,this,[this]{history(-1);});
        connect(m_redo,&QToolButton::clicked,this,[this]{history(1);});
        bar->addWidget(m_undo);bar->addWidget(m_redo);bar->addStretch();
        m_name=new QLineEdit;m_name->setObjectName("studio-name");m_name->setMaxLength(120);
        m_name->setPlaceholderText(label("Model name"));m_name->setAccessibleName(m_name->placeholderText());
        m_name->setMinimumWidth(90);m_name->setMaximumWidth(300);bar->addWidget(m_name,2);
        m_category=new QComboBox;m_category->setObjectName("studio-category");m_category->setEditable(true);
        m_category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_category->setMinimumContentsLength(6);m_category->setMaximumWidth(188);
        m_category->lineEdit()->setMaxLength(120);m_category->setAccessibleName(label("Category"));
        m_category->setToolTip(label("Select a category or type a new one"));
        bar->addWidget(m_category,1);
        auto *save=action("studio-save","device-floppy",label("Save copy"));
        save->setToolTip(label("Save to My models without replacing the original"));
        auto *place=action("studio-save-place","cube-plus",label("Save && place"));place->setProperty("primary",true);
        place->setToolTip(place->text().replace("&&","&"));
        connect(save,&QPushButton::clicked,this,[this]{saveCopy(false);});
        connect(place,&QPushButton::clicked,this,[this]{saveCopy(true);});
        bar->addWidget(save);bar->addWidget(place);layout->addWidget(top);
        auto *body=split(layout);
        auto *rail=panel();auto *list=column(rail);rail->setMinimumWidth(152);
        auto *partTools=line(2);partTools->addWidget(heading(label("Parts")),1);
        m_duplicate=tool("studio-duplicate","stack-2",label("Duplicate part"));
        m_remove=tool("studio-remove","trash",label("Remove part"));
        connect(m_duplicate,&QToolButton::clicked,this,[this]{append(-1);});
        connect(m_remove,&QToolButton::clicked,this,[this]{removePart();});
        partTools->addWidget(m_duplicate);partTools->addWidget(m_remove);list->addLayout(partTools);
        m_parts=tree("studio-parts");list->addWidget(m_parts,1);
        connect(m_parts,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item){
            if(item)selectPart(item->data(0,Qt::UserRole).toInt());
        });
        auto *add=line();
        auto *cube=action("studio-box","cube-plus",label("Box"));
        auto *cylinder=action("studio-cylinder","circle",label("Cylinder"));
        connect(cube,&QPushButton::clicked,this,[this]{append(Model::boxSource);});
        connect(cylinder,&QPushButton::clicked,this,[this]{append(Model::cylinderSource);});
        add->addWidget(cube,1);add->addWidget(cylinder,1);list->addLayout(add);body->addWidget(rail);
        auto *middle=panel("studioWell");auto *view=column(middle,3);
        auto *views=line(2);
        auto *fit=tool("studio-fit","focus-2",label("Frame model"));
        auto *grid=tool("studio-grid-lines","grid-4x4",label("Show grid"));
        grid->setCheckable(true);grid->setChecked(true);
        views->addWidget(fit);views->addWidget(grid);
        auto *direction=new QComboBox;direction->setObjectName("studio-view");
        direction->addItems({label("3D view"),label("Front"),label("Right"),label("Top")});
        views->addWidget(direction);views->addStretch();
        m_extents=plain();m_extents->setProperty("muted",true);
        m_extents->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        m_extents->setAlignment(Qt::AlignRight|Qt::AlignVCenter);views->addWidget(m_extents,3);
        view->addLayout(views);
        m_canvas=new Preview;m_canvas->setObjectName("studio-canvas");m_canvas->showHandles(true);
        m_canvas->selected=[this](int part){selectPart(part);};
        m_canvas->orbited=[direction]{direction->setCurrentIndex(0);};
        m_canvas->dragged=[this](QVector3D move,bool done){drag(move,done);};
        connect(fit,&QToolButton::clicked,this,[this,direction]{m_canvas->resetView();direction->setCurrentIndex(0);});
        connect(grid,&QToolButton::toggled,m_canvas,&Preview::showGrid);
        connect(direction,&QComboBox::activated,this,[this](int i){
            const double quarter=std::acos(-1.)*.5;
            m_canvas->setView(i==0?.56:i==2?quarter:0.,i==0?.39:i==3?quarter:0.);
        });
        view->addWidget(m_canvas,1);body->addWidget(middle);
        auto *inspector=panel();auto *right=column(inspector,4);
        auto *scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto *content=new QWidget;auto *form=column(content,2);
        auto *title=line();
        m_partName=new QLineEdit;m_partName->setObjectName("studio-part-name");m_partName->setMaxLength(100);
        m_partName->setAccessibleName(label("Part name"));
        m_visible=new QCheckBox(label("Visible"));m_visible->setObjectName("studio-visible");
        title->addWidget(m_partName,1);title->addWidget(m_visible);form->addLayout(title);
        connect(m_partName,&QLineEdit::editingFinished,this,[this]{
            if(!m_model || m_part<0)return;
            const auto name=m_partName->text().simplified();
            if(name.isEmpty()){refreshControls();return;}
            change([&]{m_model->state.pieces[m_part].name=name;},true);
        });
        connect(m_visible,&QCheckBox::clicked,this,[this](bool on){
            if(m_part>=0)change([&]{m_model->state.pieces[m_part].visible=on;},true);
        });
        m_offset=transformFields(0,label("Offset"));form->addWidget(m_offset);
        form->addWidget(transformFields(1,label("Size")));
        form->addWidget(transformFields(2,label("Rotation")));
        auto *material=panel("studioWell");auto *colors=column(material,5);
        auto *paint=line();
        m_finish=action("studio-finish","palette",label("Finish"));
        auto *clear=tool("studio-original","history",label("Original material"));
        paint->addWidget(m_finish,1);paint->addWidget(clear);colors->addLayout(paint);
        connect(m_finish,&QPushButton::clicked,this,[this]{
            const auto current=transform().finish;
            const auto color=QColorDialog::getColor(current.isValid()?current:QColor("#ad8a71"),this,label("Finish"));
            if(color.isValid())setFinish(color);
        });
        connect(clear,&QToolButton::clicked,this,[this]{setFinish({});});
        auto *swatches=line(3);
        for(const auto *hex:{"#ded9ce","#ab8a69","#79513c","#c46b48","#567570","#455979","#303335"}){
            auto *chip=new QToolButton;
            chip->setObjectName("studio-paint-"+QString::fromLatin1(hex+1));
            chip->setAccessibleName(QString::fromLatin1(hex));chip->setToolTip(QString::fromLatin1(hex));
            chip->setMinimumSize(16,18);chip->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
            chip->setStyleSheet(QString("QToolButton{background:%1;min-height:14px;padding:0;border:1px solid transparent;}"
                                        "QToolButton:hover,QToolButton:focus{border:1px solid palette(text);}").arg(hex));
            connect(chip,&QToolButton::clicked,this,[this,hex]{setFinish(QColor(hex));});
            swatches->addWidget(chip);
        }
        colors->addLayout(swatches);form->addWidget(material);
        auto *reset=action("studio-reset","history",label("Reset transform"));
        connect(reset,&QPushButton::clicked,this,[this]{
            change([this]{
                const auto finish=transform().finish;
                transform()=Transform{};transform().finish=finish;
            });
        });
        form->addWidget(reset);form->addStretch(1);
        scroll->setWidget(content);right->addWidget(scroll,1);
        // A short editor may also need a vertical scroll bar. Never clip
        // the guide picker, including translated labels at fractional scale.
        content->ensurePolished();
        const int row=m_fitWidth->sizeHint().width()+m_guides->sizeHint().width()+26;
        inspector->setMinimumWidth(std::max(188,row+scroll->verticalScrollBar()->sizeHint().width()));
        body->addWidget(inspector);distribute(body,220,650,244);
        m_message=plain();m_message->setWordWrap(true);m_message->setProperty("muted",true);
        layout->addWidget(m_message);
    }

    void openEditor(){
        if(m_current<0 || m_bytes.isEmpty() || editing())return;
        const auto &entry=m_entries.at(m_current);
        QString error;
        auto model=Model::open(entry.asset,m_bytes,entry.manifest==Model::manifestPath(),error);
        if(!model){feedback(error);return;}
        m_model=std::move(model);
        m_initial=m_model->state;m_past.clear();m_future.clear();m_beforeDrag.reset();
        m_part=-1;
        {
            const QSignalBlocker a(m_fitWidth),b(m_guides);
            m_fitWidth->setChecked(m_model->widthGuides>0);
            m_guides->setCurrentIndex(std::max(0,m_model->widthGuides-1));
        }
        findChild<QComboBox *>("studio-view")->setCurrentIndex(0);
        m_defaultName=label("%1 copy").arg(entry.asset.name).left(120);
        m_defaultGroup=entry.asset.category.left(120);
        m_name->setText(m_defaultName);
        m_category->clear();
        QSet<QString> names;
        for(const auto &e:std::as_const(m_entries))names.insert(e.asset.category);
        auto categories=names.values();categories.sort(Qt::CaseInsensitive);m_category->addItems(categories);
        m_category->setEditText(m_defaultGroup);
        m_pages->setCurrentIndex(1);
        m_canvas->display(m_model->evaluate());refreshParts();m_canvas->setFocus();
        auto hint=label("Click a part    |    Drag to orbit    |    Shift-drag to pan    |    Wheel to zoom");
        if(!m_frameKey.isEmpty())hint+="    |    "+label("%1 to frame").arg(m_frameKey);
        m_editorHint=hint;
        widthHint();
    }
    bool discard(){
        if(!m_model || (m_model->state==m_initial && m_name->text()==m_defaultName &&
                        m_category->currentText()==m_defaultGroup))return true;
        QMessageBox box(QMessageBox::Question,label("Object editor"),label("Save the edited model before leaving?"),
                        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,this);
        box.setDefaultButton(QMessageBox::Save);
        const auto choice=box.exec();
        return choice==QMessageBox::Discard || (choice==QMessageBox::Save && saveCopy(false));
    }
    void back(){
        if(discard() && editing())leave();
    }
    void leave(){
        m_pages->setCurrentIndex(0);
        m_canvas->display({});m_model.reset();m_initial={};
        m_beforeDrag.reset();m_past.clear();m_future.clear();
        m_grid->setFocus();
    }
    bool saveCopy(bool place){
        if(!m_model)return false;
        if(focusWidget())focusWidget()->clearFocus();
        QString error;
        auto result=m_model->saveCopy(m_name->text(),m_category->currentText(),portrait(m_canvas->model()),error);
        if(!result){m_message->setText(error);return false;}
        const auto path=Model::manifestPath();
        const auto library=loadAssetLibrary(path,error);
        if(!library){m_message->setText(error);return false;}
        m_saved(*library);
        const auto key=path+QChar(0)+result->id;
        QSet<QString> known;
        for(const auto &entry:std::as_const(m_entries))known.insert(entry.key());
        for(const auto &asset:library->assets)
            if(!known.contains(path+QChar(0)+asset.id))m_entries.append({path,label("My models"),{},asset});
        leave();
        {const QSignalBlocker b(m_search);m_search->clear();}
        populate(key);
        if(place && m_current>=0){
            if(m_place(m_entries.at(m_current),error))accept();
            else preview(error);
        }
        return true;
    }
    Transform &transform(){
        return m_part<0?m_model->state.world:m_model->state.pieces[m_part].transform;
    }
    void refreshParts(){
        const auto &pieces=m_model->state.pieces;
        const int scroll=m_parts->verticalScrollBar()->value();
        {
            QSignalBlocker lock(m_parts);m_parts->clear();
            row(m_parts,label("Whole model"),"hierarchy-2",pieces.size(),-1);
            for(int i=0;i<pieces.size();++i){
                const auto &p=pieces.at(i);
                auto *item=row(m_parts,p.name,p.source==Model::cylinderSource?"circle":"cube",-1,i);
                if(!p.visible){
                    item->setForeground(0,m_parts->palette().placeholderText());
                    item->setText(1,label("Hidden"));
                }else if(p.keepWidth){
                    item->setText(1,label("Fixed"));
                    item->setToolTip(1,m_keepWidth->toolTip());
                }
            }
            m_parts->verticalScrollBar()->setValue(scroll);
        }
        selectPart(m_part);
    }
    void selectPart(int index){
        if(!m_model)return;
        m_part=std::clamp(index,-1,int(m_model->state.pieces.size())-1);
        QSignalBlocker lock(m_parts);
        m_parts->setCurrentItem(m_parts->topLevelItem(m_part+1));
        m_canvas->select(m_part);refreshControls();widthHint();
    }
    bool fitting() const {
        return m_model && m_part<0 && m_model->widthGuides>0 && m_model->supportsWidthFit();
    }
    void widthHint(){
        m_message->setText(fitting()?label("Change X to resize parts crossing a guide. Other parts keep their width."):m_editorHint);
    }
    void setWidthMode(){
        if(!m_model || m_part>=0)return;
        m_model->widthGuides=m_fitWidth->isChecked()?m_guides->currentIndex()+1:0;
        refreshControls();widthHint();
    }
    void refreshControls() {
        if(!m_model)return;
        const auto &t=transform();
        const bool piece=m_part>=0;
        m_undo->setEnabled(!m_past.isEmpty());m_redo->setEnabled(!m_future.isEmpty());
        m_duplicate->setEnabled(piece && m_model->canAppend(m_model->state.pieces.at(m_part).source));
        m_remove->setEnabled(piece && m_model->state.pieces.size()>1);
        m_partName->setEnabled(piece);
        m_partName->setText(piece?m_model->state.pieces.at(m_part).name:label("Whole model"));
        m_offset->setVisible(piece);
        m_visible->setVisible(piece);
        const bool fit=fitting();
        if(fit)m_lock->setChecked(false);
        m_fitWidth->setVisible(!piece && m_model->supportsWidthFit());
        m_keepWidth->setVisible(piece && m_model->supportsWidthFit());
        if(piece)m_keepWidth->setChecked(m_model->state.pieces.at(m_part).keepWidth);
        m_guides->setVisible(fit);
        m_canvas->showWidthGuides(fit?m_model->widthGuides:0);
        if(piece)m_visible->setChecked(m_model->state.pieces.at(m_part).visible);
        const auto dims=selectedSize();
        const QVector3D values[]={t.translation*1000.f,dims*1000.f,t.rotation};
        for(int group=0;group<3;++group)for(int axis=0;axis<3;axis++){
            auto *field=m_values[group][axis];QSignalBlocker lock(field);
            field->setEnabled(group!=1 || dims[axis]>.000001f);
            field->setValue(values[group][axis]);
        }
        m_finish->setText(t.finish.isValid()?t.finish.name():label("Original finish"));
        m_extents->setText(dimensions(m_canvas->model().extent()));
        m_extents->setToolTip(label("Overall width × depth × height"));
    }
    void updateModel(bool parts){
        m_canvas->display(m_model->evaluate(),false);
        if(parts)refreshParts();else refreshControls();
    }
    void push(Step before){
        m_past.append(std::move(before));
        if(m_past.size()>100)m_past.removeFirst();
        m_future.clear();
    }
    template<class F> void change(F action,bool parts=false){
        if(!m_model || m_beforeDrag)return;
        Step before{m_model->state,m_part};
        action();
        if(before.assembly==m_model->state)return;
        push(std::move(before));updateModel(parts);
    }
    void history(int delta){
        if(!editing() || !m_model || m_beforeDrag)return;
        auto &from=delta<0?m_past:m_future;
        auto &to=delta<0?m_future:m_past;
        if(from.isEmpty())return;
        to.append({m_model->state,m_part});const auto next=from.takeLast();
        m_model->state=next.assembly;m_part=next.selected;updateModel(true);
    }
    void setFinish(QColor color){change([&]{transform().finish=color;});}
    QVector3D selectedSize() const {
        if(m_part<0 && !m_canvas->model().mesh.isEmpty())return m_canvas->model().localSize;
        return m_model->size(m_part);
    }
    void applyValue(int group,int axis,double value,QVector3D dimensions) {
        auto &t=transform();
        if(group==0)t.translation[axis]=value*.001;
        if(group==1){
            if(axis==0 && fitting()){
                QString error;
                if(!m_model->fitWidth(value*.001,error)){
                    m_message->setText(error);
                    refreshControls();
                }else widthHint();
                return;
            }
            if(dimensions[axis]<=.000001f)return;
            const float ratio=value*.001/dimensions[axis];
            for(int j=0;j<3;++j)if(j==axis || m_lock->isChecked())
                t.scale[j]=std::clamp(t.scale[j]*ratio,.00001f,1.e6f);
        }
        if(group==2)t.rotation[axis]=value;
    }
    void editValue(int group,int axis,double value){
        if(m_model)change([&]{applyValue(group,axis,value,selectedSize());});
    }
    // Re-evaluate from the press snapshot so a back-and-forth gesture never
    // accumulates roundoff or creates dozens of tiny undo records.
    template<class F> void gesture(bool done,F adjust){
        if(!m_model)return;
        if(!m_beforeDrag){
            m_beforeDrag=Step{m_model->state,m_part};
            m_gestureSize=selectedSize();
        }
        if(m_beforeDrag->selected!=m_part){m_beforeDrag.reset();return;}
        m_model->state=m_beforeDrag->assembly;
        adjust();
        if(done){
            if(m_beforeDrag->assembly!=m_model->state)push(*m_beforeDrag);
            m_beforeDrag.reset();
        }
        updateModel(false);
    }
    void drag(QVector3D move,bool done){
        if(m_part<0)return;
        gesture(done,[&]{
            const auto &world=m_model->state.world;
            const auto local=QQuaternion::fromEulerAngles(world.rotation).conjugated().rotatedVector(move)/world.scale;
            auto offset=transform().translation+local;
            for(int i=0;i<3;++i)offset[i]=std::clamp(offset[i],-30.f,30.f);
            transform().translation=offset;
        });
    }
    void append(int source){
        if(!m_model || (source<0 && m_part<0))return;
        Piece part;
        if(source<0){
            part=m_model->state.pieces.at(m_part);
            part.name=label("%1 copy").arg(part.name).left(100);
            part.transform.translation.setX(std::min(30.f,part.transform.translation.x()+.1f));
            part.visible=true;
        } else {
            part.source=source;
            part.name=source==Model::boxSource?label("Box"):label("Cylinder");
            part.transform.scale=source==Model::boxSource?QVector3D(.18f,.06f,.41f):QVector3D(.06f,.4f,.06f);
            part.transform.translation.setX(std::min(29.f,m_model->size(-1).x()*.5f+.045f));
        }
        if(!m_model->canAppend(part.source)){m_message->setText(label("This model has reached its part or mesh limit."));return;}
        change([&]{
            m_part=m_model->state.pieces.size();
            m_model->state.pieces.append(part);
        },true);
        m_parts->scrollToItem(m_parts->currentItem());
    }
    void removePart(){
        if(!m_model || m_part<0 || m_model->state.pieces.size()<=1)return;
        change([this]{m_model->state.pieces.remove(m_part);m_part=-1;},true);
    }
};
}

QString builtinCategory(const QString &kind){
    if(kind=="chair" || kind=="sofa" || kind=="stool")return label("Seating");
    if(kind=="table" || kind=="side_table" || kind=="desk")return label("Tables");
    if(kind=="shelf" || kind=="cabinet")return label("Storage");
    if(kind=="bed")return label("Beds");
    if(kind=="lamp")return label("Lighting");
    if(kind=="rug")return label("Textiles");
    return label("Decor");
}

QDialog *createLibraryStudio(QWidget *parent,QVector<Entry> entries,const QString &initial,
                            Builtin builtin,Place place,Saved saved,Import import) {
    return new Studio(parent,std::move(entries),initial,std::move(builtin),std::move(place),std::move(saved),std::move(import));
}
}
