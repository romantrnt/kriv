#include "shortcut_text.hpp"
#include "editor_strip.hpp"
#include "editor_colors.hpp"
#include "viewport_tool.hpp"
#include "ui_icons.hpp"
#include "window.hpp"
#include "plan.hpp"
#include "viewport.hpp"
#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QDockWidget>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QResizeEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QSplitter>
#include <QSettings>
#include <QFormLayout>
#include <QTabBar>
#include <QTimer>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolBar>
#include <utility>
#include <QToolButton>
#include <QStyle>
#include <QStylePainter>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QStatusBar>
#include <QPainter>
#include <QPainterPath>
#include <QRegion>
#include <QMouseEvent>
#include <QPushButton>
#include <QPointer>
#include "user_settings.hpp"
#include "ui_preferences.hpp"
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>

namespace kriv {
namespace {
// QRegion is integer-only. Keep one logical pixel of coverage beyond
// the curve so that it never eats the antialiased edge, also at 2x.
QRegion coverage(const QPainterPath &path,const QRect &bounds) {
    const QRegion shape(path.toFillPolygon().toPolygon());
    return (shape|shape.translated(1,0)|shape.translated(-1,0)|
            shape.translated(0,1)|shape.translated(0,-1)) & QRegion(bounds);
}

// A dock contains opaque widgets (including a GL viewport). A radius on the
// title stylesheet alone cannot clip them. Clip the host as one hit region
// and composite its antialiased inner edge above the children. Only the
// perimeter participates in repaint; the 3D surface remains a native child.
class EditorEdge final : public QWidget {
    static constexpr int radius=6;
public:
    explicit EditorEdge(QWidget *host):QWidget(host) {
        setObjectName("editor-edge");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        host->installEventFilter(this);
        refit();
    }
    void refit() {
        auto *host=parentWidget();
        if(host->isWindow() || host->width()<2*radius || host->height()<2*radius) {
            host->clearMask();hide();return;
        }
        const auto r=host->rect();
        QPainterPath clip;
        clip.addRoundedRect(QRectF(r),radius,radius);
        host->setMask(coverage(clip,r));
        setGeometry(r);
        const auto inset=r.adjusted(1,1,-1,-1);
        QRegion trim=QRegion(r)-QRegion(inset);
        for(int x:{0,r.width()-radius})for(int y:{0,r.height()-radius})
            trim+=QRect(x,y,radius,radius);
        setMask(trim);show();raise();
    }
protected:
    bool eventFilter(QObject *watched,QEvent *e) override {
        if(watched==parentWidget() && (e->type()==QEvent::Resize ||
           e->type()==QEvent::Show || e->type()==QEvent::ParentChange))refit();
        return false;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        // One path for the hit region, backing and fine inner rim.
        const QRectF bounds(rect());
        QPainterPath edge;
        edge.setFillRule(Qt::OddEvenFill);
        edge.addRect(bounds);
        edge.addRoundedRect(bounds,radius,radius);
        p.fillPath(edge,editor::gutter(palette()));
        // Tint the *actual* pane rather than tracing every editor in
        // the same opaque colour. One physical pixel, even at high DPI.
        const qreal line=1./devicePixelRatioF(),half=line/2;
        p.setPen(QPen(editor::graphite(palette())?QColor(255,255,255,13):QColor(0,0,0,17),line));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(bounds.adjusted(half,half,-half,-half),radius-half,radius-half);
    }
};

// A return of the viewport header, not a floating palette. Start flush
// against the full-width header, transition into the left edge with a
// concave shoulder and ease the exposed lower corner. The same contour
// defines the hit area, so a click in the cutout goes to the 3D canvas.
class ViewportReturn final : public QFrame {
    QPainterPath profile() const {
        QPainterPath path;
        const qreal bottom=height(),end=width();
        path.moveTo(0,0);
        path.lineTo(end,0);
        path.lineTo(end,bottom);
        path.lineTo(10,bottom);
        path.quadTo(5,bottom,5,bottom-5);
        path.lineTo(5,5);
        path.quadTo(5,0,0,0);
        path.closeSubpath();
        return path;
    }
public:
    explicit ViewportReturn(QWidget *host):QFrame(host) {
        setObjectName("view-tray");
        setFrameShape(QFrame::NoFrame);
        setAutoFillBackground(false);
    }
protected:
    void resizeEvent(QResizeEvent *event) override {
        QFrame::resizeEvent(event);
        setMask(coverage(profile(),rect()));
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(profile(),editor::toolbar(palette()));
    }
};

// These are still dock title bars: the vacant title area is draggable,
// double-click docks/undocks and the real toggle action owns visibility.
class DockCommand final : public QToolButton {
    const bool closing;
public:
    DockCommand(QDockWidget *dock,bool closeButton,QWidget *parent)
        :QToolButton(parent),closing(closeButton) {
        setObjectName(closing?"editor-close":"editor-float");
        setFixedSize(21,21);setAutoRaise(true);setFocusPolicy(Qt::StrongFocus);
        const auto sync=[this,dock] {
            const auto name=closing?QCoreApplication::translate("QDockWidget","Close"):
                dock->isFloating()?QCoreApplication::translate("QDockWidget","Dock"):
                QCoreApplication::translate("QDockWidget","Float");
            setAccessibleName(name+" "+dock->windowTitle());
            setToolTip(accessibleName());
            setVisible(dock->features().testFlag(closing?QDockWidget::DockWidgetClosable:QDockWidget::DockWidgetFloatable));
        };
        connect(dock,&QDockWidget::featuresChanged,this,sync);
        connect(dock,&QDockWidget::topLevelChanged,this,sync);
        connect(dock,&QWidget::windowTitleChanged,this,sync);
        sync();
        connect(this,&QToolButton::clicked,dock,[this,dock]{
            if(closing)dock->close();else dock->setFloating(!dock->isFloating());
        });
    }
protected:
    void paintEvent(QPaintEvent *e) override {
        QToolButton::paintEvent(e);
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        auto color=palette().windowText().color();
        color.setAlpha(underMouse()||hasFocus()?255:185);
        p.translate((width()-23.)*.5,(height()-23.)*.5);
        p.setPen(QPen(color,1.25,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        if(closing) {
            p.drawLine(QLineF(7.5,7.5,15.5,15.5));p.drawLine(QLineF(7.5,15.5,15.5,7.5));
        } else {
            p.drawRoundedRect(QRectF(6.5,9.5,7,7),1,1);
            p.drawPolyline(QPolygonF{QPointF(9.5,7.5),QPointF(9.5,6.5),
                                      QPointF(16.5,6.5),QPointF(16.5,13.5),QPointF(15.5,13.5)});
        }
    }
};
class DockSymbol final:public QWidget {
    QAction *action;
public:
    DockSymbol(QAction *icon,QWidget *parent):QWidget(parent),action(icon) {
        setFixedSize(24,20);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        // Re-rasterise for the active theme and screen scale, not the startup one.
        const auto icon=action->icon().pixmap(QSize(18,18),devicePixelRatioF());
        const auto size=icon.deviceIndependentSize();
        p.drawPixmap(QPointF((width()-size.width())/2,(height()-size.height())/2),icon);
    }
};
class DockCaption final : public QLabel {
    QString full;
    void resizeEvent(QResizeEvent *event) override {
        QLabel::resizeEvent(event);
        const auto label=fontMetrics().elidedText(full,Qt::ElideRight,contentsRect().width());
        if(text()!=label)setText(label);
    }
public:
    DockCaption(const QString &title,QWidget *parent):QLabel(title,parent),full(title) {
        setAccessibleName(title);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
};
void installDockHeader(QDockWidget *dock,QWidget *content,QWidget *leading=nullptr) {
    auto *title=new QFrame(dock);title->setObjectName("editor-title");
    title->setAccessibleName(dock->windowTitle());
    auto *row=new QHBoxLayout(title);row->setContentsMargins(leading?2:6,2,3,2);row->setSpacing(2);
    row->addWidget(leading?leading:new DockSymbol(dock->toggleViewAction(),title));
    row->addWidget(content,1);
    row->addWidget(new DockCommand(dock,false,title));
    row->addWidget(new DockCommand(dock,true,title));
    dock->setTitleBarWidget(title);
    new EditorEdge(dock);
}

// In 3D the same tool groups sit on the canvas. Do not intercept clicks
// below the last control. Keep a separate column beside the 2D drawing.
class ToolShelf final : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    QSize sizeHint() const override {
        if (!widget() || !widget()->layout()) return QScrollArea::sizeHint();
        return {width(),widget()->layout()->minimumSize().height()+2};
    }
};
// Share the real commands, including enabled states and user shortcuts.
// The centre is still one click. A small corner, right click, native hold
// or Alt+Down opens the same variants without moving the glyph sideways.
class RailButton final : public ViewportTool {
public:
    struct Variant { QAction *command; QAction *redirectedBy; };
    RailButton(QAction *primary,const QList<Variant> &alternatives,QWidget *parent)
        : ViewportTool(parent,Face::Rail) {
        setDefaultAction(primary);
        setObjectName("quick-"+primary->objectName());
        setAccessibleName(primary->text());
        setToolButtonStyle(Qt::ToolButtonIconOnly);
        setFixedSize(30,28);
        setIconSize({20,20});
        QMenu *choices=nullptr;
        if(!alternatives.isEmpty()) {
            choices=new QMenu(this);
            choices->setObjectName("variants-"+primary->objectName());
            choices->addAction(primary);
            setPopupMode(QToolButton::DelayedPopup);
        }
        const auto refresh=[this,primary,choices,alternatives] {
            QStringList names;
            bool redirected=false;
            for(auto [a,overrideAction]:alternatives) {
                if(overrideAction && overrideAction->isEnabled()) {
                    choices->removeAction(a);
                    redirected=true;
                    continue;
                }
                if(!choices->actions().contains(a))choices->addAction(a);
                if(a->isVisible() && a->isEnabled())names.append(a->text().remove('&'));
            }
            // T switches to the brush palette while painting. Move is
            // still the fallback action, but not a second active tool.
            if(selectionMuted!=redirected) {selectionMuted=redirected;update();}
            auto *available=names.isEmpty()?nullptr:choices;
            if(menu()!=available)setMenu(available);
            const auto key=shortcutText(primary->shortcut());
            auto tip=(redirected?primary->text():primary->toolTip())+(key.isEmpty()?QString():"  "+key);
            const auto more=names.isEmpty()?QString():shortcutText(QKeySequence("Alt+Down"))+"   "+names.join(" / ");
            setAccessibleDescription(more);
            setToolTip(more.isEmpty()?tip:tip+"\n"+more);
        };
        connect(primary,&QAction::changed,this,refresh);
        for(auto [a,overrideAction]:alternatives) {
            connect(a,&QAction::changed,this,refresh);
            if(overrideAction)connect(overrideAction,&QAction::changed,this,refresh);
        }
        refresh();
    }
protected:
    void mousePressEvent(QMouseEvent *event) override {
        const auto at=event->position();
        if(menu() && (event->button()==Qt::RightButton ||
               (event->button()==Qt::LeftButton && at.x()>=width()-10 && at.y()>=height()-10))) {
            popup();event->accept();return;
        }
        QToolButton::mousePressEvent(event);
    }
    void keyPressEvent(QKeyEvent *event) override {
        if(menu() && (event->key()==Qt::Key_Right || event->key()==Qt::Key_Menu ||
              (event->key()==Qt::Key_Down && event->modifiers()==Qt::AltModifier) ||
              (event->key()==Qt::Key_F10 && event->modifiers()==Qt::ShiftModifier))) {
            popup();event->accept();return;
        }
        if(event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) {
            click();event->accept();return;
        }
        QToolButton::keyPressEvent(event);
    }
private:
    void popup() {
        menu()->popup(mapToGlobal(QPoint(width()+3,0)));
        menu()->setActiveAction(defaultAction());
    }
};
// Preserve the native selector (including its keyboard, accessible value
// and popup) when space runs out. Both presentations edit the same action.
class WorkspaceTabs final : public QTabBar {
public:
    using QTabBar::QTabBar;
protected:
    QSize tabSizeHint(int i) const override {
        return {tabText(i).isEmpty()?28:fontMetrics().horizontalAdvance(tabText(i))+18,
                qMax(25,fontMetrics().height()+9)};
    }
    QSize minimumTabSizeHint(int i) const override {return tabSizeHint(i);}
};

// Selector menus and their keyboard behaviour remain native, even in
// icon width. The closed face may be condensed; the popup never is.
class HeaderChoice : public QComboBox {
    QStringList symbols;
    bool condensed=false;
public:
    HeaderChoice(QWidget *parent,QStringList icons):QComboBox(parent),symbols(std::move(icons)) {
        connect(this,&QComboBox::currentTextChanged,this,[this]{setToolTip(accessibleName()+": "+currentText());});
    }
    static constexpr int iconWidth=33;
    int normalWidth() const {return QComboBox::sizeHint().width();}
    void compact(bool small) {
        if(condensed==small)return;
        condensed=small;
        setToolTip(accessibleName()+": "+currentText());
        if(small)view()->setMinimumWidth(normalWidth()+12);
        updateGeometry();update();
    }
    QSize sizeHint() const override {
        auto size=QComboBox::sizeHint();
        if(condensed)size.setWidth(iconWidth);
        return size;
    }
    QSize minimumSizeHint() const override {return {iconWidth,QComboBox::sizeHint().height()};}
protected:
    void paintEvent(QPaintEvent *e) override {
        if(!condensed){QComboBox::paintEvent(e);return;}
        QStylePainter p(this);QStyleOptionComboBox o;initStyleOption(&o);
        p.drawComplexControl(QStyle::CC_ComboBox,o);
        outlineIcon(symbols.value(currentIndex())).paint(&p,2,(height()-16)/2,16,16);
    }
};

class PlacementSelector final : public HeaderChoice {
    QToolButton *parts[2]{};
    bool expanded=false,keyboardFocus=false;
    void showKeyboardFocus(bool visible) {
        if(keyboardFocus!=visible){keyboardFocus=visible;update();}
    }
public:
    PlacementSelector(QWidget *parent,QAction *placement,const QString &free,const QString &planner)
        :HeaderChoice(parent,{"arrows-move","sofa"}) {
        addItems({free,planner});
        installEventFilter(this);
        view()->installEventFilter(this);
        view()->viewport()->installEventFilter(this);
        auto *group=new QButtonGroup(this);
        for(int i=0;i<2;++i) {
            auto *b=parts[i]=new QToolButton(this);
            b->setObjectName(i?"choose-planner":"choose-free");
            b->setText(itemText(i));b->setAccessibleName(b->text());
            b->setIcon(outlineIcon(i?"sofa":"arrows-move"));
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            b->setIconSize({16,16});b->setCheckable(true);b->hide();
            b->setFocusPolicy(Qt::NoFocus); // One tab stop, native up/down selection.
            group->addButton(b,i);
            b->installEventFilter(this);
            connect(b,&QToolButton::clicked,placement,[placement,i]{placement->setChecked(i==1);});
        }
        connect(this,&QComboBox::currentIndexChanged,this,[this](int i){
            if(i==0||i==1)parts[i]->setChecked(true);
        });
        parts[currentIndex()]->setChecked(true);
    }
    int compactWidth() const {return QComboBox::sizeHint().width();}
    int wideWidth() const {return parts[0]->sizeHint().width()+parts[1]->sizeHint().width()+6;}
    void arrange(int available) {
        const bool wide=available>=wideWidth();
        compact(available<compactWidth());
        if(wide==expanded)return;
        expanded=wide;
        for(auto *b:parts)b->setVisible(wide);
        updateGeometry();update();
    }
    QSize sizeHint() const override {
        if(!expanded)return HeaderChoice::sizeHint();
        return {wideWidth(),
                qMax(parts[0]->sizeHint().height(),parts[1]->sizeHint().height())+2};
    }
    QSize minimumSizeHint() const override {return HeaderChoice::minimumSizeHint();}
protected:
    // Closing a compact popup restores focus even when it was opened by
    // mouse. Keep the input cue across resizing, not just the Qt focus bit.
    bool eventFilter(QObject *target,QEvent *e) override {
        if(target==this && e->type()==QEvent::FocusIn) {
            const auto reason=static_cast<QFocusEvent *>(e)->reason();
            if(reason!=Qt::PopupFocusReason && reason!=Qt::ActiveWindowFocusReason)
                showKeyboardFocus(reason==Qt::TabFocusReason || reason==Qt::BacktabFocusReason ||
                                  reason==Qt::ShortcutFocusReason);
        } else if(e->type()==QEvent::MouseButtonPress)showKeyboardFocus(false);
        else if(e->type()==QEvent::KeyPress) {
            // Esc cancels the popup and preserves its entry method. The
            // user can also open it with one device and choose with another.
            const auto key=static_cast<QKeyEvent *>(e)->key();
            if(key==Qt::Key_Return || key==Qt::Key_Enter || (target==this && key!=Qt::Key_Escape))
                showKeyboardFocus(true);
        }
        return HeaderChoice::eventFilter(target,e);
    }
    void initStyleOption(QStyleOptionComboBox *option) const override {
        HeaderChoice::initStyleOption(option);
        if(!keyboardFocus)option->state&=~QStyle::State_HasFocus;
    }
    void resizeEvent(QResizeEvent *e) override {
        QComboBox::resizeEvent(e);
        const int split=parts[0]->sizeHint().width()+3;
        parts[0]->setGeometry(1,1,split-1,height()-2);
        parts[1]->setGeometry(split,1,qMax(0,width()-split-1),height()-2);
    }
    void paintEvent(QPaintEvent *e) override {
        if(!expanded){HeaderChoice::paintEvent(e);return;}
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(palette().base());p.setPen(keyboardFocus && hasFocus()?palette().text().color():palette().base().color());
        p.drawRoundedRect(rect().adjusted(0,0,-1,-1),3,3);
    }
};

// One quiet, contextual status line instead of repeating every binding.
// Keep a plain accessible label; transient notices still take priority in QStatusBar.
class GestureLine final : public QLabel {
    using Hint=QPair<QString,QString>;
    QList<Hint> all;
    QPointer<QToolButton> hovered,focused;
public:
    explicit GestureLine(QWidget *parent):QLabel(parent) {
        setObjectName("gesture-help");
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    }
    void showHints(const QList<Hint> &hints) {
        if(all==hints)return;
        all=hints;
        QStringList descriptions;
        for(const auto &h:all)descriptions<<h.first+"  "+h.second;
        setText(descriptions.mid(0,2).join("      "));
        setToolTip(descriptions.join("\n"));
        setAccessibleName(descriptions.join(", "));
        update();
    }
    QSize sizeHint() const override {return {1,fontMetrics().height()+8};}
    QSize minimumSizeHint() const override {return sizeHint();}
protected:
    bool eventFilter(QObject *watched,QEvent *event) override {
        auto *b=qobject_cast<QToolButton *>(watched);
        if(!b)return false;
        switch(event->type()) {
        case QEvent::Enter: hovered=b;break;
        case QEvent::Leave: if(hovered==b)hovered=nullptr;break;
        case QEvent::FocusIn: focused=b;break;
        case QEvent::FocusOut: if(focused==b)focused=nullptr;break;
        case QEvent::Hide:
            if(hovered==b)hovered=nullptr;
            if(focused==b)focused=nullptr;
            break;
        default:return false;
        }
        update();return false;
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        auto hints=all;
        const auto *control=hovered?hovered.data():focused.data();
        if(control && control->isEnabled() && control->defaultAction()) {
            const auto *a=control->defaultAction();
            auto title=a->text().remove('&');
            const auto tip=a->toolTip().section(". ",0,0);
            if(!tip.isEmpty() && !tip.startsWith(title) && tip.size()<72 &&
               a->objectName()!="tool-move-object")title+="   "+tip;
            const bool activeCamera=a->isChecked() &&
                (a->objectName()=="tool-orbit-camera" || a->objectName()=="tool-pan-camera");
            if(!activeCamera)hints={{kriv::shortcutText(a->shortcut()),title}};
        }
        const auto fm=fontMetrics();
        const int h=fm.height()+2,top=(height()-h)/2;
        int x=9,count=0;
        for(const auto &hint:hints) {
            const int key=hint.first.isEmpty()?0:fm.horizontalAdvance(hint.first)+10;
            const int space=width()-x-key-12;
            if(count==2 || space<32 || (count && fm.horizontalAdvance(hint.second)>space))break;
            if(key) {
                p.setPen(Qt::NoPen);p.setBrush(palette().button());
                p.drawRoundedRect(QRectF(x,top,key,h),3,3);
                p.setPen(palette().buttonText().color());
                p.drawText(QRect(x,top,key,h),Qt::AlignCenter,hint.first);
                x+=key+6;
            }
            p.setPen(palette().windowText().color());
            p.drawText(QRect(x,top,space,h),Qt::AlignLeft|Qt::AlignVCenter,
                       fm.elidedText(hint.second,Qt::ElideRight,space));
            x+=fm.horizontalAdvance(hint.second)+20;
            ++count;
        }
    }
};

QToolButton *actionButton(QAction *action,QWidget *parent,bool label=false) {
    auto *b=new QToolButton(parent);b->setDefaultAction(action);
    b->setToolButtonStyle(label?Qt::ToolButtonTextBesideIcon:Qt::ToolButtonIconOnly);
    b->setIconSize({16,16});b->setAutoRaise(true);b->setFocusPolicy(Qt::StrongFocus);
    return b;
}
QToolButton *popupButton(const QString &title,QMenu *menu,QWidget *parent) {
    auto *b=new QToolButton(parent);b->setText(title);b->setMenu(menu);
    b->setAccessibleName(title);
    b->setToolButtonStyle(Qt::ToolButtonTextOnly);
    b->setPopupMode(QToolButton::InstantPopup);b->setFocusPolicy(Qt::StrongFocus);return b;
}
}
void Window::buildWorkspaceShell() {
    static const char *extraLabels[]={QT_TRANSLATE_NOOP("Workspace","&Motion"),QT_TRANSLATE_NOOP("Workspace","&Paint"),QT_TRANSLATE_NOOP("Workspace","Paint wall side"),QT_TRANSLATE_NOOP("Workspace","Wall palette…"),QT_TRANSLATE_NOOP("Workspace","Construction axes and levels…"),QT_TRANSLATE_NOOP("Workspace","Construction axes"),QT_TRANSLATE_NOOP("Workspace","Render image…"),QT_TRANSLATE_NOOP("Workspace","Remove a furniture library…"),QT_TRANSLATE_NOOP("Workspace","Exact drafting"),QT_TRANSLATE_NOOP("Workspace","Circle from centre and radius"),QT_TRANSLATE_NOOP("Workspace","Arc from centre and endpoints"),QT_TRANSLATE_NOOP("Workspace","Cubic spline from four control points"),QT_TRANSLATE_NOOP("Workspace","Aligned dimension from two points and an offset"),QT_TRANSLATE_NOOP("Workspace","Edit exact parameters…")};
    for(auto *a:findChildren<QAction *>())for(const auto *source:extraLabels)if(a->text()==QString::fromUtf8(source)){a->setText(QCoreApplication::translate("Workspace",source));break;}
    // All actions remain shared with their existing menus and controllers.
    static const QPair<const char *,const char *> symbols[]={
        {"file-new","file-plus"},
        {"file-open","folder-open"},
        {"file-save","device-floppy"},
        {"file-save-as","file-pencil"},
        {"open-furniture-library","folders"},
        {"forget-furniture-library","trash"},
        {"final-render","camera"},
        {"edit-undo","arrow-back-up"},
        {"edit-redo","arrow-forward-up"},
        {"interface-preferences-action","settings"},
        {"exact-transform","transform"},
        {"edit-wall-layers","stack-2"},
        {"edit-datums","axis-x"},
        {"show-datums","axis-x"},
        {"insert-door","door-enter"},
        {"assign-measurement","ruler-measure"},
        {"check-door-sweep","door-exit"},
        {"check-passage","walk"},
        {"save-camera-view","camera-plus"},
        {"recall-camera-view","camera"},
        {"remove-camera-view","camera-off"},
        {"interior-lighting","bulb"},
        {"frame-selection","focus-2"},
        {"place-camera","camera"},
        {"eye-level","eye"},
        {"view-plan","layout-dashboard"},
        {"open-light-graph","bulb"},
        {"open-material-graph","palette"},
        {"open-geometry-graph","hierarchy-2"},
        {"draw-cadcraft-circle","circle"},
        {"draw-cadcraft-arc","circle-dotted"},
        {"draw-cadcraft-spline","vector-spline"},
        {"draw-cadcraft-dimension","dimensions"},
        {"edit-cadcraft-entity","pencil"},
        {"new-empty-model","file-3d"},
        {"import-step","file-import"},
        {"export-step","file-export"},
        {"edit-sketch-constraints","adjustments-horizontal"},
        {"place-cad-in-room","box-align-bottom"},
        {"open-example","layout-grid"},
        {"toggle-viewport-tools","layout-sidebar"}
    };
    for(const auto &[id,name]:symbols)if(auto *action=findChild<QAction *>(id))action->setIcon(outlineIcon(name));
    const auto top=m_toolbar->actions();
    QAction *open=nullptr,*save=nullptr;
    for(auto *menu:menuBar()->actions())if(menu->menu())for(auto *a:menu->menu()->actions()) {
        if(a->shortcut()==QKeySequence::Open)open=a;
        if(a->shortcut()==QKeySequence::Save)save=a;
    }
    for(auto *a:top) {
        // A shortcut on a hidden dock alone is inactive in Qt. Keep the
        // original canvas commands available even with both sidebars closed.
        if(!a->shortcuts().isEmpty())addAction(a);
        m_toolbar->removeAction(a);
    }
    // The native menu bar retains mnemonic handling, platform menus and
    // shortcut ownership. Keep the global workspaces on that same row.
    auto *mark=new QLabel("kriv",menuBar());mark->setObjectName("wordmark");
    mark->setAccessibleName("kriv");
    mark->setAlignment(Qt::AlignCenter);mark->setContentsMargins(6,0,0,0);
    menuBar()->setCornerWidget(mark,Qt::TopLeftCorner);
    auto compactCommand=[this](const char *id) {
        if(auto *a=findChild<QAction *>(id))m_toolbar->addWidget(actionButton(a,m_toolbar));
    };

    m_workspaces=new WorkspaceTabs(m_toolbar);m_workspaces->setObjectName("workspace-tabs");
    // One stable menu baseline; compact workspace tabs keep their shortcuts and names.
    m_workspaces->setFont(menuBar()->font());
    m_workspaces->setExpanding(false);m_workspaces->setDrawBase(false);
    m_workspaces->addTab(tr("Planning"));m_workspaces->addTab(tr("Modeling"));m_workspaces->addTab(tr("Materials"));
    m_workspaces->setUsesScrollButtons(false);
    for(int i=0;i<m_workspaces->count();++i){
        const auto name=m_workspaces->tabText(i);
        m_workspaces->setTabToolTip(i,name);
        m_workspaces->setAccessibleTabName(i,name);
    }
    m_toolbar->addWidget(m_workspaces);
    auto *space=new QWidget(m_toolbar);space->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Preferred);m_toolbar->addWidget(space);
    compactCommand("new-project");
    if(open)m_toolbar->addWidget(actionButton(open,m_toolbar));
    if(save)m_toolbar->addWidget(actionButton(save,m_toolbar));
    compactCommand("edit-undo");
    compactCommand("edit-redo");
    m_toolbar->addSeparator();
    // The panel switches stay reachable when their docks are hidden.
    for(auto *dock:{m_library,m_outliner,m_properties}) {
        auto *toggle=dock->toggleViewAction();
        toggle->setObjectName("toggle-"+dock->objectName());
        auto *switcher=actionButton(toggle,m_toolbar);
        switcher->setObjectName("switch-"+dock->objectName());
        switcher->setAccessibleName(dock->windowTitle());
        const auto panelTip=[switcher,dock,toggle]{
            switcher->setToolTip((dock->windowTitle()+"  "+kriv::shortcutText(toggle->shortcut())).trimmed());
        };
        connect(toggle,&QAction::changed,switcher,panelTip);panelTip();
        m_toolbar->addWidget(switcher);
    }
    m_toolbar->addSeparator();
    if(auto *render=findChild<QAction *>("final-render"))m_toolbar->addAction(render);
    m_toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    for(auto *b:m_toolbar->findChildren<QToolButton *>(QString{},Qt::FindDirectChildrenOnly))
        if(b->defaultAction() && b->defaultAction()->objectName()!="final-render")b->setFixedSize(21,22);
    if(!menuBar()->isNativeMenuBar()){
        const int row=qMax(31,menuBar()->fontMetrics().height()+15);
        // The corner toolbar must end before the shared editor gutter,
        // not cover its right half. Keep the controls at their native size.
        menuBar()->setFixedHeight(row+editor::divider);m_toolbar->setFixedHeight(row);
        menuBar()->setCornerWidget(m_toolbar,Qt::TopRightCorner);
        m_toolbar->show();
    }
    connect(m_workspaces,&QTabBar::currentChanged,this,[this](int i) {
        if(i!=2)if(auto *paint=findChild<QAction *>("paint-wall-side"))paint->setChecked(false);
        setViewMode(i==0?ViewMode::Plan:i==1?ViewMode::Solid:ViewMode::MaterialPreview);
    });

    // Blender's editor header lives with the editor rather than floating on the image.
    auto *canvas=new QWidget(this);canvas->setObjectName("workspace-canvas");
    canvas->setAutoFillBackground(true);
    auto *layout=new QVBoxLayout(canvas);layout->setContentsMargins(0,0,0,0);layout->setSpacing(0);
    m_editorHeaderGroup=new QWidget(canvas);m_editorHeaderGroup->setObjectName("editor-header-group");
    m_editorHeaderGroup->setAttribute(Qt::WA_StyledBackground);
    // Two ordinary layouts, not QToolBars: no Qt extension button can
    // displace a command or move it into an overflow menu while resizing.
    auto *headerLayout=new QHBoxLayout(m_editorHeaderGroup);
    headerLayout->setContentsMargins(5,0,0,0);headerLayout->setSpacing(4);
    m_editorHeaderGroup->setFixedHeight(qMax(30,fontMetrics().height()+12));
    auto headerPart=[this](const char *name){
        auto *row=new QFrame(m_editorHeaderGroup);row->setObjectName(name);row->setProperty("editorRow",true);
        auto *items=new QHBoxLayout(row);items->setContentsMargins(0,0,0,0);items->setSpacing(2);
        return row;
    };
    m_editorHeader=headerPart("editor-header");
    // Match the other end of this row. A styled QToolButton can squeeze
    // a 16×16 glyph into a 12×18 content box on a narrow display.
    auto addIcon=[this](QAction *action){
        auto *button=new ViewportTool(m_editorHeader);
        button->setDefaultAction(action);button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize({16,16});button->setFixedSize(20,20);
        m_editorHeader->layout()->addWidget(button);
        return button;
    };
    addIcon(findChild<QAction *>("toggle-viewport-tools"));
    addIcon(findChild<QAction *>("focus-canvas"))->setObjectName("focus-toggle");
    m_editorMode=new HeaderChoice(m_editorHeader,{"layout-dashboard","cube"});m_editorMode->setObjectName("editor-kind");
    m_editorMode->addItem(tr("Plan"));m_editorMode->addItem(tr("3D View"));
    m_editorMode->setAccessibleName(tr("Editor"));m_editorHeader->layout()->addWidget(m_editorMode);
    connect(m_editorMode,&QComboBox::activated,this,[this](int i){setViewMode(i==0?ViewMode::Plan:m_last3D);});
    if(auto *fit=findChild<QAction *>("frame-room"))addIcon(fit);
    auto *nav=new QMenu(m_editorHeader);nav->setObjectName("view-commands");
    if(auto *a=findChild<QAction *>("toggle-viewport-tools"))nav->addAction(a);
    for(auto *dock:{m_library,m_outliner,m_properties})nav->addAction(dock->toggleViewAction());
    if(auto *a=findChild<QAction *>("focus-canvas"))nav->addAction(a);
    nav->addSeparator();
    for(const auto *id:{"swap-plan-3d","placement-policy","swap-rendered"})if(auto *a=findChild<QAction *>(id))nav->addAction(a);
    nav->addSeparator();
    if(auto *a=findChild<QAction *>("frame-room"))nav->addAction(a);
    if(auto *a=findChild<QAction *>("frame-selection"))nav->addAction(a);
    auto *navigate=nav->addMenu(outlineIcon("hand-stop"),tr("Navigation"));
    for(auto *id:{"tool-orbit-camera","tool-pan-camera","tool-move-object","tool-turn-object"})if(auto *a=findChild<QAction *>(id))navigate->addAction(a);
    nav->addSeparator();
    if(auto *a=findChild<QAction *>("restore-perspective"))nav->addAction(a);
    auto *focus=findChild<QMenu *>("focus-room");
    nav->addMenu(focus);
    if(auto *a=findChild<QAction *>("place-camera"))nav->addAction(a);
    if(auto *a=findChild<QAction *>("eye-level"))nav->addAction(a);
    nav->addSeparator();
    for(auto *id:{"save-camera-view","fly-camera","recall-camera-view","remove-camera-view"})
        if(auto *a=findChild<QAction *>(id))nav->addAction(a);
    auto *viewMenu=popupButton(tr("View"),nav,m_editorHeader);
    viewMenu->setObjectName("view-menu-button");
    viewMenu->setIcon(outlineIcon("camera"));viewMenu->setToolTip(viewMenu->text());
    m_editorHeader->layout()->addWidget(viewMenu);
    auto *overlay=new QMenu(m_editorHeader);overlay->setObjectName("overlay-options");
    for(const auto *id:{"show-grid","show-datums","section-plane","toggle-section-handles"})if(auto *a=findChild<QAction *>(id))overlay->addAction(a);
    auto *overlays=popupButton(tr("Overlays"),overlay,m_editorHeader);
    overlays->setObjectName("overlay-menu-button");overlays->setIcon(outlineIcon("stack-2"));
    overlays->setToolTip(overlays->text());
    m_editorHeader->layout()->addWidget(overlays);
    auto *placement=findChild<QAction *>("placement-policy");
    m_policyHeader=headerPart("editor-policies");
    auto *policy=new PlacementSelector(m_policyHeader,placement,tr("Free"),tr("Planner"));
    policy->setObjectName("placement-mode");
    policy->setAccessibleName(tr("Placement"));
    policy->setToolTip(placement->toolTip());

    policy->setCurrentIndex(placement->isChecked()?1:0);
    connect(policy,&QComboBox::activated,placement,[placement](int index) {
        placement->setChecked(index==1);
    });
    connect(placement,&QAction::toggled,policy,[policy](bool enabled) {
        policy->setCurrentIndex(enabled?1:0);
    });
    m_policyHeader->layout()->addWidget(policy);
    // Density is a library choice. Changing placement or switching Plan/3D
    // must never reflow the shelf, including during a drop.
    if(auto *tiles=m_library->findChild<QToolButton *>("catalog-tiles")) {
        const auto restore=[tiles] {
            const auto layout=userPreference("catalog/defaultDensity").toString();
            const QSettings settings;
            // Migrate the old split preference on first explicit click. Free
            // was also used in Plan, so prefer it if both keys are present.
            const auto previous=settings.value("catalog/tilesFree",settings.value("catalog/tilesPlanner",false));
            const bool last=settings.value("catalog/tiles",previous).toBool();
            tiles->setChecked(layout=="grid" || (layout!="list" && last));
        };
        connect(tiles,&QToolButton::clicked,tiles,[](bool grid){
            QSettings().setValue("catalog/tiles",grid);
        });
        connect(this,&Window::startupDefaultsRequested,tiles,restore);
        restore();
    }
    // Move the intact fold in its own layout, preserving its expansion,
    // numeric editors, precision and signal connections.
    if (auto *fields=m_properties->findChild<QWidget *>("position-controls")) {
        auto *fold=fields->parentWidget();
        auto *stack=qobject_cast<QVBoxLayout *>(fold->parentWidget()->layout());
        if (stack && stack->indexOf(m_materialPane)>=0 && stack->indexOf(fold)>=0) {
            const auto prioritize=[stack,fold,material=m_materialPane](bool planner){
                stack->removeWidget(fold);
                stack->insertWidget(stack->indexOf(material)+(planner?1:0),fold);
            };
            connect(placement,&QAction::toggled,fold,prioritize);
            prioritize(placement->isChecked());
        }
    }
    for(auto *choice:policy->findChildren<QToolButton *>()) {
        connect(choice,&QToolButton::clicked,this,[this]{
            if(m_mode==ViewMode::Plan)m_plan->setFocus();else m_viewport->setFocus();
        });
    }
    auto *wallDivider=new QFrame(m_policyHeader);wallDivider->setObjectName("wall-divider");
    wallDivider->setFixedSize(1,14);m_policyHeader->layout()->addWidget(wallDivider);
    auto *walls=new HeaderChoice(m_policyHeader,{"eye","wall","cut"});walls->setObjectName("wall-visibility");
    walls->addItems({tr("By angle"),tr("All walls"),tr("Section")});
    walls->setAccessibleName(tr("Wall visibility"));
    walls->setToolTip(tr("Wall visibility (editor only)"));
    m_policyHeader->layout()->addWidget(walls);
    connect(walls,&QComboBox::activated,this,[this](int i){m_viewport->setWallMode(Viewport::WallMode(i));});
    auto *bar=new CanvasStrip(m_viewport);bar->setObjectName("wall-view-controls");
    auto *barLayout=new QHBoxLayout(bar);barLayout->setContentsMargins(3,3,3,3);barLayout->setSpacing(2);
    // Rebuild on open, not while handling a trigger: focusRoom emits
    // wallViewChanged synchronously, even for an unchanged wall policy.
    connect(focus,&QMenu::aboutToShow,focus,[this,focus]{
        focus->clear();
        auto names=m_viewport->focusRooms();names.prepend(tr("All rooms"));
        for(int i=0;i<names.size();++i) {
            auto *choice=focus->addAction(QString(names.at(i)).replace("&","&&"));
            choice->setCheckable(true);choice->setChecked(i==m_viewport->focusIndex()+1);
            connect(choice,&QAction::triggered,this,[this,i]{
                if(m_mode==ViewMode::Plan)setViewMode(m_last3D);
                m_viewport->focusRoom(i-1);m_viewport->setFocus();
            });
        }
    });
    auto *axis=new QComboBox(bar);axis->setObjectName("cut-axis");axis->addItems({"X","Z","Y"});barLayout->addWidget(axis);
    connect(axis,&QComboBox::activated,m_viewport,&Viewport::resetSection);
    auto *values=new QToolButton(bar);values->setText(tr("Exact"));values->setObjectName("cut-values");
    values->setPopupMode(QToolButton::InstantPopup);
    auto *popup=new QMenu(values);values->setMenu(popup);barLayout->addWidget(values);
    auto *fields=new QWidget(popup);auto *form=new QFormLayout(fields);
    auto precise=[&](const char *id,const QString &label,double limit,const QString &unit) {
        auto *input=new QDoubleSpinBox(fields);input->setObjectName(id);input->setSuffix(unit);
        input->setRange(-limit,limit);input->setDecimals(2);input->setKeyboardTracking(false);
        form->addRow(label,input);return input;
    };
    auto *yaw=precise("section-yaw",tr("Rotation"),180,"°"),*tilt=precise("section-tilt",tr("Tilt"),90,"°");
    auto *distance=precise("section-offset",tr("Offset"),1000,displayUnitSuffix());
    auto syncDistance=[distance,this]{
        // Keep 0.01 mm resolution even when project labels use whole metres.
        // Changing display units must never move a pinned section.
        const QSignalBlocker blocked(distance);
        const auto scale=displayUnitScale();
        distance->setDecimals(std::max(displayPrecision(),scale>1?2:5));
        distance->setRange(-1000*scale,1000*scale);
        distance->setSuffix(displayUnitSuffix());
        distance->setSingleStep(.001*scale);
        distance->setValue(m_viewport->sectionOffset()*scale);
    };
    connect(&UiPreferences::instance(),&UiPreferences::changed,distance,syncDistance);
    auto *inputs=new QWidgetAction(popup);inputs->setDefaultWidget(fields);popup->addAction(inputs);
    connect(yaw,&QDoubleSpinBox::valueChanged,this,[this](double a){m_viewport->rotateSection(a,m_viewport->sectionTilt());});
    connect(tilt,&QDoubleSpinBox::valueChanged,this,[this](double a){m_viewport->rotateSection(m_viewport->sectionYaw(),a);});
    connect(distance,&QDoubleSpinBox::valueChanged,this,[this](double d){m_viewport->shiftSection(d/displayUnitScale());});
    auto *flip=new QToolButton(bar);flip->setText(tr("Flip"));flip->setObjectName("cut-flip");barLayout->addWidget(flip);
    flip->setCheckable(true);connect(flip,&QToolButton::clicked,m_viewport,&Viewport::flipSection);
    auto *reset=new QToolButton(bar);reset->setText(tr("Reset"));reset->setObjectName("cut-reset");barLayout->addWidget(reset);
    connect(reset,&QToolButton::clicked,this,[this]{m_viewport->resetSection(m_viewport->sectionAxis());});
    auto *handles=new QToolButton(bar);handles->setObjectName("section-handles");
    handles->setText(tr("Handles"));handles->setCheckable(true);
    handles->setToolTip(tr("Show or hide handles while keeping the cut active"));
    barLayout->addWidget(handles);
    connect(handles,&QToolButton::clicked,m_viewport,&Viewport::showSectionHandles);
    auto *exitCut=new QToolButton(bar);
    exitCut->setObjectName("exit-section");exitCut->setToolTip(tr("Exit section"));
    exitCut->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));barLayout->addWidget(exitCut);
    connect(exitCut,&QToolButton::clicked,this,&Window::editSection);
    auto syncWallControls=[=,this]{
        walls->setCurrentIndex(m_viewport->wallMode());
        const bool cut=m_viewport->wallMode()==Viewport::Section;
        exitCut->setVisible(cut);
        if(auto *entry=findChild<QAction *>("section-plane"))entry->setChecked(cut);
        const auto rooms=m_viewport->focusRooms();
        focus->menuAction()->setVisible(!rooms.isEmpty());
        const int target=m_viewport->focusIndex();
        const bool focused=m_viewport->wallMode()==Viewport::ByAngle && target>=0 && target<rooms.size();
        walls->setToolTip(focused?tr("Focus on room")+": "+rooms.at(target):tr("Wall visibility (editor only)"));
        focus->setTitle(focused?tr("Focus on room")+": "+QString(rooms.at(target)).left(24).replace("&","&&"):tr("Focus on room"));
        const QSignalBlocker by(yaw),bt(tilt);
        yaw->setValue(m_viewport->sectionYaw());tilt->setValue(m_viewport->sectionTilt());syncDistance();
        const bool editing=cut && m_viewport->sectionHandlesVisible();
        handles->setVisible(cut);handles->setChecked(editing);
        handles->setText(editing?tr("Handles"):tr("Edit cut"));
        if(auto *a=findChild<QAction *>("toggle-section-handles")){
            a->setChecked(cut && m_viewport->sectionHandlesVisible());
            a->setEnabled(cut && m_mode!=ViewMode::Plan);
        }
        flip->setChecked(m_viewport->sectionReversed());values->setVisible(editing);
        axis->setPlaceholderText(tr("Axis"));
        const auto a=m_viewport->sectionAxis();
        axis->setCurrentIndex(yaw->value()==(a==1?90:0) && tilt->value()==(a==2?90:0)?a:-1);
        axis->setVisible(editing);flip->setVisible(editing);reset->setVisible(editing);
        bar->setVisible(cut);
        bar->layout()->activate();bar->adjustSize();bar->move(51,6);bar->raise();
    };
    connect(m_viewport,&Viewport::wallViewChanged,this,syncWallControls);
    syncWallControls();
    m_shadingControls->setParent(m_editorHeaderGroup);
    auto *shadingRow=static_cast<QHBoxLayout *>(m_shadingControls->layout());
    // Keep the shading group flush to the viewport. Its buttons own the inset.
    shadingRow->setContentsMargins(0,2,5,2);
    shadingRow->setSpacing(0);
    shadingRow->insertSpacing(1,4); // The grid toggles independently of shading.
    for(auto *b:m_shadingControls->findChildren<QToolButton *>()) {
        if(auto *action=b->defaultAction()) {
            b->setToolButtonStyle(Qt::ToolButtonIconOnly);
            b->setIconSize({16,16});b->setFixedSize(20,20);
            b->setObjectName("mode-"+action->objectName());
            const auto hint=[b,action]{
                const auto key=kriv::shortcutText(action->shortcut());
                b->setToolTip(action->toolTip()+(key.isEmpty()?QString():QStringLiteral("  (")+key+")"));
                b->setAccessibleName(action->text());
            };
            connect(action,&QAction::changed,b,hint);hint();
        }
        b->setMinimumHeight(20);b->setFocusPolicy(Qt::StrongFocus);
    }
    headerLayout->addWidget(m_editorHeader);
    headerLayout->addWidget(m_policyHeader);
    headerLayout->addStretch();
    headerLayout->addWidget(m_shadingControls);
    if(auto *options=m_shadingControls->findChild<QToolButton *>("viewport-shading-settings")) {
        auto *menu=options->menu();menu->addSeparator();
        if(auto *a=findChild<QAction *>("interior-lighting"))menu->addAction(a);
        if(auto *a=findChild<QAction *>("window-light"))menu->addAction(a);
        auto *panel=new QWidget(menu);auto *form=new QVBoxLayout(panel);form->setContentsMargins(10,8,10,8);
        auto *title=new QLabel(tr("Scene lighting"),panel);title->setProperty("sectionHeading",true);form->addWidget(title);
        auto *preset=new QComboBox(panel);preset->setObjectName("shading-lighting");preset->addItems({tr("Daylight"),tr("Overcast"),tr("Evening")});
        preset->setAccessibleName(tr("Scene lighting"));form->addWidget(preset);
        preset->setToolTip(m_lighting->toolTip());
        connect(preset,&QComboBox::activated,&m_document,&Document::setLighting);
        connect(preset,&QComboBox::activated,this,&Window::previewSceneLighting);
        connect(menu,&QMenu::aboutToShow,this,[this,preset]{const QSignalBlocker guard(preset);preset->setCurrentIndex(m_lighting->currentIndex());});
        auto *embedded=new QWidgetAction(menu);embedded->setDefaultWidget(panel);menu->addAction(embedded);
    }
    layout->addWidget(m_editorHeaderGroup);
    takeCentralWidget();
    // The upper chevron belongs to shading. The lower corner opens
    // existing spatial view commands without duplicating tool state.
    auto *viewOptions=new QMenu(m_viewport);
    for(const char *id:{"toggle-viewport-tools","focus-canvas","show-grid"})
        if(auto *a=findChild<QAction *>(id))viewOptions->addAction(a);
    viewOptions->addSeparator();
    for(const char *id:{"section-plane","toggle-section-handles","frame-room","frame-selection"})
        if(auto *a=findChild<QAction *>(id))viewOptions->addAction(a);
    // Environmental commands travel with the viewport, never with the
    // selection. A lamp's own switch remains on the object shelf.
    auto *tray=new ViewportReturn(m_viewport);
    auto *trayRow=new QHBoxLayout(tray);trayRow->setContentsMargins(13,1,8,3);trayRow->setSpacing(0);
    auto *daylight=findChild<QAction *>("window-light");
    auto *windowLight=new ViewportTool(m_shadingControls);
    windowLight->setDefaultAction(daylight);
    windowLight->setToolButtonStyle(Qt::ToolButtonIconOnly);
    windowLight->setIconSize({16,16});
    windowLight->setObjectName("direct-window-light");
    windowLight->setFixedSize(20,20);
    const auto lightTip=[windowLight,daylight]{
        const auto name=daylight->text().remove('&');
        windowLight->setAccessibleName(name);
        windowLight->setToolTip((name+"  "+kriv::shortcutText(daylight->shortcut())).trimmed());
    };
    connect(daylight,&QAction::changed,windowLight,lightTip);lightTip();
    shadingRow->insertWidget(0,windowLight);
    shadingRow->insertSpacing(1,4);
    auto *corner=new ViewportTool(tray,ViewportTool::Face::Options);
    corner->setText(tr("Options"));corner->setAccessibleName(corner->text());
    corner->setMenu(viewOptions);corner->setPopupMode(QToolButton::InstantPopup);
    corner->setToolButtonStyle(Qt::ToolButtonTextOnly);
    trayRow->addWidget(corner);
    corner->setObjectName("viewport-options");
    corner->setToolTip(tr("Options"));
    corner->setFixedSize(corner->fontMetrics().horizontalAdvance(corner->text())+23,qMax(20,corner->fontMetrics().height()+3));
    tray->adjustSize();tray->raise();

    auto *editor=new QGridLayout;
    editor->setContentsMargins(0,0,0,0);
    editor->setSpacing(0);
    layout->addLayout(editor,1);
    m_stack->setParent(canvas);
    editor->addWidget(m_stack,0,1);
    editor->setColumnStretch(1,1);
    setCentralWidget(canvas);
    new EditorEdge(canvas);

    // Properties use an editor-local vertical context rail, as in the reference.
    // Paint the surface of the whole dock, not only its current page.
    // Below the last tab the rail must return to this same surface.
    auto *inspector=new QWidget(m_properties);
    inspector->setObjectName("inspector-shell");
    inspector->setAttribute(Qt::WA_StyledBackground);
    auto *inspectorLayout=new QVBoxLayout(inspector);
    // The rail and the property sections start on the same baseline;
    // keep clearance on both exposed sides of the tab run.
    inspectorLayout->setContentsMargins(3,3,0,0);inspectorLayout->setSpacing(0);
    auto *caption=new QFrame(inspector);caption->setObjectName("inspector-context");
    // Item adds two tool buttons. Keep their height when switching to
    // Room or Lighting so the tab strip never moves under the pointer.
    caption->setMinimumHeight(23);
    auto *captionRow=new QHBoxLayout(caption);
    captionRow->setContentsMargins(0,0,0,0);captionRow->setSpacing(2);
    auto *context=new QLabel(caption);context->setObjectName("property-context");
    captionRow->addWidget(context,1);
    for(const auto *id:{"frame-selection","exact-transform"}) {
        auto *b=actionButton(findChild<QAction *>(id),caption);
        b->setObjectName("context-"+QString::fromLatin1(id));
        b->setIconSize({16,16});b->setFixedSize(25,23);captionRow->addWidget(b);
        b->setVisible(m_propertiesTabs->currentIndex()==1);
        connect(m_propertiesTabs,&QTabWidget::currentChanged,b,[b](int i){b->setVisible(i==1);});
    }
    installDockHeader(m_properties,caption);
    const QStringList contexts={tr("Room"),tr("Item"),tr("Lighting")};
    const QList<QIcon> contextIcons={m_drawAction->icon(),findChild<QAction *>("exact-transform")->icon(),outlineIcon("bulb")};
    m_propertiesTabs->setTabPosition(QTabWidget::West);m_propertiesTabs->tabBar()->setExpanding(false);m_propertiesTabs->tabBar()->setDrawBase(false);m_propertiesTabs->setIconSize({18,18});
    for(int i=0;i<contexts.size();++i){m_propertiesTabs->setTabToolTip(i,contexts[i]);m_propertiesTabs->setTabIcon(i,contextIcons[i]);m_propertiesTabs->setTabText(i,QString());}
    context->setText(contexts.value(m_propertiesTabs->currentIndex()));
    connect(m_propertiesTabs,&QTabWidget::currentChanged,context,[context,contexts](int i){context->setText(contexts.value(i));});
    inspectorLayout->addWidget(m_propertiesTabs,1);m_properties->setWidget(inspector);
    // The catalogue can close, float or move without taking the editor tools with it.
    m_library->setWindowTitle(tr("Library"));
    auto *libraryTitle=new DockCaption(m_library->windowTitle(),m_library);
    // The folder opens a library directly in the leading icon slot. The
    // title remains the dock drag handle, including on the narrow shelf.
    installDockHeader(m_library,libraryTitle,m_library->findChild<QToolButton *>("catalog-add-library"));
    // Search and filtering are the Scene header, not a second toolbar.
    auto *sceneHeader=m_outliner->findChild<QLineEdit *>("scene-search")->parentWidget();
    sceneHeader->layout()->setContentsMargins(0,0,0,0);
    sceneHeader->layout()->setSpacing(2);
    installDockHeader(m_outliner,sceneHeader);
    auto *rail=new ToolShelf(canvas);
    rail->setObjectName("viewport-toolbar");
    rail->setFrameShape(QFrame::NoFrame);
    rail->setWidgetResizable(true);
    rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    rail->setFixedWidth(46);
    auto *tools=new QWidget;
    tools->setObjectName("open-tools");
    auto *column=new QVBoxLayout(tools);
    column->setContentsMargins(5,6,0,5);
    column->setSpacing(6);
    struct Tool {const char *id; std::initializer_list<const char *> variants={};};
    auto group=[&](const char *name,std::initializer_list<Tool> commands) {
        auto *box=new QWidget(tools);
        box->setObjectName(name);
        box->setProperty("commandGroup",true);
        box->setAttribute(Qt::WA_StyledBackground);
        auto *row=new QVBoxLayout(box);
        row->setSpacing(0);
        row->setContentsMargins(1,1,1,1);
        for(const auto &tool:commands) {
            auto *a=findChild<QAction *>(tool.id);
            if(!a)continue;
            QList<RailButton::Variant> variants;
            for(auto *id:tool.variants)if(auto *choice=findChild<QAction *>(id)) {
                // T opens the brush palette during painting. Do not advertise
                // it as a transform then, or hide an unrelated, usable Grab.
                auto *redirect=choice->objectName()=="transform-wheel-action"
                    ?findChild<QAction *>("open-wall-palette"):nullptr;
                variants.append(RailButton::Variant{choice,redirect});
            }
            row->addWidget(new RailButton(a,variants,box));
        }
        column->addWidget(box,0,Qt::AlignLeft);
        return row;
    };
    group("plan-commands",{{"tool-select",{"edit-cadcraft-entity"}},{"assign-measurement",{"check-passage"}}});
    group("plan-walls",{{"tool-room"},{"tool-partition"},{"insert-door",{"insert-window","check-door-sweep"}},{"edit-wall-layers"}});
    group("plan-cad",{{"draw-profile"},{"draw-cadcraft-circle"},{"draw-cadcraft-arc"},{"draw-cadcraft-spline"}});
    group("plan-dimensions",{{"draw-cadcraft-dimension"},{"edit-sketch-constraints"}});
    auto *navigation=group("spatial-commands",{{"tool-orbit-camera",{"fly-camera","eye-level"}},{"tool-pan-camera"}});
    // Selecting and dragging in Planner is the ordinary Move action, not a
    // second command with another shortcut or an independent checked state.
    auto *moveAction=findChild<QAction *>("tool-move-object");
    auto *pointer=new RailButton(moveAction,{},navigation->parentWidget());
    pointer->setObjectName("quick-planner-select");
    const auto refreshPointer=[this,pointer,moveAction]{
        const auto name=tr("Select and move");
        const auto key=shortcutText(moveAction->shortcut());
        pointer->setIcon(m_selectAction->icon());
        pointer->setAccessibleName(name);
        pointer->setToolTip(key.isEmpty()?name:name+"   "+key);
    };
    connect(moveAction,&QAction::changed,pointer,refreshPointer);
    refreshPointer();
    navigation->insertWidget(0,pointer);
    group("shared-transform",{{"tool-move-object",{"grab-selection","transform-wheel-action"}},
                              {"tool-turn-object"},{"exact-transform"},{"duplicate-furniture"}});
    group("spatial-framing",{{"frame-selection",{"frame-room","restore-perspective"}},
                              {"section-plane",{"cut-to-selection","toggle-section-handles"}}});
    group("insert-model",{{"browse-furniture-library",{"open-furniture-library","import-step"}}});
    group("solid-commands",{{"extrude-profile"},{"create-hole"},{"place-cad-in-room"}});
    group("graph-commands",{{"open-material-graph"},{"open-geometry-graph"},{"open-light-graph"}});
    group("surface-commands",{{"paint-wall-side"},{"open-wall-palette"},{"open-wall-canvas"}});
    auto *presets=m_viewport->createWallPresets(tools);
    presets->hide();
    presets->layout()->setContentsMargins(2,1,2,1);
    presets->layout()->setSpacing(0);
    presets->setProperty("commandGroup",true);
    presets->setAttribute(Qt::WA_StyledBackground);
    column->addWidget(presets,0,Qt::AlignLeft);
    column->addStretch();
    rail->setWidget(tools);
    rail->setStyleSheet("QScrollArea#viewport-toolbar, QWidget#open-tools { background:transparent; }");
    rail->viewport()->setAutoFillBackground(false);
    tools->setAutoFillBackground(false);
    const auto placeShelf=[rail,editor](int page) {
        if (editor->indexOf(rail)>=0) editor->removeWidget(rail);
        editor->addWidget(rail,0,page==0?0:1,page==0?Qt::Alignment{}:Qt::AlignLeft|Qt::AlignTop);
        rail->raise();
    };
    connect(m_stack,&QStackedWidget::currentChanged,rail,placeShelf);
    placeShelf(m_stack->currentIndex());
    auto *paint=findChild<QAction *>("paint-wall-side");
    connect(paint,&QAction::toggled,presets,&QWidget::setVisible);
    connect(paint,&QAction::toggled,rail,[rail,presets](bool enabled) {
        if(enabled)QTimer::singleShot(0,rail,[rail,presets]{rail->ensureWidgetVisible(presets,0,3);});
    });
    auto *toggle=findChild<QAction *>("toggle-viewport-tools");
    connect(toggle,&QAction::toggled,rail,&QWidget::setVisible);
    // The strip reuses the same actions (including custom shortcuts) as the rail.
    auto *strip=new CanvasStrip(m_viewport);
    strip->setObjectName("planner-actions");
    auto *actions=new QHBoxLayout(strip);actions->setContentsMargins(3,3,3,3);actions->setSpacing(1);
    auto add=[this,strip,actions](const char *id,QString label) {
        auto *action=findChild<QAction *>(id);
        if(!action)return;
        auto *button=actionButton(action,strip,true);
        button->setObjectName("direct-"+QString::fromLatin1(id));
        actions->addWidget(button);
        auto refresh=[button,action,label]{
            const auto name=label.isEmpty()?action->text():label;
            button->setText(name);button->setAccessibleName(name);
            const auto key=kriv::shortcutText(action->shortcut());
            button->setToolTip(action->toolTip()+(key.isEmpty()?QString():"   "+key));
            button->setAccessibleDescription(button->toolTip());
        };
        connect(action,&QAction::changed,button,refresh);refresh();
        connect(button,&QToolButton::clicked,button,[this]{m_viewport->setFocus();});
    };
    add("toggle-library",tr("Library"));
    add("tool-move-object",tr("Move"));add("tool-turn-object",tr("Rotate"));
    add("duplicate-furniture",tr("Duplicate"));
    auto *divider=new QFrame(strip);divider->setObjectName("action-divider");
    divider->setFixedSize(1,18);actions->addWidget(divider,0,Qt::AlignVCenter);
    add("exact-transform",tr("Exact…"));
    auto *lamp=new QAction(outlineIcon("bulb"),tr("Light on"),strip);
    lamp->setCheckable(true);lamp->setObjectName("fixture-switch");
    connect(lamp,&QAction::triggered,this,[this]{
        m_lightSwitch->click();
        syncPlannerActions();
    });
    add("fixture-switch",QString{});

    auto *keys=new GestureLine(this);
    statusBar()->addWidget(keys,1);
    for(auto *b:findChildren<QToolButton *>())
        if(b->defaultAction() && (canvas->isAncestorOf(b) || m_toolbar->isAncestorOf(b)))
            b->installEventFilter(keys);
    // A selected light gets a real switch, distinct from scene lighting.
    // Let the same selection and undo path update both controls.
    // A dock also emits visibilityChanged from QWidget teardown, after
    // Window's document member has gone. End all such callbacks with it.
    const auto refreshStrip=[this]{syncPlannerActions();};
    connect(m_library,&QDockWidget::visibilityChanged,&m_document,refreshStrip);
    connect(toggle,&QAction::toggled,&m_document,refreshStrip);
    connect(placement,&QAction::toggled,&m_document,refreshStrip);
    connect(paint,&QAction::toggled,&m_document,refreshStrip);
    connect(&m_document,&Document::selectionChanged,this,&Window::syncPlannerActions);
    connect(&m_document,&Document::changed,this,&Window::syncPlannerActions);
    // Shortcuts belong to the canvas; plain typing belongs to native editors.
    qApp->installEventFilter(this);
    updateWorkspacePresentation();
}
void Window::syncPlannerActions() {
    auto *bar=m_viewport->findChild<QFrame *>("planner-actions",Qt::FindDirectChildrenOnly);
    if(!bar)return;
    const bool painting=findChild<QAction *>("paint-wall-side")->isChecked();
    const bool turn=userPreference("navigation/turnWheel").toBool();
    const bool selected=!m_document.selectedObject().isEmpty();
    if(auto *a=findChild<QAction *>("cut-to-selection"))a->setEnabled(selected && m_mode!=ViewMode::Plan && !painting);
    if(auto *help=findChild<QLabel *>("gesture-help")) {
        QList<QPair<QString,QString>> hints;
        auto key=[&](const char *id){
            const auto *a=findChild<QAction *>(id);
            if(!a || !a->isEnabled() || a->shortcut().isEmpty())return;
            auto text=kriv::shortcutText(a->shortcut());
            if(a->objectName()=="transform-wheel-action" || a->objectName()=="open-wall-palette")
                text=tr("Hold %1").arg(text);
            hints.append({text,a->text().remove('&').remove("…")});
        };
        if(m_mode==ViewMode::Plan) {
            key("tool-room");key("tool-partition");key("assign-measurement");
        } else if(painting) {
            key("open-wall-palette");key("open-wall-canvas");
        } else if(m_viewport->cameraToolActive()) {
            hints.append({QString(),m_viewport->interactionTool()==1?tr("Orbit camera"):tr("Pan camera")});
            hints.append({shortcutText(QKeySequence(Qt::Key_Escape)),tr("Select and move")});
        } else {
            if(m_document.plannerPlacement()) {
                if(selected && !m_viewport->holdingItem())key("transform-wheel-action");
                hints.append({QStringLiteral("Ctrl"),tr("Smooth placement")});
                if(turn)hints.append({tr("Wheel"),tr("Rotate while dragging")});
            } else if(selected) {
                key("grab-selection");key("tool-turn-object");
            } else key("frame-room");
            if(!m_document.plannerPlacement())key("transform-wheel-action");
            if(selected)key("exact-transform");
        }
        if(const auto *a=findChild<QAction *>("placement-policy");a && a->isEnabled() && !a->shortcut().isEmpty())
            hints.append({kriv::shortcutText(a->shortcut()),m_document.plannerPlacement()?tr("Free"):tr("Planner")});
        if(!selected && m_document.plannerPlacement() && m_mode!=ViewMode::Plan && !painting && !m_viewport->cameraToolActive())
            hints.prepend({QString(),tr("Drag furniture from the library")});
        static_cast<GestureLine *>(help)->showHints(hints);
    }
    const bool shelf=m_document.plannerPlacement() && m_mode!=ViewMode::Plan && !painting &&
       findChild<QAction *>("toggle-viewport-tools")->isChecked() &&
       m_viewport->height()>=285 && m_viewport->width()>=245;
    // Keep a way out of Pan and Orbit right beside them, even with nothing
    // selected. Use the full rail tools instead if the shelf doesn't fit.
    if(auto *pointer=findChild<QWidget *>("quick-planner-select"))pointer->setVisible(shelf);
    if(auto *group=findChild<QWidget *>("shared-transform"))group->setVisible(!shelf);
    for(const auto *name:{"quick-tool-move-object","quick-tool-turn-object"})
        if(auto *control=findChild<QWidget *>(name))control->setVisible(!shelf && m_mode!=ViewMode::Plan);
    if(!shelf) {bar->hide();return;}
    const auto item=m_document.selectedObject();
    const bool selection=!item.isEmpty();
    const auto buttons=bar->findChildren<QToolButton *>(QString{},Qt::FindDirectChildrenOnly);
    const auto light=m_document.lightState(item.value("id").toString());
    auto *lamp=bar->findChild<QAction *>("fixture-switch");
    lamp->setChecked(light.value_or(false));
    lamp->setText(lamp->isChecked()?tr("Light on"):tr("Light off"));
    lamp->setToolTip(lamp->isChecked()?tr("Turn off the selected light"):tr("Turn on the selected light"));
    bar->findChild<QFrame *>("action-divider")->setVisible(selection);
    int total=selection?15:10;
    for(auto *b:buttons) {
        const auto id=b->defaultAction()->objectName();
        const bool show=id=="toggle-library"?!m_library->isVisible():
            id=="fixture-switch"?light.has_value():
            id=="tool-move-object" || id=="tool-turn-object" ||
            (selection && (id!="duplicate-furniture" || (!item.contains("cad") && !item.contains("parent"))));
        b->setVisible(show);
        // Movement, turn and duplicate have unambiguous glyphs. Precision
        // and a selected fixture's current on/off state need a real label.
        const bool named=id=="exact-transform" || id=="fixture-switch" || id=="toggle-library";
        b->setToolButtonStyle(named?Qt::ToolButtonTextBesideIcon:Qt::ToolButtonIconOnly);
        if(show)total+=b->sizeHint().width()+2;
    }
    if(total<=10){bar->hide();return;}
    if(total>m_viewport->width()-24)for(auto *b:buttons)b->setToolButtonStyle(Qt::ToolButtonIconOnly);
    bar->layout()->activate();bar->adjustSize();bar->move((m_viewport->width()-bar->width())/2,m_viewport->height()-bar->height()-16);
    bar->show();
}
void Window::updateWorkspacePresentation() {
    syncPlannerActions();
    const bool plan=m_mode==ViewMode::Plan;
    if(m_editorMode){const QSignalBlocker blocked(m_editorMode);m_editorMode->setCurrentIndex(plan?0:1);}
    if(m_workspaces){const QSignalBlocker blocked(m_workspaces);m_workspaces->setCurrentIndex(plan?0:(m_mode==ViewMode::MaterialPreview||m_mode==ViewMode::Rendered?2:1));}
    if(m_shadingControls)m_shadingControls->setVisible(!plan);
    if(auto *a=findChild<QAction *>("toggle-section-handles"))a->setEnabled(!plan && m_viewport->wallMode()==Viewport::Section);
    if(m_policyHeader) {
        if(auto *divider=m_policyHeader->findChild<QFrame *>("wall-divider"))divider->setVisible(!plan);
        if(auto *walls=m_policyHeader->findChild<QComboBox *>("wall-visibility"))walls->setVisible(!plan);
        arrangeEditorHeader();
    }
    const bool surface=m_mode==ViewMode::MaterialPreview || m_mode==ViewMode::Rendered;
    auto visible=[this](const char *name,bool show) {
        if(auto *group=findChild<QWidget *>(name))group->setVisible(show);
    };
    for(auto *name:{"plan-commands","plan-walls","plan-cad","plan-dimensions"})visible(name,plan);
    for(auto *name:{"spatial-commands","spatial-framing","graph-commands","surface-commands"})visible(name,!plan);
    visible("solid-commands",!surface);
    if(auto *rail=findChild<QScrollArea *>("viewport-toolbar"))
        rail->verticalScrollBar()->setValue(0);
    if(auto *save=findChild<QAction *>("save-camera-view"))save->setEnabled(!plan);
    if(auto *grid=findChild<QAction *>("show-grid"))grid->setEnabled(true);
    if(auto *axes=findChild<QAction *>("show-datums"))axes->setEnabled(plan);
    if(auto *a=findChild<QAction *>("paint-wall-side"))a->setEnabled(!plan);
}
// The exposed canvas between editors is not the window surface colour.
// Painting behind the docks keeps System colours intact for every descendant,
// including native controls inheriting the window role. Let Qt paint splitters.
void Window::paintEvent(QPaintEvent *event) {
    {
        QPainter p(this);
        p.fillRect(rect(),editor::gutter(palette()));
    }
    QMainWindow::paintEvent(event);
}
void Window::arrangeEditorHeader() {
    if(!m_policyHeader || !m_shadingControls || !m_editorHeaderGroup->layout())return;
    auto *mode=static_cast<PlacementSelector *>(m_policyHeader->findChild<QComboBox *>("placement-mode"));
    auto *kind=static_cast<HeaderChoice *>(m_editorMode);
    auto *walls=static_cast<HeaderChoice *>(m_policyHeader->findChild<QComboBox *>("wall-visibility"));
    auto *overlays=m_editorHeader->findChild<QToolButton *>("overlay-menu-button");
    auto *view=m_editorHeader->findChild<QToolButton *>("view-menu-button");
    if(!mode || !kind || !walls || !view || !overlays)return;
    // Allocate from a constant, content-independent baseline. In narrower
    // splits give the active policy its name first and the editor type next.
    const auto before=std::pair(m_editorHeader->sizeHint(),m_policyHeader->sizeHint());
    const bool plan=m_shadingControls->isHidden();
    constexpr int icon=HeaderChoice::iconWidth;
    // Margins + three frame buttons + View + Overlays + the group gaps.
    const int fixed=(plan?9:5)+3*20+2*icon+10+12;
    const int minimum=fixed+2*icon+(plan?0:5+icon+m_shadingControls->sizeHint().width());
    if(m_editorHeaderGroup->minimumWidth()!=minimum)m_editorHeaderGroup->setMinimumWidth(minimum);
    int space=qMax(0,m_editorHeaderGroup->width()-minimum);
    const auto spend=[&](int n){if(n>space)return false;space-=qMax(0,n);return true;};
    // Keep View readable whenever possible; in the smallest split it
    // yields its text before any part of the shading control is clipped.
    const auto arrangeMenu=[&](QToolButton *button){
        const int full=qMax(icon,button->fontMetrics().horizontalAdvance(button->text())+26);
        const bool label=spend(full-icon);
        const auto style=label?Qt::ToolButtonTextOnly:Qt::ToolButtonIconOnly;
        if(button->toolButtonStyle()!=style)button->setToolButtonStyle(style);
        if(button->width()!=(label?full:icon))button->setFixedWidth(label?full:icon);
        return label;
    };
    arrangeMenu(view);
    const bool showPolicy=spend(mode->normalWidth()-icon);
    const bool showKind=spend(kind->normalWidth()-icon);
    const bool showWalls=plan||spend(walls->normalWidth()-icon);
    const bool label=arrangeMenu(overlays);
    const bool both=showPolicy && label && showWalls && showKind && spend(mode->wideWidth()-mode->normalWidth());
    mode->arrange(both?mode->wideWidth():showPolicy?mode->normalWidth():0);
    kind->compact(!showKind);walls->compact(!showWalls);
    // When a compact header grows, the child labels have already switched
    // back but the layout normally keeps the icon slots until its next event.
    // Measure both groups before painting this frame, even on a busy GL view.
    if(before!=std::pair(m_editorHeader->sizeHint(),m_policyHeader->sizeHint())){
        m_editorHeader->updateGeometry();
        m_policyHeader->updateGeometry();
        auto *row=m_editorHeaderGroup->layout();
        row->invalidate();
        row->setGeometry(m_editorHeaderGroup->contentsRect());
    }
}
bool Window::eventFilter(QObject *watched,QEvent *event) {
    if(m_finalRender && event->type()==QEvent::Shortcut) {
        // The embedded page shares the window's shortcut map. Do not let
        // commands leak through to the hidden model, especially Ctrl+S / Z.
        if(auto *action=qobject_cast<QAction *>(watched)){
            for(auto *parent=action->parent();parent;parent=parent->parent()) {
                if(parent==m_stack->currentWidget())break;
                if(parent==this){event->accept();return true;}
            }
        }
    }
    if(!m_finalRender && ((watched==this && (event->type()==QEvent::Resize || event->type()==QEvent::Show)) ||
                          (watched==m_toolbar && (event->type()==QEvent::Show || event->type()==QEvent::LayoutRequest)))) {
        auto *menus=menuBar();
        if(m_workspaces && menus->cornerWidget(Qt::TopRightCorner)==m_toolbar) {
            // Never reparent or move the global toolbar to a different row.
            // Base the choice on natural labels, not the current icon state.
            int used=72;
            for(auto *a:menus->actions())if(a->isVisible())
                used+=menus->fontMetrics().horizontalAdvance(a->text().remove('&'))+14;
            int workspaceWidth=0;
            for(int i=0;i<3;++i)workspaceWidth+=m_workspaces->fontMetrics().horizontalAdvance(m_workspaces->tabToolTip(i))+22;
            // Leave enough room for the complete menu and three workspace
            // icons, including layouts with longer translated menu names.
            const int floor=used+328;
            if(minimumWidth()!=floor)setMinimumWidth(floor);
            const int rest=width()-used-245;
            const bool compact=rest<workspaceWidth;
            const int title=m_toolbar->fontMetrics().horizontalAdvance(findChild<QAction *>("final-render")->text())+26;
            const auto renderStyle=rest<workspaceWidth+title?Qt::ToolButtonIconOnly:Qt::ToolButtonTextBesideIcon;
            const bool changed=m_toolbar->toolButtonStyle()!=renderStyle || m_workspaces->tabText(0).isEmpty()!=compact;
            if(m_toolbar->toolButtonStyle()!=renderStyle)m_toolbar->setToolButtonStyle(renderStyle);
            if(m_workspaces->tabText(0).isEmpty()!=compact){
                const char *icons[]={"layout-dashboard","cube","palette"};
                for(int i=0;i<3;++i){
                    m_workspaces->setTabText(i,compact?QString():m_workspaces->tabToolTip(i));
                    m_workspaces->setTabIcon(i,compact?outlineIcon(icons[i]):QIcon());
                }
            }
            // Flush stale QToolBarLayout geometry before QMenuBar places
            // the corner widget. Otherwise the previous, shorter width can
            // persist until the next resize, exposing a temporary chevron.
            if(changed || m_toolbar->minimumWidth()==0) {
                m_toolbar->layout()->invalidate();
                m_toolbar->layout()->activate();
            }
            // Live theme/font changes can alter the native toolbar hint
            // without changing the labels or resizing the main window.
            const QSize wanted(m_toolbar->sizeHint().width(),menus->height()-editor::divider);
            if(m_toolbar->minimumSize()!=wanted) {
                m_toolbar->setFixedSize(wanted);
                menus->setCornerWidget(m_toolbar,Qt::TopRightCorner);
            }
        }
    }
    if(event->type()==QEvent::Show && watched->objectName()=="native-light-graph") {
        if(auto *dock=qobject_cast<QDockWidget *>(watched);dock && dock->parentWidget()==this &&
           !dock->findChild<QWidget *>("editor-edge",Qt::FindDirectChildrenOnly))new EditorEdge(dock);
    }
    if((event->type()==QEvent::Resize || event->type()==QEvent::Show || event->type()==QEvent::Hide)
        && (watched==m_viewport || watched->objectName()=="wall-view-controls")) {
        auto *button=m_viewport->findChild<QFrame *>("view-tray");
        auto *wall=m_viewport->findChild<QWidget *>("wall-view-controls");
        if(button && wall) {
            button->adjustSize();
            const int x=m_viewport->width()-button->width();
            button->move(x,0);
            button->setVisible(x>(wall->isHidden()?54:wall->width()+60));
        }
    }
    if(watched==m_viewport && (event->type()==QEvent::Resize || event->type()==QEvent::Show))
        syncPlannerActions();
    // The press handler chooses its object after the event filter. Refresh
    // once on either edge of a drag, never while the pointer is moving.
    if(watched==m_viewport &&
       (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::MouseButtonRelease ||
        (event->type()==QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape))
        && m_document.plannerPlacement())
        QTimer::singleShot(0,&m_document,[this]{syncPlannerActions();});
    if(watched==m_editorHeaderGroup && (event->type()==QEvent::Resize ||
       event->type()==QEvent::Show || event->type()==QEvent::LayoutRequest))arrangeEditorHeader();
    if(event->type()==QEvent::Resize&&m_properties) {
        auto *widget=qobject_cast<QWidget *>(watched);
        if(widget&&m_properties->isAncestorOf(widget))for(auto *form:m_properties->findChildren<QFormLayout *>()) {
            const auto policy=form->parentWidget()&&form->parentWidget()->width()<205?QFormLayout::WrapAllRows:QFormLayout::WrapLongRows;
            if(form->rowWrapPolicy()!=policy)form->setRowWrapPolicy(policy);
            if(form->fieldGrowthPolicy()!=QFormLayout::AllNonFixedFieldsGrow)form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        }
    }
    if(event->type()==QEvent::ShortcutOverride) {
        auto *key=static_cast<QKeyEvent *>(event);auto *focus=QApplication::focusWidget();
        if(focus==m_viewport && m_mode!=ViewMode::Plan && key->modifiers()==Qt::NoModifier) {
            // The factory G belongs to Draw profile outside the 3D selection.
            // Respect user reassignment and never steal keys from text inputs.
            if(key->key()==Qt::Key_G && !m_document.selectedObject().isEmpty()) {
                if(auto *grab=findChild<QAction *>("grab-selection");grab && grab->shortcuts().contains(QKeySequence("G"))){
                    key->accept();return true;
                }
            }
            if(m_viewport->holdingItem() && (moveAxisForKey(key->key())>=0 ||
                key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter || key->key()==Qt::Key_Escape)){
                key->accept();return true;
            }
        }
        bool editor=false;for(auto *w=focus;w;w=w->parentWidget()) {
            if(qobject_cast<QLineEdit *>(w)||qobject_cast<QAbstractSpinBox *>(w)||qobject_cast<QTextEdit *>(w)||qobject_cast<QPlainTextEdit *>(w)||qobject_cast<QComboBox *>(w)){editor=true;break;}
        }
        if(editor && focus && isAncestorOf(focus)){
            // A custom chord on a mode switch should not steal a text edit.
            // Leave application commands such as Save and Open alone.
            if(!(key->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))){key->accept();return true;}
            const QKeySequence chord(key->keyCombination());
            for(const char *id:{"swap-plan-3d","placement-policy","swap-rendered","toggle-section-handles",
                                "open-light-graph","open-geometry-graph","open-material-graph","section-plane","cut-to-selection",
                                "view-plan","view-solid","view-rendered","view-wireframe","view-material","return-to-3d",
                                "open-wall-palette","paint-wall-side","open-wall-canvas","transform-wheel-action",
                                "restore-perspective","tool-orbit-camera","tool-pan-camera","tool-move-object","tool-turn-object","exact-transform"})
                if(auto *a=findChild<QAction *>(id))
                    for(const auto &binding:a->shortcuts())if(chord.matches(binding)!=QKeySequence::NoMatch){key->accept();return true;}
        }
    }
    return QMainWindow::eventFilter(watched,event);
}
}
