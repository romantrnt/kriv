// SPDX-License-Identifier: MIT
// Use the actual native chrome, including the menu's right-hand corner
// widget, and a complete composited window rather than a QTabBar alone.
static void exerciseEditorEdges(Window &w,const QDir &out) {
    auto check=[](bool ok,const char *why){if(!ok)throw std::runtime_error(why);};
    auto *head=w.findChild<QWidget *>("editor-header-group");
    auto *tabs=w.findChild<QTabWidget *>("properties-tabs");
    auto *shell=w.findChild<QWidget *>("inspector-shell");
    auto *scene=w.findChild<QTreeWidget *>("scene-tree");
    auto *commands=w.menuBar()->cornerWidget(Qt::TopRightCorner);
    check(head && tabs && shell && scene && commands,"editor surfaces are present");
    auto host=[](QWidget *child)->QDockWidget *{
        while(child && !qobject_cast<QDockWidget *>(child))child=child->parentWidget();
        return qobject_cast<QDockWidget *>(child);
    };
    auto *upper=host(scene),*lower=host(shell);
    check(upper && lower,"right editors are docked");
    w.setViewMode(ViewMode::Solid);
    auto &prefs=UiPreferences::instance();
    for(const auto *theme:{"light","graphite"}){
        prefs.applyTheme(theme);
        for(const QSize &extent:{QSize(1440,900),QSize(1260,820),QSize(816,680)}){
            w.resize(extent);
            QTest::qWait(200);
            auto *rail=tabs->tabBar();
            const auto shot=w.grab().toImage();
            const qreal dpr=shot.devicePixelRatio();
            const auto name=QString("edges-%1-%2-%3.png").arg(theme).arg(w.width()).arg(qRound(100*dpr));
            check(shot.save(out.filePath(name)),"editor edge capture");
            auto *shelf=w.libraryDock();
            auto *caption=shelf->titleBarWidget()->findChild<QLabel *>();
            auto *open=shelf->findChild<QToolButton *>("catalog-add-library");
            auto *browse=shelf->findChild<QToolButton *>("catalog-browse");
            auto *grid=shelf->findChild<QToolButton *>("catalog-tiles");
            check(caption && caption->isVisible() && caption->text()==shelf->windowTitle() &&
                  open && open->isVisible() && browse && browse->isVisible() && grid && grid->isVisible() &&
                  browse->mapTo(shelf,QPoint()).x()==grid->mapTo(shelf,QPoint()).x(),
                  "readable Library title and aligned, reachable shelf actions");
            const int top=head->mapTo(&w,QPoint()).y(),end=w.statusBar()->y();
            const int middle=upper->y()+upper->height();
            const int available=top-commands->mapTo(&w,QPoint(0,commands->height())).y();
            qInfo()<<"Editor surfaces"<<name<<w.size()<<"gaps"<<available<<lower->y()-middle
                   <<"toolbar"<<commands->geometry()<<"menu"<<w.menuBar()->geometry()
                   <<"corner"<<lower->geometry()<<"status"<<end;
            check(w.size()==extent && head->height()==30 && top==upper->y() &&
                  available>=editor::divider && lower->y()-middle==editor::divider &&
                  lower->geometry().bottom()+1==end,"consistent editor and status spacing");
            for(const char *id:{"editor-kind","placement-mode","wall-visibility"}) {
                auto *selector=head->findChild<QComboBox *>(id);
                check(selector && selector->isVisible() && selector->width()>=selector->sizeHint().width() &&
                      selector->geometry().right()<selector->parentWidget()->width(),
                      "compact and expanded header controls fill their own slots after theme or width changes");
            }
            const int seam=editor::gutter(w.palette()).red();
            auto tone=[&](int x,int y){
                return qGray(shot.pixel(qFloor((x+.5)*dpr),qFloor((y+.5)*dpr)));
            };
            auto gap=[&](int x,int y,int right){
                for(int dy=1;dy<editor::divider-1;++dy)
                    for(int i=x;i<right;++i)if(qAbs(tone(i,y+dy)-seam)>2)return false;
                return true;
            };
            // QMenuBar centres its native corner controls by their size hint.
            // The bottom of that widget can sit above the painted bar edge.
            // Count the actual full-width strip, with a row on either side.
            auto paintedSeam=[&](int y){
                for(int x=0;x<w.width();++x)if(tone(x,y)!=seam)return false;
                return true;
            };
            check(!paintedSeam(top-editor::divider-1) && !paintedSeam(top),
                  "no extra separator row above or below the editor gutter");
            for(int y=top-editor::divider;y<top;++y)
                check(paintedSeam(y),"exact full-width gutter without toolbar overlap");
            check(gap(0,end,w.width()) &&
                  gap(lower->x(),middle,w.width()),"gutter continues beneath both title bars and both editors");
            const int x=lower->x(),y=lower->y();
            const auto cap=rail->mapTo(&w,rail->tabRect(2).bottomLeft());
            const int face=tone(x+9,end-10);
            check(qAbs(tone(x,y)-seam)<=2 && qAbs(tone(x,end-1)-seam)<=2 &&
                  qAbs(face-seam)>6 && qAbs(tone(x+2,cap.y()+4)-face)<=2 &&
                  qAbs(tone(x+2,end-12)-face)<=2,
                  "right dock returns to one surface under Light, with both outside corners eased");
        }
    }
}
static void runEditorEdges(const QDir &out){
    for(const auto *scale:{"1","1.25"}){
        QTemporaryDir tmp;
        if(!tmp.isValid())throw std::runtime_error("cannot create editor appearance profile");
        QProcess child;auto env=QProcessEnvironment::systemEnvironment();
        env.remove("KRIV_MOTION_QA");env.insert("KRIV_EDGE_QA","1");
        env.insert("QT_SCALE_FACTOR",scale);env.insert("XDG_CONFIG_HOME",tmp.path());
        QSettings prefs(tmp.filePath("kriv/kriv.conf"),QSettings::IniFormat);
        prefs.setValue("interface/language","en");prefs.sync();
        child.setProcessEnvironment(env);child.setProcessChannelMode(QProcess::ForwardedChannels);
        child.start(QCoreApplication::applicationFilePath(),QStringList{"--verify-workspace",out.absolutePath()});
        if(!child.waitForFinished(45000) || child.exitStatus()!=QProcess::NormalExit || child.exitCode()!=0)
            throw std::runtime_error("editor surface layout at native and fractional scale");
    }
}
