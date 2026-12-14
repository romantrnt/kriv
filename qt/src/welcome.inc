// SPDX-License-Identifier: MIT
// Keep paths in this user's settings only. Never put them in a document.
static void rememberProject(const QString &path) {
    if(path.isEmpty() || path.startsWith(":/") || !path.endsWith(".kriv",Qt::CaseInsensitive))return;
    QSettings prefs;
    auto files=prefs.value("recent/documents").toStringList();
    const auto full=QFileInfo(path).absoluteFilePath();
    files.removeAll(full);files.prepend(full);
    while(files.size()>8)files.removeLast();
    prefs.setValue("recent/documents",files);
}

// All painting and input stay in the main window. A platform popup can lose
// its grab as the compositor activates the editor, and can replay a click on
// the scene below it. This child owns the entire dismissing gesture instead.
class WelcomeLayer final : public QWidget {
    QWidget *const m_sheet=new QWidget(this);
    QWidget *const m_commands=new QWidget(m_sheet);
    QGridLayout *const m_rows=new QGridLayout(m_commands);
    QPixmap m_photo{":/assets/branding/anomalous-move.jpg"};
    QList<QToolButton *> m_buttons;
    QPointer<QWidget> m_canvas;
    bool m_dismissing=false;
public:
    WelcomeLayer(QWidget *host,QWidget *canvas):QWidget(host),m_canvas(canvas) {
        setObjectName("welcome-layer");
        setAttribute(Qt::WA_NoMousePropagation);
        m_sheet->setObjectName("welcome");
        m_sheet->setAccessibleName(Window::tr("Welcome"));
        m_sheet->setAccessibleDescription(Window::tr("Click outside or press Esc to return to the editor."));
        m_rows->setContentsMargins(12,12,12,12);
        m_rows->setHorizontalSpacing(20);
        m_rows->setVerticalSpacing(2);
        m_rows->setColumnStretch(0,4);
        m_rows->setColumnStretch(1,5);
        auto heading=[this](int column,const QString &title){
            auto *label=new QLabel(title,m_commands);
            label->setProperty("welcomeHeading",true);
            m_rows->addWidget(label,0,column);
        };
        heading(0,Window::tr("Start"));
        heading(1,Window::tr("Recent projects"));
        host->installEventFilter(this);
    }

    QToolButton *addEntry(int row,int column,QString id,QString icon,QString title) {
        auto *b=new QToolButton(m_commands);
        b->setObjectName("welcome-"+id);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setIcon(outlineIcon(icon));
        b->setIconSize({17,17});
        b->setText(title);
        b->setFocusPolicy(Qt::StrongFocus);
        b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        b->installEventFilter(this);
        m_buttons.append(b);
        m_rows->addWidget(b,row,column);
        return b;
    }
    void present(){
        if(!m_rows->itemAtPosition(1,1)){
            auto *empty=new QLabel(Window::tr("Saved projects will appear here."),m_commands);
            empty->setObjectName("welcome-empty");
            empty->setWordWrap(true);
            m_rows->addWidget(empty,1,1);
        }
        setGeometry(parentWidget()->rect());
        show();
        raise();
        m_buttons.first()->setFocus(Qt::OtherFocusReason);
    }
    void dismiss(){
        hide();
        if(m_canvas)m_canvas->setFocus(Qt::OtherFocusReason);
        deleteLater();
    }
protected:
    void resizeEvent(QResizeEvent *) override {
        // The brand image gives up space first. Never shrink the command
        // rows, or measure the card against an unrelated monitor's geometry.
        const int h=m_rows->sizeHint().height();
        const int room=qMax(0,height()-h-84);
        const int ideal=qBound(464,2*room,600);
        const int w=qMin(width()-32,qMax(ideal,m_rows->minimumSize().width()));
        const int banner=qMin(room,w/2);
        m_sheet->setGeometry((width()-w)/2,(height()-h-banner)/2,w,h+banner);
        m_commands->setGeometry(0,banner,w,h);
        m_rows->activate();
        for(auto *b:m_buttons){
            if(b->property("recentTitle").isNull())continue;
            auto title=b->fontMetrics().elidedText(b->property("recentTitle").toString(),Qt::ElideMiddle,
                                                    qMax(0,b->width()-b->iconSize().width()-28));
            b->setText(title.replace("&","&&"));
        }
    }
    void paintEvent(QPaintEvent *) override {
        if(m_dismissing)return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF card=m_sheet->geometry();
        QPainterPath edge;
        const qreal line=1./devicePixelRatioF(),half=line/2;
        edge.addRoundedRect(card.adjusted(half,half,-half,-half),7,7);
        p.save();
        p.setClipPath(edge);
        p.fillRect(card,palette().window());
        const QRectF art(card.topLeft(),QSizeF(card.width(),m_commands->y()));
        if(!art.isEmpty()){
            const qreal h=m_photo.width()*art.height()/art.width();
            const QRectF crop(0,qMin(m_photo.height()*.18,(m_photo.height()-h)*.5),m_photo.width(),h);
            p.drawPixmap(art,m_photo,crop);
            QLinearGradient shade(art.topLeft(),art.bottomLeft());
            shade.setColorAt(0,QColor(0,0,0,137));
            shade.setColorAt(.34,Qt::transparent);
            shade.setColorAt(.70,Qt::transparent);
            shade.setColorAt(1,QColor(0,0,0,125));
            p.fillRect(art,shade);
            p.setPen(Qt::white);
            const auto bounds=art.adjusted(18,11,-18,-12);
            QFont brand=font();brand.setPointSize(22);brand.setBold(true);
            p.setFont(brand);
            p.drawText(bounds,Qt::AlignTop|Qt::AlignLeft,"kriv");
            p.setFont(font());
            p.drawText(bounds.adjusted(0,5,0,0),Qt::AlignTop|Qt::AlignRight,QApplication::applicationVersion());
            if(art.height()>90)
                p.drawText(bounds,Qt::AlignBottom|Qt::AlignLeft,Window::tr("Anomalous Move"));
        }
        p.restore();
        p.setPen(QPen(QColor(0,0,0,118),line));
        p.drawPath(edge);
    }
    bool eventFilter(QObject *obj,QEvent *event) override {
        if(obj==parentWidget()){
            if(event->type()==QEvent::Resize)setGeometry(parentWidget()->rect());
            if(event->type()==QEvent::WindowDeactivate && m_dismissing)dismiss();
            return false;
        }
        if(event->type()==QEvent::ShortcutOverride){
            // Keep move, paint, delete and render shortcuts off the covered
            // document. Only the three file commands below can pass through.
            event->accept();return true;
        }
        if(event->type()!=QEvent::KeyPress)return false;
        auto *key=static_cast<QKeyEvent *>(event);
        const int code=key->key();
        if(code==Qt::Key_Escape){dismiss();return true;}
        auto *button=static_cast<QToolButton *>(obj);
        if(code==Qt::Key_Left || code==Qt::Key_Right || code==Qt::Key_Up || code==Qt::Key_Down){
            int row,col,rowSpan,colSpan;
            m_rows->getItemPosition(m_rows->indexOf(button),&row,&col,&rowSpan,&colSpan);
            if(code==Qt::Key_Left || code==Qt::Key_Right)col=code==Qt::Key_Left?0:1;
            else row+=code==Qt::Key_Up?-1:1;
            if(auto *entry=m_rows->itemAtPosition(row,col))
                if(auto *next=qobject_cast<QToolButton *>(entry->widget()))next->setFocus(Qt::TabFocusReason);
            return true;
        }
        if(code==Qt::Key_Tab || code==Qt::Key_Backtab){
            const bool back=code==Qt::Key_Backtab || key->modifiers().testFlag(Qt::ShiftModifier);
            const int count=m_buttons.size();
            const int next=(m_buttons.indexOf(button)+(back?-1:1)+count)%count;
            m_buttons[next]->setFocus(back?Qt::BacktabFocusReason:Qt::TabFocusReason);
            return true;
        }
        if(code==Qt::Key_Return || code==Qt::Key_Enter){
            if(!key->isAutoRepeat())button->click();
            return true;
        }
        for(auto id:{"file-open","new-project","file-quit"}){
            auto *action=parentWidget()->findChild<QAction *>(id);
            if(action && action->isEnabled() && action->shortcuts().contains(QKeySequence(key->keyCombination()))){
                dismiss();
                QTimer::singleShot(0,action,&QAction::trigger);
                return true;
            }
        }
        return false;
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(!m_sheet->geometry().contains(event->position().toPoint())){
            m_dismissing=true;
            m_sheet->hide();
            update();
        }
        event->accept();
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if(m_dismissing && !event->buttons())dismiss();
        event->accept();
    }
    void wheelEvent(QWheelEvent *event) override {event->accept();}
    void contextMenuEvent(QContextMenuEvent *event) override {event->accept();}
};

void Window::showWelcome() {
    if(!userPreference("interface/welcome").toBool() || m_document.dirty() || !m_document.path().isEmpty() ||
       QApplication::activeModalWidget() || findChild<QWidget *>("welcome-layer"))return;
    auto *layer=new WelcomeLayer(this,m_mode==ViewMode::Plan?static_cast<QWidget *>(m_plan):m_viewport);
    auto action=[this,layer](int row,int column,QString id,QString icon,QString title,auto fn){
        auto *b=layer->addEntry(row,column,id,icon,title);
        connect(b,&QToolButton::clicked,layer,[this,layer,fn]{layer->dismiss();QTimer::singleShot(0,this,fn);});
        return b;
    };
    action(1,0,"arrange","armchair",tr("Arrange furniture"),[this]{
        showWorkbench();findChild<QAction *>("placement-policy")->setChecked(true);
        m_viewport->setWallMode(Viewport::ByAngle);setViewMode(ViewMode::Rendered);m_viewport->fit();
    });
    action(2,0,"new","polygon",tr("Start drawing…"),[this]{newProject();})->setToolTip(tr("Create new project"));
    action(3,0,"open","folder-open",tr("Open file…"),[this]{openDialog();});
    int count=0;
    for(const auto &path:QSettings().value("recent/documents").toStringList()){
        if(count>=4)break;
        const QFileInfo f(path);
        if(!f.isFile() || !f.isReadable())continue;
        ++count;
        auto *b=action(count,1,QString::number(count),"file-3d",{},[this,path]{openPath(path);});
        b->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        b->setProperty("recentTitle",f.completeBaseName());
        b->setToolTip(path.toHtmlEscaped());
        b->setAccessibleName(f.fileName());
    }
    layer->present();
}
