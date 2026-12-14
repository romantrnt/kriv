#include "ui_icons.hpp"
#include "shortcut_text.hpp"
#include "ui_preferences.hpp"
#include "user_settings.hpp"
#include "asset_library.hpp"
#include "pack_browser.hpp"
#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QFrame>
#include <QScrollBar>
#include <QToolButton>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QPainter>
#include <QSpinBox>
#include <QStandardPaths>
#include <QThread>
#include <QVBoxLayout>
#include <functional>
#include <initializer_list>
#include <utility>
#include <algorithm>
namespace kriv {
namespace {
// Keep Qt's layout-aware recorder and two-stroke timer. A click arms the
// current cell without first clearing it. Its staged value survives Esc.
class ShortcutCell final : public QKeySequenceEdit {
    Q_DECLARE_TR_FUNCTIONS(kriv::PreferencesDialog)
    QLineEdit *entry;
    QLabel *focusHint=nullptr;
    QKeySequence before;
    QString issue;
    bool armed=false,pending=false;
public:
    ShortcutCell(const QKeySequence &keys,const QString &title,int limit,QWidget *parent)
        :QKeySequenceEdit(keys,parent),entry(findChild<QLineEdit *>()){
        setAccessibleName(title);
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
        setMaximumSequenceLength(limit);
#endif
        setClearButtonEnabled(limit>1);
        entry->setAlignment(Qt::AlignCenter);
        entry->setCursor(Qt::PointingHandCursor);
        entry->installEventFilter(this);
        connect(this,&QKeySequenceEdit::keySequenceChanged,this,[this]{if(!armed)display();});
        connect(this,&QKeySequenceEdit::editingFinished,this,[this]{finish();});
        connect(entry,&QLineEdit::textEdited,this,[this](const QString &text){
            if(text.isEmpty() && armed){clear();finish();}
        });
        finish();
    }
    // Even assigning the same sequence resets Qt's own prompt and display.
    void resetTo(const QKeySequence &keys){setKeySequence(keys);finish();}
    void warn(const QString &message){issue=message;feedback();}
private:
    void feedback(){
        const auto hint=armed?tr("Press a shortcut. Esc cancels."):
            issue.isEmpty()?tr("Click or press Enter to record a shortcut."):issue;
        setAccessibleDescription(hint);
        const auto value=shortcutText(keySequence());
        setToolTip(accessibleName()+(value.isEmpty()?QString():"\n"+value)+"\n"+hint);
        entry->setToolTip(toolTip());
        const auto style=armed?QStringLiteral("QLineEdit { border-color:palette(text); background:palette(button); }"):
            issue.isEmpty()?QString{}:QStringLiteral("QLineEdit { border-color:#c7824f; }");
        if(entry->styleSheet()!=style)entry->setStyleSheet(style);
    }
    void display(){
        // Setting the visual spelling must not clear or rebind a Qt key.
        const QSignalBlocker guard(entry);
        entry->setPlaceholderText("+");
        const auto prompt=isClearButtonEnabled()?tr("Press keys…"):QStringLiteral("…");
        const auto text=armed && !pending?prompt:shortcutText(keySequence());
        // A centred QLineEdit hides its placeholder while focused. Keep the
        // add affordance visible after Tab, Escape and Clear without putting
        // a literal '+' in the editor (which is a valid binding itself).
        const bool showHint=hasFocus() && text.isEmpty();
        if(showHint && !focusHint){
            focusHint=new QLabel(QStringLiteral("+"),entry);
            focusHint->setAttribute(Qt::WA_TransparentForMouseEvents);
            focusHint->setAlignment(Qt::AlignCenter);
            focusHint->setForegroundRole(QPalette::PlaceholderText);
        }
        if(focusHint){
            focusHint->setGeometry(entry->rect());
            focusHint->setVisible(showHint);
        }
        // The prompt isn't a binding. On an empty slot Qt reserves no
        // trailing clear-button gutter, even though the button exists.
        auto *button=keySequence().isEmpty()?nullptr:entry->findChild<QToolButton *>();
        int room=entry->width();
        if(button){
            const auto metric=[this](QStyle::PixelMetric m){return entry->style()->pixelMetric(m,nullptr,entry);};
            const int gutter=button->width()+metric(QStyle::PM_LineEditIconMargin);
            const int inset=metric(QStyle::PM_LineEditIconSize);
            // Balance the built-in trailing gutter and the cursor allowance.
            entry->setTextMargins(inset+2,0,inset-gutter,0);
            room-=2*gutter;
        }else entry->setTextMargins(text.isEmpty()?0:2,0,0,0);
        const auto metrics=entry->fontMetrics();
        if(button && room>0 && (!armed || pending) && keySequence().count()==2 &&
           metrics.horizontalAdvance(text)>room){
            // A single middle ellipsis can erase the first key and separator.
            // Share the budget between strokes, giving any spare width back.
            const auto first=shortcutText(QKeySequence(keySequence()[0]));
            const auto second=shortcutText(QKeySequence(keySequence()[1]));
            const auto separator=QStringLiteral(", ");
            const int available=std::max(0,room-metrics.horizontalAdvance(separator));
            const int left=std::min(metrics.horizontalAdvance(first),
                                    std::max(available/2,available-metrics.horizontalAdvance(second)));
            entry->setText(metrics.elidedText(first,Qt::ElideMiddle,left)+separator+
                           metrics.elidedText(second,Qt::ElideMiddle,available-left));
        }else entry->setText(button && room>0?metrics.elidedText(text,Qt::ElideMiddle,room):text);
        entry->deselect();
    }
    void arm(){
        if(armed)return;
        before=keySequence();armed=true;pending=false;
        setProperty("recording",true);display();feedback();
    }
    void finish(){
        armed=pending=false;setProperty("recording",false);display();feedback();
    }
    void focusInEvent(QFocusEvent *event) override {
        QKeySequenceEdit::focusInEvent(event);
        display();
    }
    bool eventFilter(QObject *object,QEvent *event) override {
        if(object==entry && event->type()==QEvent::Resize)display();
        if(object==entry && (event->type()==QEvent::MouseButtonPress || event->type()==QEvent::MouseButtonDblClick) &&
           static_cast<QMouseEvent *>(event)->button()==Qt::LeftButton){
            setFocus(Qt::MouseFocusReason);arm();return true;
        }
        return QKeySequenceEdit::eventFilter(object,event);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(event->button()==Qt::LeftButton){setFocus(Qt::MouseFocusReason);arm();event->accept();}
        else QKeySequenceEdit::mousePressEvent(event);
    }
    void keyPressEvent(QKeyEvent *event) override {
        if(event->isAutoRepeat()){event->accept();return;}
        const auto key=event->key();
        if((key==Qt::Key_Tab || key==Qt::Key_Backtab) && !(event->modifiers()&~Qt::ShiftModifier)){
            focusNextPrevChild(key==Qt::Key_Tab && !(event->modifiers()&Qt::ShiftModifier));
            event->accept();return;
        }
        if(!event->modifiers()){
            if(key==Qt::Key_Escape){
                if(!armed){event->ignore();return;}
                setKeySequence(before);finish();event->accept();return;
            }
            if(key==Qt::Key_Return || key==Qt::Key_Enter || (!armed && key==Qt::Key_Space)){
                if(armed && pending){
                    // Stop Qt's pending second stroke, just as its timer would.
                    const auto keys=keySequence();setKeySequence(keys);
                    emit keySequenceChanged(keys);emit editingFinished();
                }
                else arm();
                event->accept();return;
            }
            if(!armed && key==Qt::Key_Backspace && isClearButtonEnabled()){
                clear();emit editingFinished();event->accept();return;
            }
        }
        arm();
        // A modifier on its own isn't a replacement. In particular, moving
        // focus after holding Ctrl or Super must leave the old binding intact.
        if(key==Qt::Key_Control || key==Qt::Key_Shift || key==Qt::Key_Alt || key==Qt::Key_Meta ||
           key==Qt::Key_AltGr){event->accept();return;}
        pending=true;
        // Qt briefly clears the old binding before constructing the first chord.
        // Validate on completion, not against that intermediate empty sequence.
        const QSignalBlocker guard(this);
        QKeySequenceEdit::keyPressEvent(event);
        display();
    }
};

// The view, item background and keyboard focus share a single layout rect.
// In particular, stylesheet padding must never add a second row height.
class CategoryRows final : public QStyledItemDelegate {
    QListWidget *list;
    bool keyboard=false;
public:
    explicit CategoryRows(QListWidget *view):QStyledItemDelegate(view),list(view){
        list->installEventFilter(this);
        list->viewport()->installEventFilter(this);
    }
    QSize sizeHint(const QStyleOptionViewItem &option,const QModelIndex &) const override {
        auto height=std::max(list->iconSize().height(),option.fontMetrics.height())+9;
        if(const int pitch=list->gridSize().height();pitch>0)height=std::min(height,pitch);
        return {1,height}; // stretch to the viewport; elide long translations, never the right corner
    }
    void paint(QPainter *p,const QStyleOptionViewItem &option,const QModelIndex &index) const override {
        const bool selected=option.state.testFlag(QStyle::State_Selected);
        const bool hovered=option.state.testFlag(QStyle::State_MouseOver);
        const bool focused=keyboard && option.state.testFlag(QStyle::State_HasFocus);
        auto content=option;
        content.rect.adjust(3,1,-3,-1);
        p->save();
        p->setClipRect(option.rect,Qt::IntersectClip);
        if(selected || hovered || focused){
            auto tone=option.palette.highlight().color();
            tone.setAlpha(selected?165:hovered?64:0);
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(focused?QPen(option.palette.placeholderText(),1.):QPen(Qt::NoPen));
            p->setBrush(tone);
            p->drawRoundedRect(QRectF(content.rect).adjusted(.5,.5,-.5,-.5),3,3);
        }
        // Keep Qt's native icon, text, elision and bidirectional layout.
        content.state&=~(QStyle::State_Selected|QStyle::State_MouseOver|QStyle::State_HasFocus);
        if(selected)content.palette.setBrush(QPalette::Text,option.palette.highlightedText());
        QStyledItemDelegate::paint(p,content,index);
        p->restore();
    }
private:
    bool eventFilter(QObject *object,QEvent *event) override {
        if(object!=list && object!=list->viewport())return QStyledItemDelegate::eventFilter(object,event);
        bool next=keyboard;
        if(event->type()==QEvent::KeyPress)next=true;
        if(event->type()==QEvent::MouseButtonPress)next=false;
        if(event->type()==QEvent::FocusIn){
            const auto why=static_cast<QFocusEvent *>(event)->reason();
            if(why==Qt::TabFocusReason || why==Qt::BacktabFocusReason || why==Qt::ShortcutFocusReason)next=true;
        }
        if(next!=keyboard){keyboard=next;list->viewport()->update();}
        return false;
    }
};

class PreferencesDialog final : public QDialog {
    Q_DECLARE_TR_FUNCTIONS(kriv::PreferencesDialog)
    struct Row {QWidget *widget;QString words,key;std::function<QVariant()> get;std::function<void(QVariant)> set;};
    struct Group {QGroupBox *widget;QVBoxLayout *layout;QVector<Row> rows;QString title;};
    UiPreferences &prefs;
    QComboBox *assignment=nullptr;
    QLabel *emptyBindings=nullptr;
    QMap<QWidget *,QAction *> commandsByRow;
    static constexpr int keyGap=6, resetWidth=27;
    int pairWidth=0;
    QFrame *keyHeader=nullptr;
    QLabel *gestureNotes=nullptr;
    QToolButton *guide=nullptr;
    QListWidget *categories;QLineEdit *search;QLabel *status,*noResults;QDialogButtonBox *buttons=nullptr;
    QComboBox *theme,*language;QListWidget *libraries;
    QVector<Group> groups;
    QMap<QAction *,ShortcutCell *> shortcuts,alternates;
    ShortcutCell *axisEdits[3]{};
    QMap<ShortcutCell *,QLabel *> keyWarnings;
    QList<ShortcutCell *> invalidKeys;
    QString originalTheme;
public:
    PreferencesDialog(UiPreferences &p,QWidget *parent):QDialog(parent),prefs(p),originalTheme(p.theme()) {
        setObjectName("interface-preferences");setWindowTitle(tr("Preferences"));
        resize(QSize(960,700).boundedTo(screen()->availableGeometry().size()-QSize(40,80)));setMinimumSize(660,450);
        auto *root=new QVBoxLayout(this);
        search=new QLineEdit(this);search->setObjectName("preferences-search");search->setPlaceholderText(tr("Search preferences"));search->setClearButtonEnabled(true);
        search->addAction(outlineIcon("search"),QLineEdit::LeadingPosition);
        root->addWidget(search);
        auto *body=new QHBoxLayout;root->addLayout(body,1);
        categories=new QListWidget(this);categories->setObjectName("preferences-categories");categories->setMinimumWidth(145);categories->setMaximumWidth(190);
        categories->setIconSize({17,17});
        categories->setItemDelegate(new CategoryRows(categories));
        categories->setUniformItemSizes(true);
        categories->setMouseTracking(true);
        connect(categories,&QListWidget::itemClicked,categories,[view=categories](QListWidgetItem *item){
            view->scrollToItem(item,QAbstractItemView::EnsureVisible);
        });
        body->addWidget(categories);
        auto *scroll=new QScrollArea(this);scroll->setObjectName("preferences-content");scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);body->addWidget(scroll,1);
        auto *content=new QWidget(scroll);content->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);auto *pages=new QVBoxLayout(content);scroll->setWidget(content);
        auto group=[&](const QString &title,const QString &scope){auto *box=new QGroupBox(title,content);auto *layout=new QVBoxLayout(box);auto *note=new QLabel(scope,box);note->setWordWrap(true);layout->addWidget(note);pages->addWidget(box);categories->addItem(title);
            const QString symbols[]={"palette","rotate-3d","keyboard","ruler-measure","history","cube","camera","folders"};
            if(groups.size()<8)categories->item(groups.size())->setIcon(outlineIcon(symbols[groups.size()]));groups.append({box,layout,{},title});return groups.size()-1;};
        auto row=[&](int section,const QString &label,QWidget *editor,const QString &key,std::function<QVariant()> get,std::function<void(QVariant)> set){
            auto *wrap=new QWidget(groups[section].widget);auto *form=new QFormLayout(wrap);form->setContentsMargins(0,5,0,5);form->setRowWrapPolicy(QFormLayout::WrapLongRows);form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);if(label.isEmpty())form->addRow(editor);else {auto *name=new QLabel(label,wrap);name->setWordWrap(true);name->setMinimumWidth(180);name->setMaximumWidth(240);name->setBuddy(editor);form->addRow(name,editor);}groups[section].layout->addWidget(wrap);
            if(!key.isEmpty()){editor->setObjectName("preference-"+key);set(userPreference(key));}
            groups[section].rows.append({wrap,label.toCaseFolded(),key,get,set});
        };
        auto combo=[&](int section,const QString &label,const QString &key,const QList<QPair<QString,QString>> &items){auto *w=new QComboBox(this);for(const auto &v:items)w->addItem(v.first,v.second);row(section,label,w,key,[w]{return w->currentData();},[w](QVariant v){w->setCurrentIndex(std::max(0,w->findData(v)));});return w;};
        auto number=[&](int section,const QString &label,const QString &key,double low,double high,int decimals,double step){auto *w=new QDoubleSpinBox(this);w->setRange(low,high);w->setDecimals(decimals);w->setSingleStep(step);w->setKeyboardTracking(false);row(section,label,w,key,[w]{return w->value();},[w](QVariant v){w->setValue(v.toDouble());});return w;};
        auto check=[&](int section,const QString &label,const QString &key){auto *w=new QCheckBox(label,this);row(section,{},w,key,[w]{return w->isChecked();},[w](QVariant v){w->setChecked(v.toBool());});groups[section].rows.last().words=label.toCaseFolded();};
        const int appearance=group(tr("Interface"),tr("Application preferences. The open document is not changed."));
        theme=combo(appearance,tr("Theme"),{},{{tr("System"),"system"},{tr("Light"),"light"},{tr("Graphite"),"graphite"}});theme->setObjectName("interface-theme");theme->setCurrentIndex(theme->findData(p.theme()));
        check(appearance,tr("Show welcome on startup"),"interface/welcome");
        check(appearance,tr("Reduce motion"),"interface/reduceMotion");
        language=combo(appearance,tr("Language"),{},{{tr("System language"),"system"},{"English","en"},{QString::fromUtf8("Русский"),"ru"}});language->setObjectName("interface-language");language->setCurrentIndex(language->findData(p.language()));
        auto *notice=new QLabel(tr("Restart kriv to apply a different interface language. Advanced editing dialogs may still use English."),this);notice->setObjectName("interface-language-notice");notice->setWordWrap(true);groups[appearance].layout->addWidget(notice);
        const int navigation=group(tr("Navigation"),tr("Mouse navigation in the current and future windows. Selection and object dragging stay on the left button."));
        const QList<QPair<QString,QString>> cameraGestures{
            {tr("Right orbits, middle pans"),"right"},{tr("Middle orbits, Shift + middle pans"),"middle"},
            {tr("Middle pans, Shift + middle orbits"),"pan-first"},{tr("Middle orbits, Alt + middle pans"),"alt-pan"}};
        auto *orbit=combo(navigation,tr("3D orbit"),"navigation/orbitScheme",cameraGestures);
        number(navigation,tr("Orbit sensitivity"),"navigation/orbitSensitivity",.1,4,2,.1);
        check(navigation,tr("Invert horizontal orbit"),"navigation/invertX");check(navigation,tr("Invert vertical orbit"),"navigation/invertY");
        number(navigation,tr("Zoom sensitivity"),"navigation/zoomSensitivity",.1,4,2,.1);check(navigation,tr("Invert wheel zoom"),"navigation/invertZoom");
        combo(navigation,tr("Plan zoom anchor"),"navigation/planZoomAnchor",{{tr("Pointer"),"cursor"},{tr("View centre"),"centre"}});
        check(navigation,tr("Reveal furniture behind walls in Planner (By angle)"),"navigation/reveal");
        check(navigation,tr("Rotate held items with the wheel in Planner"),"navigation/turnWheel");
        number(navigation,tr("Rotation per notch (°), Shift for 1°"),"navigation/turnDegrees",1,90,0,1);
        const int keys=group(tr("Controls"),tr("Click a binding or press Enter. Esc cancels. Use one letter per axis."));
        auto *controlPage=groups[keys].widget;
        controlPage->setObjectName("controls-page");
        groups[keys].layout->setSpacing(2);
        // Both pages stage the same value. Only Navigation persists it.
        auto *scheme=combo(keys,tr("Orbit / pan in 3D"),{},cameraGestures);
        scheme->setObjectName("controls-camera");
        scheme->setCurrentIndex(orbit->currentIndex());
        connect(scheme,&QComboBox::currentIndexChanged,orbit,&QComboBox::setCurrentIndex);
        connect(orbit,&QComboBox::currentIndexChanged,scheme,&QComboBox::setCurrentIndex);
        groups[keys].rows.last().words+=" "+tr("3D orbit").toCaseFolded();
        auto *axes=new QWidget(this);
        auto *axisLine=new QHBoxLayout(axes);axisLine->setContentsMargins(0,0,0,0);
        for(int i=0;i<3;++i){
            const auto axis=QStringLiteral("XYZ").mid(i,1);
            const auto key="controls/axis"+axis;
            auto *edit=axisEdits[i]=new ShortcutCell(QKeySequence(userPreference(key).toString(),QKeySequence::PortableText),
                                                    tr("Move axis %1").arg(axis),1,axes);
            edit->setObjectName("preference-"+key);
            connect(edit,&QKeySequenceEdit::keySequenceChanged,this,[this,edit]{validate(edit);});
            auto *marker=new QLabel(axis,axes);marker->setBuddy(edit);
            axisLine->addWidget(marker);axisLine->addWidget(edit,1);
        }
        auto *restoreAxes=new QPushButton(tr("Reset"),axes);
        axisLine->addWidget(restoreAxes);
        connect(restoreAxes,&QPushButton::clicked,this,[this]{resetAxes();});
        row(keys,tr("Move axis %1").arg("XYZ"),axes,{},[this]{
            QStringList chords;
            for(auto *item:axisEdits)chords.append(item->keySequence().toString());
            return chords.join(" ");
        },[](QVariant){});
        warningRow(groups[keys].rows.last().widget,{axisEdits[0],axisEdits[1],axisEdits[2]});
        auto *fixed=gestureNotes=new QLabel(tr("Esc cancels, Enter confirms, Ctrl moves smoothly. Left drag selects or moves. Right click opens actions or cancels. Double-click opens the paint palette. System shortcuts stay with the OS."),this);
        fixed->setWordWrap(true);
        guide=new QToolButton(controlPage);
        guide->setObjectName("gesture-guide");
        guide->setText(tr("Fixed gestures"));
        guide->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        guide->setArrowType(Qt::RightArrow);guide->setCheckable(true);
        guide->setAutoRaise(true);
        groups[keys].layout->addWidget(guide,0,Qt::AlignLeft);
        groups[keys].layout->addWidget(fixed);fixed->hide();
        connect(guide,&QToolButton::toggled,this,[this](bool show){
            guide->setArrowType(show?Qt::DownArrow:Qt::RightArrow);
            gestureNotes->setVisible(show);
        });
        keyHeader=new QFrame(controlPage);keyHeader->setObjectName("keymap-columns");
        // Match the command rows, including the reset track and the point
        // where Qt puts the action name above the keys in a narrow dialog.
        auto *columns=new QFormLayout(keyHeader);
        columns->setContentsMargins(0,4,0,4);columns->setHorizontalSpacing(0);columns->setVerticalSpacing(2);
        columns->setRowWrapPolicy(QFormLayout::WrapLongRows);
        columns->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        auto *header=new QHBoxLayout;header->setContentsMargins(keyGap,0,0,0);header->setSpacing(keyGap);
        assignment=new QComboBox(keyHeader);assignment->setObjectName("keymap-filter");
        assignment->addItems({tr("All commands"),tr("Assigned"),tr("Unassigned"),tr("Modified")});
        assignment->setAccessibleName(tr("Filter shortcuts"));
        assignment->setFixedWidth(180);
        int keyWidth=std::max(130,fontMetrics().horizontalAdvance(tr("Press keys…"))+54);
        for(const auto &name:{tr("Primary"),tr("Alternative")}) {
            auto *title=new QLabel(name,keyHeader);title->setAlignment(Qt::AlignCenter);
            keyWidth=std::max(keyWidth,title->sizeHint().width()+4);header->addWidget(title,1);
        }
        for(int i=0;i<2;++i)header->itemAt(i)->widget()->setMinimumWidth(keyWidth);
        pairWidth=2*keyWidth+3*keyGap+resetWidth;
        header->addSpacing(resetWidth+keyGap);
        columns->addRow(assignment,header);
        groups[keys].layout->addWidget(keyHeader);
        emptyBindings=new QLabel(tr("No shortcuts match this filter."),controlPage);
        emptyBindings->setAlignment(Qt::AlignCenter);
        groups[keys].layout->addWidget(emptyBindings);emptyBindings->hide();
        connect(assignment,&QComboBox::currentIndexChanged,this,[this]{filter();});

        const QStringList first={"transform-wheel-action","open-wall-palette","open-wall-canvas",
            "placement-policy","swap-plan-3d","swap-rendered","section-plane","cut-to-selection","toggle-section-handles",
            "exact-transform","grab-selection","tool-turn-object","tool-move-object","tool-orbit-camera",
            "tool-pan-camera","restore-perspective","view-plan","view-solid","view-material","view-rendered","view-wireframe"};
        if(parent){
        const QSettings config;
        auto commands=parent->findChildren<QAction *>();
        auto weight=[&](QAction *a){const auto pos=first.indexOf(a->objectName());return pos<0?first.size():pos;};
        std::stable_sort(commands.begin(),commands.end(),[&](QAction *a,QAction *b){return weight(a)<weight(b);});
        for(auto *a:commands)if(!a->objectName().isEmpty()&&!a->isSeparator()&&!a->menu()&&!a->text().isEmpty()) {
            if(!a->property("factoryShortcut").isValid())a->setProperty("factoryShortcut",a->shortcut().toString(QKeySequence::PortableText));
            const auto path="preferences/shortcuts/"+a->objectName();
            const auto binding=[&](int slot){
                const auto stored=path+(slot?"-alt":"");
                return config.contains(path)?QKeySequence(config.value(stored).toString(),QKeySequence::PortableText):a->shortcuts().value(slot);
            };
            const QString label=QString(a->text()).remove('&');
            auto *pair=new QWidget(this);
            auto *line=new QHBoxLayout(pair);line->setContentsMargins(keyGap,0,0,0);
            auto *edit=new ShortcutCell(binding(0),label,2,pair);
            auto *alt=new ShortcutCell(binding(1),tr("Alternative for %1").arg(label),2,pair);
            edit->setObjectName("shortcut-"+a->objectName());
            alt->setObjectName("alternate-"+a->objectName());
            shortcuts.insert(a,edit);alternates.insert(a,alt);
            auto *resetKey=new QPushButton(outlineIcon("history"),QString(),pair);
            resetKey->setObjectName("reset-"+a->objectName());
            resetKey->setAccessibleName(tr("Reset %1").arg(label));
            resetKey->setToolTip(resetKey->accessibleName());
            resetKey->setAutoDefault(false);resetKey->setFlat(true);resetKey->setFixedSize(resetWidth,26);
            pair->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
            pair->setMinimumWidth(pairWidth);line->setSpacing(keyGap);
            line->addWidget(edit,1);line->addWidget(alt,1);line->addWidget(resetKey);
            const auto defaults=a->property("factoryShortcuts").toStringList();
            connect(resetKey,&QPushButton::clicked,this,[edit,alt,defaults]{
                edit->resetTo(QKeySequence(defaults.value(0),QKeySequence::PortableText));
                alt->resetTo(QKeySequence(defaults.value(1),QKeySequence::PortableText));
            });
            row(keys,label,pair,{},[edit,alt]{
                return shortcutText(edit->keySequence())+" "+shortcutText(alt->keySequence())+" "+
                       edit->keySequence().toString()+" "+alt->keySequence().toString();
            },[](QVariant){});
            auto *wrap=groups[keys].rows.last().widget;
            auto *form=static_cast<QFormLayout *>(wrap->layout());
            form->setContentsMargins(0,1,0,1);form->setHorizontalSpacing(0);form->setVerticalSpacing(2);
            form->itemAt(0,QFormLayout::LabelRole)->widget()->setFixedWidth(assignment->width());
            commandsByRow.insert(wrap,a);
            warningRow(wrap,{edit,alt});
            auto refreshReset=[this,resetKey,a] {resetKey->setEnabled(modified(a));};
            refreshReset();
            for(auto *key:{edit,alt}) {
                connect(key,&QKeySequenceEdit::keySequenceChanged,this,[this,key,refreshReset]{refreshReset();validate(key);});
                // Keep the edited row in place while recording a chord.
                connect(key,&QKeySequenceEdit::editingFinished,this,[this]{if(assignment->currentIndex())filter();});
            }
            connect(resetKey,&QPushButton::clicked,this,[this]{filter();});
        }
        }
        const int units=group(tr("Units and snapping"),tr("Display units never rescale a model. Exact CAD drawing input stays in millimetres. Free placement still bypasses planner furniture snapping."));
        combo(units,tr("Property and preview units"),"display/units",{{tr("Metres"),"m"},{tr("Millimetres"),"mm"}});
        number(units,tr("Displayed decimal places"),"display/precision",0,4,0,1);
        number(units,tr("Planner furniture grid (mm)"),"snapping/furnitureStepMm",1,1000,1,1);
        number(units,tr("Plan snap capture radius (px)"),"snapping/captureRadius",3,30,0,1);
        const int recovery=group(tr("Recovery"),tr("Recovery copies protect unsaved work. They do not overwrite the document or replace an explicit save."));
        number(recovery,tr("Write recovery after idle (ms)"),"recovery/idleMs",250,60000,0,250);
        const int viewport=group(tr("Viewport"),tr("Default view is used in new application windows. Grid and construction-axis visibility apply to the current plan as well."));
        combo(viewport,tr("Initial view"),"viewport/defaultMode",{{tr("Plan"),"plan"},{tr("Solid"),"solid"},{tr("Material"),"material"}});
        combo(viewport,tr("Initial furniture placement"),"viewport/defaultPlacement",{{tr("Free"),"free"},{tr("Planner"),"planner"}});
        check(viewport,tr("Show plan grid"),"viewport/grid");check(viewport,tr("Show construction axes"),"viewport/datums");
        const int render=group(tr("Rendering and output"),tr("Defaults for newly opened PNG dialogs. Project lighting, materials and camera remain in the document."));
        number(render,tr("Width (px)"),"render/width",32,8192,0,16);number(render,tr("Height (px)"),"render/height",32,8192,0,16);
        number(render,tr("Samples"),"render/samples",1,4096,0,16);number(render,tr("CPU threads"),"render/threads",1,std::max(1,QThread::idealThreadCount()),0,1);
        auto *directoryRow=new QWidget(this);auto *directoryLayout=new QHBoxLayout(directoryRow);directoryLayout->setContentsMargins(0,0,0,0);auto *directory=new QLineEdit(this);directory->setObjectName("preference-render/outputDirectory");directory->setPlaceholderText(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));auto *browse=new QPushButton(tr("Browse…"),this);directoryLayout->addWidget(directory,1);directoryLayout->addWidget(browse);row(render,tr("Output folder"),directoryRow,"render/outputDirectory",[directory]{return directory->text().trimmed();},[directory](QVariant v){directory->setText(v.toString());});connect(browse,&QPushButton::clicked,this,[this,directory]{auto path=QFileDialog::getExistingDirectory(this,tr("Output folder"),directory->text());if(!path.isEmpty())directory->setText(path);});
        auto *fileName=new QLineEdit(this);row(render,tr("Default PNG name"),fileName,"render/fileName",[fileName]{return fileName->text().trimmed();},[fileName](QVariant v){fileName->setText(v.toString());});
        connect(directory,&QLineEdit::textChanged,this,[this]{validate();});connect(fileName,&QLineEdit::textChanged,this,[this]{validate();});
        const int library=group(tr("Libraries"),tr("Check a pack to enable it. Changes apply to the catalog only. Projects keep placed models. Keep each manifest with its files."));
        auto *page=groups[library].layout;
        combo(library,tr("Quick catalog layout for new projects"),"catalog/defaultDensity",
              {{tr("Remember last choice"),"auto"},{tr("List"),"list"},{tr("Grid"),"grid"}});
        libraries=new QListWidget(this);libraries->setObjectName("preferences-libraries");
        libraries->setMinimumHeight(108);libraries->setTextElideMode(Qt::ElideMiddle);page->addWidget(libraries);
        auto *libraryButtons=new QHBoxLayout;
        auto *add=new QPushButton(outlineIcon("folders"),tr("Add library…"),this);
        auto *remove=new QPushButton(tr("Remove registration"),this);
        add->setObjectName("preferences-library-add");remove->setObjectName("preferences-library-remove");
        libraryButtons->addWidget(add);libraryButtons->addWidget(remove);page->addLayout(libraryButtons);
        auto *summary=new QLabel(this);summary->setTextFormat(Qt::PlainText);
        summary->setObjectName("pack-summary");summary->setWordWrap(true);page->addWidget(summary);
        auto *preview=new QListWidget(this);preview->setObjectName("pack-preview");
        preview->setIconSize({64,48});preview->setMinimumHeight(130);preview->setSelectionMode(QAbstractItemView::NoSelection);
        preview->setTextElideMode(Qt::ElideRight);preview->setUniformItemSizes(true);page->addWidget(preview);
        auto inspect=[this,summary,preview,remove,add]{
            preview->clear();summary->clear();preview->hide();
            auto *entry=libraries->currentItem();remove->setEnabled(entry!=nullptr);
            add->setEnabled(libraries->count()<32);
            if(!entry)return;
            QString error;
            const auto pack=loadAssetLibrary(entry->text(),error);
            if(!pack){summary->setText(tr("Library unavailable")+"\n"+error);return;}
            QSet<QString> categories;
            for(const auto &a:pack->assets)categories.insert(a.category);
            summary->setText(tr("%1    Models %2    Categories %3").arg(pack->name.left(90)).arg(pack->assets.size()).arg(categories.size()));
            const auto fallback=outlineIcon("box");
            // Sample the first few entries only. Never decode a GLB on registration.
            for(int i=0;i<pack->assets.size() && i<6;++i){
                const auto &a=pack->assets[i];
                auto icon=catalogImage(a.preview,{128,96});
                auto *row=new QListWidgetItem(icon.isNull()?fallback:QIcon(icon),a.name+"\n"+a.category,preview);
                row->setToolTip(a.id.toHtmlEscaped());
            }
            preview->setVisible(preview->count()>0);
        };
        const auto disabled=QSettings().value("catalog/disabled").toStringList();
        for(const auto &path:QSettings().value("catalog/manifests").toStringList()){
            auto *item=new QListWidgetItem(path,libraries);
            item->setCheckState(disabled.contains(path)?Qt::Unchecked:Qt::Checked);
            item->setToolTip(path.toHtmlEscaped());
        }
        connect(libraries,&QListWidget::currentRowChanged,this,inspect);
        connect(categories,&QListWidget::currentRowChanged,this,[this,library,inspect](int idx){
            if(idx==library && libraries->currentRow()<0){
                if(libraries->count())libraries->setCurrentRow(0);else inspect();
            }
        });
        connect(add,&QPushButton::clicked,this,[this]{
            const auto path=QFileDialog::getOpenFileName(this,tr("Open furniture library"),{},tr("Asset library (*.json)"));
            if(path.isEmpty())return;
            QString error;
            if(!loadAssetLibrary(path,error)){QMessageBox::warning(this,tr("Library unavailable"),error.toHtmlEscaped());return;}
            const auto canonical=QFileInfo(path).canonicalFilePath();
            auto *item=libraries->findItems(canonical,Qt::MatchExactly).value(0,nullptr);
            if(!item)item=new QListWidgetItem(canonical,libraries);
            item->setCheckState(Qt::Checked);item->setToolTip(canonical.toHtmlEscaped());
            libraries->setCurrentItem(item);
        });
        connect(remove,&QPushButton::clicked,this,[this,inspect]{delete libraries->takeItem(libraries->currentRow());inspect();});
        connect(libraries->model(),&QAbstractItemModel::modelReset,this,inspect);
        remove->setEnabled(false);
        noResults=new QLabel(tr("No preferences match your search."),content);noResults->setObjectName("preferences-no-results");noResults->setWordWrap(true);pages->addWidget(noResults);pages->addStretch();
        status=new QLabel(this);status->setObjectName("preferences-status");status->setWordWrap(true);root->addWidget(status);
        auto *footer=new QHBoxLayout;auto *resetSection=new QPushButton(tr("Reset section"),this);resetSection->setObjectName("preferences-reset-section");resetSection->setToolTip(tr("Clear search to reset one section."));connect(search,&QLineEdit::textChanged,resetSection,[resetSection](const QString &text){resetSection->setEnabled(text.trimmed().isEmpty());});auto *resetAll=new QPushButton(tr("Restore defaults"),this);resetAll->setObjectName("preferences-reset-all");footer->addWidget(resetSection);footer->addWidget(resetAll);footer->addStretch();
        buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Apply|QDialogButtonBox::Cancel,this);
        // Keep Qt's platform order and keyboard roles, without the obsolete
        // traffic-light pixmaps supplied by some desktop styles.
        for(auto *button:buttons->buttons())button->setIcon({});
        footer->addWidget(buttons);root->addLayout(footer);
        connect(categories,&QListWidget::currentRowChanged,this,[this]{search->clear();filter();});connect(search,&QLineEdit::textChanged,this,[this]{filter();});categories->setCurrentRow(parent && parent->property("openControls").toBool()?keys:0);
        connect(theme,&QComboBox::currentIndexChanged,this,[this]{prefs.applyTheme(theme->currentData().toString());});
        connect(resetSection,&QPushButton::clicked,this,[this,keys,library]{reset(categories->currentRow(),keys,library);});connect(resetAll,&QPushButton::clicked,this,[this,keys,library]{for(int i=0;i<groups.size();++i)reset(i,keys,library);});
        connect(buttons->button(QDialogButtonBox::Apply),&QPushButton::clicked,this,[this]{save();});connect(buttons,&QDialogButtonBox::accepted,this,[this]{if(save())accept();});connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
        validate();search->setFocus();
    }
    ~PreferencesDialog(){prefs.applyTheme(originalTheme);}
private:
    void warningRow(QWidget *row,std::initializer_list<ShortcutCell *> fields){
        auto *note=new QLabel(row);
        note->setObjectName("key-conflict");note->setTextFormat(Qt::PlainText);
        note->setWordWrap(true);note->hide();
        if(fields.size()==2){
            note->setMinimumWidth(pairWidth);note->setAlignment(Qt::AlignCenter);
            note->setContentsMargins(keyGap,0,resetWidth+keyGap,0);
        }
        static_cast<QFormLayout *>(row->layout())->setWidget(1,QFormLayout::FieldRole,note);
        for(auto *field:fields)keyWarnings.insert(field,note);
    }
    bool modified(QAction *action) const {
        const auto defaults=action->property("factoryShortcuts").toStringList();
        return shortcuts.value(action)->keySequence()!=QKeySequence(defaults.value(0),QKeySequence::PortableText) ||
               alternates.value(action)->keySequence()!=QKeySequence(defaults.value(1),QKeySequence::PortableText);
    }
    void filter() {
        const auto query=search->text().simplified().toCaseFolded();
        int matches=0,commands=0;
        for(int i=0;i<groups.size();++i) {
            auto &g=groups[i];
            const bool controls=g.widget->objectName()=="controls-page";
            const bool entire=query.isEmpty() || g.title.toCaseFolded().contains(query);
            bool any=query.isEmpty()?categories->currentRow()==i:entire;
            for(auto &r:g.rows) {
                bool hit=entire || r.words.contains(query) ||
                         (controls && r.get().toString().toCaseFolded().contains(query));
                if(auto *a=commandsByRow.value(r.widget)) {
                    const bool bound=!shortcuts.value(a)->keySequence().isEmpty() ||
                                     !alternates.value(a)->keySequence().isEmpty();
                    switch(assignment->currentIndex()) {
                    case 1:hit&=bound;break;
                    case 2:
                        // A rejected assignment is not bound. Keep its row
                        // and the inline warning in place until corrected.
                        hit&=!bound || (modified(a) && (invalidKeys.contains(shortcuts.value(a)) ||
                                                        invalidKeys.contains(alternates.value(a))));
                        break;
                    case 3:hit&=modified(a);break;
                    default:break;
                    }
                    if(hit)++commands;
                }
                r.widget->setVisible(hit);
                if(hit && !query.isEmpty())any=true;
            }
            if(controls) {
                const auto gestureHit=guide->text().toCaseFolded().contains(query) ||
                    gestureNotes->text().toCaseFolded().contains(query);
                if(!query.isEmpty() && (gestureHit || (assignment->currentIndex() && categories->currentRow()==i)))any=true;
                guide->setVisible(entire || gestureHit);
                gestureNotes->setVisible((entire && guide->isChecked()) || (!query.isEmpty() && gestureHit));
                keyHeader->setVisible(entire || commands || assignment->currentIndex());
                emptyBindings->setVisible(!commands && (entire || assignment->currentIndex()));
            }
            g.widget->setVisible(any);
            if(any)++matches;
        }
        noResults->setVisible(matches==0);
        if(!invalidKeys.isEmpty())validate();
        if(auto *scroll=findChild<QScrollArea *>("preferences-content"))
            if(!query.isEmpty() || categories->currentRow()!=2)scroll->verticalScrollBar()->setValue(0);
    }
    void resetAxes(){
        for(int i=0;i<3;++i)axisEdits[i]->resetTo(QKeySequence(QStringLiteral("XYZ").mid(i,1)));
    }
    void reset(int index,int keys,int library){if(index<0||index>=groups.size())return;for(auto &r:groups[index].rows)if(!r.key.isEmpty())r.set(preferenceDefaults().value(r.key));if(index==0){theme->setCurrentIndex(0);language->setCurrentIndex(0);}if(index==keys){resetAxes();findChild<QComboBox *>("controls-camera")->setCurrentIndex(1);}if(index==keys)for(auto i=shortcuts.begin();i!=shortcuts.end();++i){
        const auto defaults=i.key()->property("factoryShortcuts").toStringList();
        i.value()->resetTo(QKeySequence(defaults.value(0),QKeySequence::PortableText));
        alternates[i.key()]->resetTo(QKeySequence(defaults.value(1),QKeySequence::PortableText));
    }if(index==library)libraries->clear();validate();filter();}
    struct Issue {QString message;ShortcutCell *first=nullptr,*second=nullptr;};
    Issue problem() const {
        struct Binding {QAction *action;QKeySequence key;ShortcutCell *field;};
        QList<Binding> values;
        for(auto i=shortcuts.begin();i!=shortcuts.end();++i){
            const auto primary=i.value()->keySequence(),alternate=alternates.value(i.key())->keySequence();
            if(!primary.isEmpty() && !alternate.isEmpty() &&
               (primary.matches(alternate)!=QKeySequence::NoMatch || alternate.matches(primary)!=QKeySequence::NoMatch))
                return {tr("Shortcut conflict: %1 / %2").arg(i.key()->text(),shortcutText(alternate)),
                        i.value(),alternates.value(i.key())};
            values.append({i.key(),primary,i.value()});values.append({i.key(),alternate,alternates.value(i.key())});
        }
        if(parentWidget())for(auto *a:parentWidget()->findChildren<QAction *>())if(!shortcuts.contains(a)&&!a->shortcut().isEmpty())for(const auto &sequence:a->shortcuts())values.append({a,sequence,nullptr});
        for(int i=0;i<3;++i) {
            const auto seq=axisEdits[i]->keySequence();
            if(seq.count()!=1 || seq[0].keyboardModifiers() || seq[0].key()<Qt::Key_A || seq[0].key()>Qt::Key_Z)
                return {tr("Use a single letter A–Z for each movement axis."),axisEdits[i]};
            for(int j=0;j<i;++j)if(axisEdits[j]->keySequence()==seq)
                return {tr("Shortcut conflict: %1 / %2").arg(axisEdits[j]->accessibleName(),axisEdits[i]->accessibleName()),axisEdits[j],axisEdits[i]};
            for(const auto &[action,binding,field]:values)if(!binding.isEmpty() && seq.matches(binding)!=QKeySequence::NoMatch)
                return {tr("Shortcut conflict: %1 / %2").arg(axisEdits[i]->accessibleName(),action->text()),axisEdits[i],field};
        }
        for(const auto &[a,seq,field]:values)if(!seq.isEmpty()){
            if(!shortcuts.contains(a) || a->property("factoryShortcuts").toStringList().contains(seq.toString(QKeySequence::PortableText)))continue;
            const auto chord=seq[0];
            if((!chord.keyboardModifiers() && (chord.key()==Qt::Key_Escape || chord.key()==Qt::Key_Enter ||
                chord.key()==Qt::Key_Return || chord.key()==Qt::Key_Tab || chord.key()==Qt::Key_Backtab)) ||
                (chord.key()==Qt::Key_F4 && chord.keyboardModifiers()==Qt::AltModifier))
                return {tr("Reserved shortcut %1").arg(shortcutText(seq)),field};
        }
        for(int i=0;i<values.size();++i)for(int j=i+1;j<values.size();++j){
            const auto &[a,first,left]=values.at(i);const auto &[b,second,right]=values.at(j);
            if(a==b || first.isEmpty() || second.isEmpty())continue;
            if(first.matches(second)==QKeySequence::NoMatch && second.matches(first)==QKeySequence::NoMatch)continue;
            if(first==QKeySequence("G") && first==second &&
               ((a->objectName()=="grab-selection" && b->objectName()=="draw-profile") ||
                (b->objectName()=="grab-selection" && a->objectName()=="draw-profile")))continue;
            return {tr("Shortcut conflict: %1 / %2").arg(QString(a->text()).remove('&'),QString(b->text()).remove('&')),left,right};
        }
        for(const auto &g:groups)for(const auto &r:g.rows){if(r.key=="render/fileName"){const auto name=r.get().toString();if(name.isEmpty()||QFileInfo(name).fileName()!=name||!name.endsWith(".png",Qt::CaseInsensitive))return {tr("Use a PNG file name without folders.")};}if(r.key=="render/outputDirectory"){const auto path=r.get().toString();if(!path.isEmpty()&&(!QFileInfo(path).isDir()||!QFileInfo(path).isWritable()))return {tr("Choose an existing writable output folder.")};}}
        return {};
    }
    void validate(ShortcutCell *changed=nullptr){
        if(!buttons)return;
        const auto error=problem();
        for(auto *key:std::as_const(invalidKeys)){
            key->warn({});keyWarnings.value(key)->hide();
        }
        invalidKeys.clear();
        QLabel *nearby=nullptr;
        for(auto *key:{error.first,error.second})if(key){
            key->warn(error.message);invalidKeys.append(key);
            if(key->isVisibleTo(this) && (!nearby || key==changed || (!changed && key->hasFocus())))nearby=keyWarnings.value(key);
        }
        if(nearby){nearby->setText(error.message);nearby->show();}
        status->setText(nearby?QString():error.message);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(error.message.isEmpty());
        buttons->button(QDialogButtonBox::Apply)->setEnabled(error.message.isEmpty());
    }
    bool save(){if(!problem().message.isEmpty()){validate();return false;}QSettings s;for(const auto &g:groups)for(const auto &r:g.rows)if(!r.key.isEmpty())s.setValue("preferences/"+r.key,r.get());for(auto i=shortcuts.begin();i!=shortcuts.end();++i){const auto key="preferences/shortcuts/"+i.key()->objectName();const auto value=i.value()->keySequence().toString(QKeySequence::PortableText);const auto second=alternates[i.key()]->keySequence().toString(QKeySequence::PortableText);
        const auto defaults=i.key()->property("factoryShortcuts").toStringList();
        if(value==defaults.value(0) && second==defaults.value(1)){s.remove(key);s.remove(key+"-alt");}
        else{s.setValue(key,value);s.setValue(key+"-alt",second);}}
        for(int i=0;i<3;++i) {
            const auto key=QStringLiteral("preferences/controls/axis")+QStringLiteral("XYZ").at(i);
            s.setValue(key,axisEdits[i]->keySequence().toString(QKeySequence::PortableText));
        }
        QStringList manifests,disabled;
        for(int i=0;i<libraries->count();++i){
            const auto *entry=libraries->item(i);
            manifests.append(entry->text());
            if(entry->checkState()!=Qt::Checked)disabled.append(entry->text());
        }
        s.setValue("catalog/manifests",manifests);s.setValue("catalog/disabled",disabled);s.sync();if(s.status()!=QSettings::NoError||!prefs.save(theme->currentData().toString(),language->currentData().toString())){status->setText(tr("Could not save preferences."));return false;}originalTheme=prefs.theme();status->setText(tr("Preferences saved. Language changes apply after restart."));return true;}
};
}
void showGeneralPreferences(UiPreferences &preferences,QWidget *parent){PreferencesDialog dialog(preferences,parent);dialog.exec();}
}
