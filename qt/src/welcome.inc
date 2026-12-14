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
class ArrivalStill final:public QWidget {
    QPixmap photo{":/assets/branding/anomalous-move.jpg"};
public:
    using QWidget::QWidget;
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::SmoothPixmapTransform);p.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;clip.addRoundedRect(QRectF(rect()),7,7);p.setClipPath(clip);
        auto area=photo.size().scaled(size(),Qt::KeepAspectRatioByExpanding);
        p.drawPixmap(QRect(QPoint((width()-area.width())/2,(height()-area.height())/2),area),photo);
        QLinearGradient shade(0,height()-85,0,height());shade.setColorAt(0,Qt::transparent);
        shade.setColorAt(1,QColor(12,9,6,198));p.fillRect(rect(),shade);
        auto f=font();f.setPointSizeF(11.5);f.setWeight(QFont::DemiBold);p.setFont(f);p.setPen(Qt::white);
        p.drawText(rect().adjusted(16,0,-12,-14),Qt::AlignLeft|Qt::AlignBottom,Window::tr("Anomalous Move"));
    }
};
class WelcomePanel final:public QDialog {
public:
    WelcomePanel(QWidget *parent,Qt::WindowFlags flags):QDialog(parent,flags) {
        // On composited surfaces let Qt draw a single antialiased boundary.
        // X11 also runs without a compositor, including the native CI fixture.
        if(QGuiApplication::platformName()!="xcb")setAttribute(Qt::WA_TranslucentBackground);
    }
    void resizeEvent(QResizeEvent *event) override {
        QDialog::resizeEvent(event);
        if(!testAttribute(Qt::WA_TranslucentBackground))setMask(editor::popupShape(size(),10));
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if(!testAttribute(Qt::WA_TranslucentBackground))p.fillRect(rect(),qApp->palette().window());
        p.setBrush(qApp->palette().window());
        p.setPen(QPen(qApp->palette().mid(),1));
        p.drawRoundedRect(QRectF(rect()).adjusted(.5,.5,-.5,-.5),9.5,9.5);
    }
    void keyPressEvent(QKeyEvent *event) override {
        if(event->modifiers()==Qt::NoModifier &&
           (event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter)) {
            if(auto *button=qobject_cast<QToolButton *>(focusWidget());button && button->isEnabled()){
                event->accept();button->click();return;
            }
        }
        QDialog::keyPressEvent(event);
    }
    void mousePressEvent(QMouseEvent *event) override {
        if(!rect().contains(event->position().toPoint())){event->accept();reject();return;}
        QDialog::mousePressEvent(event);
    }
};
void Window::showWelcome() {
    if(!userPreference("interface/welcome").toBool() || m_document.dirty() || !m_document.path().isEmpty() ||
       QApplication::activeModalWidget() || findChild<QDialog *>("welcome"))return;
    // A native Qt popup: outside click and Esc both dismiss it.
    auto *box=new WelcomePanel(this,Qt::Popup|Qt::FramelessWindowHint);
    box->setObjectName("welcome");box->setWindowTitle(tr("Welcome"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    const auto available=screen()->availableGeometry();
    const int w=qMin(816,available.width()-24);
    auto *row=new QHBoxLayout(box);row->setContentsMargins(10,10,10,10);row->setSpacing(0);
    auto *art=new ArrivalStill(box);art->setAccessibleName(tr("Anomalous Move"));row->addWidget(art,1);
    if(w<575)art->hide();
    auto *side=new QWidget(box);row->addWidget(side);side->setFixedWidth(qMin(w-20,318));
    auto *column=new QVBoxLayout(side);column->setContentsMargins(20,4,10,6);column->setSpacing(6);
    auto *heading=new QHBoxLayout;
    auto *brand=new QLabel("kriv",side);brand->setObjectName("welcome-brand");
    auto face=brand->font();face.setPointSize(24);face.setBold(true);brand->setFont(face);
    heading->addWidget(brand);heading->addWidget(new QLabel(QApplication::applicationVersion(),side));heading->addStretch();
    auto *close=new QToolButton(side);close->setText(QString::fromUtf8("×"));close->setAccessibleName(tr("Close"));
    close->setToolTip(tr("Close")+"   Esc");heading->addWidget(close);connect(close,&QToolButton::clicked,box,&QDialog::reject);
    column->addLayout(heading);column->addSpacing(9);
    auto action=[this,box,side,column](QString id,QString icon,QString title,auto fn){
        auto *b=new QToolButton(side);b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);b->setMinimumHeight(32);
        b->setObjectName("welcome-"+id);b->setText(title);b->setIcon(outlineIcon(icon));b->setIconSize({18,18});
        column->addWidget(b);
        connect(b,&QToolButton::clicked,box,[this,box,fn]{box->accept();QTimer::singleShot(0,this,fn);});
        return b;
    };
    auto *arrange=action("arrange","armchair",tr("Arrange furniture"),[this]{
        showWorkbench();findChild<QAction *>("placement-policy")->setChecked(true);
        m_viewport->setWallMode(Viewport::ByAngle);setViewMode(ViewMode::Rendered);m_viewport->fit();
    });
    auto *draw=action("new","polygon",tr("Start drawing…"),[this]{newProject();});
    draw->setToolTip(tr("Create new project"));
    action("open","folder-open",tr("Open file…"),[this]{openDialog();});
    column->addSpacing(6);
    auto *recent=new QLabel(tr("Recent projects"),side);
    recent->setProperty("sectionHeading",true);column->addWidget(recent);
    int count=0;
    for(const auto &path:QSettings().value("recent/documents").toStringList()){
        if(count>=4 || (height()<530 && count>=2))break;
        const QFileInfo f(path);
        if(!f.isFile() || !f.isReadable())continue;
        auto title=side->fontMetrics().elidedText(f.completeBaseName(),Qt::ElideMiddle,side->width()-86);
        auto *b=action(QString::number(++count),"file-3d",title.replace("&","&&"),[this,path]{openPath(path);});
        b->setMinimumHeight(24);b->setToolTip(path.toHtmlEscaped());b->setAccessibleName(f.fileName());
    }
    if(!count){auto *empty=new QLabel(tr("Saved projects will appear here."),side);empty->setWordWrap(true);column->addWidget(empty);}
    column->addStretch(1);
    auto *show=new QCheckBox(tr("Show at startup"),side);show->setChecked(true);
    connect(show,&QCheckBox::toggled,box,[](bool on){QSettings().setValue("preferences/interface/welcome",on);});
    column->addWidget(show);
    box->resize(w,qMin(423,available.height()-24));
    const auto center=mapToGlobal(rect().center());auto at=center-QPoint(box->width()/2,box->height()/2);
    at.setX(qBound(available.left(),at.x(),qMax(available.left(),available.right()-box->width())));
    at.setY(qBound(available.top(),at.y(),qMax(available.top(),available.bottom()-box->height())));
    box->move(at);box->show();box->raise();arrange->setFocus(Qt::OtherFocusReason);
}
