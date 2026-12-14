// SPDX-License-Identifier: MIT
// Native smoke test in clean, isolated app processes. Only the synthetic
// woven chair fixture is used. No user's model shelf is opened or modified.
namespace {
void requireStudio(bool ok,const char *message){
    if(!ok)throw std::runtime_error(message);
    qInfo().noquote()<<"PASS"<<message;
}
QByteArray studioBytes(const QString &path){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly))throw std::runtime_error("unreadable studio fixture");
    return f.readAll();
}
void runStudioProcesses(const QDir &out){
    QTemporaryDir tmp;
    requireStudio(tmp.isValid(),"isolated model shelf");
    const auto manifest=tmp.filePath("chairs.json");
    const auto chair=tmp.filePath("chair.glb");
    requireStudio(QFile::copy(":/assets/woven-chair.glb",chair),"synthetic chair available");
    const auto source=studioBytes(chair);
    const auto checksum=QString::fromLatin1(QCryptographicHash::hash(source,QCryptographicHash::Sha256).toHex());
    QJsonObject item{{"name","Woven chair"},{"id","woven"},{"category","Seating"},{"root",0},
                     {"file","chair.glb"},{"metresPerUnit",1},{"sha256",checksum},{"tags",QJsonArray{"indigo"}}};
    const auto original=QJsonDocument(QJsonObject{{"schema","kriv.asset-library"},{"version",1},
        {"name","Material studies"},{"assets",QJsonArray{item}}}).toJson();
    QFile index(manifest);
    requireStudio(index.open(QIODevice::WriteOnly) && index.write(original)==original.size(),"write fixture catalogue");
    index.close();
    QSettings settings(tmp.filePath("config/kriv/kriv.conf"),QSettings::IniFormat);
    settings.setValue("interface/language","en");settings.setValue("interface/theme","graphite");
    settings.setValue("catalog/manifests",QStringList{manifest});settings.sync();
    requireStudio(settings.status()==QSettings::NoError,"isolated library settings");
    for(const auto *mode:{"edit","reopen","restore-drops"}){
        QProcess child;
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("KRIV_MOTION_QA");
        env.insert("XDG_CONFIG_HOME",tmp.filePath("config"));
        env.insert("XDG_DATA_HOME",tmp.filePath("data"));
        env.insert("XDG_CACHE_HOME",tmp.filePath("cache"));
        env.insert("KRIV_LIBRARY_QA",mode);
        env.insert("KRIV_LIBRARY_QA_MANIFEST",manifest);
        child.setProcessEnvironment(env);child.setProcessChannelMode(QProcess::ForwardedChannels);
        child.start(QCoreApplication::applicationFilePath(),QStringList{"--verify-workspace",out.absolutePath()});
        requireStudio(child.waitForFinished(35000) && child.exitStatus()==QProcess::NormalExit && child.exitCode()==0,
                      "packaged library flow completed in an independent process");
        requireStudio(source==studioBytes(chair) && original==studioBytes(manifest),
                      "original library and chair are byte-for-byte untouched");
    }
}

void exerciseLibrary(Window &window,const QDir &out){
    requireStudio(qEnvironmentVariableIsSet("GITHUB_ACTIONS") && QApplication::platformName()=="xcb" &&
                  !qgetenv("XDG_DATA_HOME").isEmpty() &&
                  studio::Model::manifestPath().startsWith(QString::fromUtf8(qgetenv("XDG_DATA_HOME"))+"/"),
                  "isolated X11 studio profile");
    auto &doc=window.document();
    doc.newModel();doc.setPlannerPlacement(false);
    const auto starting=doc.data();
    const auto undo=doc.undo.index();
    auto *shelf=window.libraryList();
    auto *launch=window.findChild<QToolButton *>("catalog-browse");
    auto *query=window.findChild<QLineEdit *>("catalog-search");
    requireStudio(launch && shelf && query,"quick shelf has an expanded browser action");
    auto choose=[&](const QString &name){
        query->setText(name);
        const auto matches=shelf->findItems(name,Qt::MatchExactly);
        requireStudio(matches.size()==1 && !matches.first()->isHidden(),"quick shelf search finds model");
        shelf->setCurrentItem(matches.first());
    };
    auto open=[&](const QString &name){
        choose(name);
        launch->click();
        QTest::qWait(100);
        auto *sheet=window.findChild<QDialog *>("library-studio");
        requireStudio(sheet && sheet->isVisible(),"native library workspace opens");
        return sheet;
    };
    auto button=[](QDialog *sheet,const QString &id){
        auto *b=sheet->findChild<QAbstractButton *>(id);
        if(!b)throw std::runtime_error("missing object studio button");
        QElapsedTimer t;t.start();while(!b->isEnabled() && t.elapsed()<5000)QTest::qWait(30);
        if(!b->isEnabled())throw std::runtime_error("object studio button did not become ready");
        return b;
    };
    auto capture=[&](QWidget *widget,const QString &name){
        QTest::qWait(180);requireStudio(widget->grab().save(out.filePath(name+".png")),"captured native library frame");
    };
    const auto local=studio::Model::manifestPath();
    QString error;
    if(qgetenv("KRIV_LIBRARY_QA")=="restore-drops"){
        auto *image=window.findChild<QLabel *>("catalog-supplied-preview");
        auto *details=window.findChild<QLabel *>("catalog-details");
        const auto source=QFileInfo(qEnvironmentVariable("KRIV_LIBRARY_QA_MANIFEST")).absoluteDir();
        const auto paths=QSettings().value("catalog/manifests").toStringList();
        for(const auto &name:{QStringLiteral("Willow"),QStringLiteral("Birch")}){
            const auto file=QFileInfo(source.filePath(name+".json")).canonicalFilePath();
            requireStudio(paths.count(file)==1,"drop registered exactly once across restart");
            choose(name);
            requireStudio(QTest::qWaitFor([&]{
                return image && image->isVisible() && !image->pixmap().isNull() &&
                       details && details->text().contains(displayLength(1.04));
            },3000),"reopened pack resolves relative mesh and preview");
        }
        requireStudio(doc.data()==starting && doc.undo.index()==undo,"reopening libraries leaves the room untouched");
        return;
    }
    if(qgetenv("KRIV_LIBRARY_QA")=="edit"){
        requireStudio(!QFileInfo::exists(local),"empty personal shelf before first edit");
        auto *sheet=open("Woven chair");
        auto *grid=sheet->findChild<QListWidget *>("studio-grid");
        auto *categories=sheet->findChild<QTreeWidget *>("studio-categories");
        auto *search=sheet->findChild<QLineEdit *>("studio-search");
        requireStudio(grid && categories && search && grid->count()==17,"16 built-ins plus the public chair");
        button(sheet,"studio-edit");
        auto *place=button(sheet,"studio-place");
        auto *preview=sheet->findChild<QWidget *>("studio-preview");
        auto *dims=sheet->findChild<QLabel *>("studio-dimensions");
        auto *sources=sheet->findChild<QTreeWidget *>("studio-sources");
        requireStudio(sources && preview && dims && dims->text().startsWith("832") &&
                      place->mapTo(sheet,place->rect().bottomRight()).y()<preview->mapTo(sheet,QPoint()).y() &&
                      dims->mapTo(sheet,dims->rect().bottomRight()).y()<preview->mapTo(sheet,QPoint()).y(),
                      "size and placement stay together above the mesh");
        auto *count=sheet->findChild<QLabel *>("studio-count");
        auto *hint=sheet->findChild<QLabel *>("studio-hint");
        requireStudio(count && count->isVisible() && count->text().endsWith("17") &&
                      hint && hint->isVisible() && hint->text().contains("Enter") &&
                      count->mapTo(sheet,QPoint()).y()>grid->mapTo(sheet,grid->rect().bottomLeft()).y() &&
                      hint->width()>=hint->fontMetrics().horizontalAdvance(hint->text()),
                      "model count and shortcuts fit below the browser");
        auto *last=sources->topLevelItem(sources->topLevelItemCount()-1);
        requireStudio(last && std::abs(sources->viewport()->height()-sources->visualItemRect(last).bottom()-1)<5,
                      "the source list ends after its last library");
        // A second selection must cancel any earlier Enter, even during
        // preview debounce. Returning to the original must not inherit it.
        auto *woven=grid->currentItem();
        requireStudio(woven && woven->text()=="Woven chair" && grid->item(0)!=woven,"original chair initially selected");
        grid->setCurrentRow(0);QTest::keyClick(grid,Qt::Key_Return);
        grid->setCurrentItem(woven);button(sheet,"studio-place");
        requireStudio(sheet->isVisible() && doc.data()==starting && doc.undo.index()==undo,
                      "changing the selection cancels deferred placement");
        QTest::qWait(380);
        const auto inspectGrid=[&](const QSize &size,int minimum,const QString &name){
            sheet->resize(size);QTest::qWait(125);
            capture(sheet,name);
            int columns=0;
            const int first=grid->visualItemRect(grid->item(0)).top();
            for(int i=0;i<grid->count();++i){
                const auto r=grid->visualItemRect(grid->item(i));
                if(r.top()!=first)break;
                if(r.isValid() && r.left()>=0 && r.right()<grid->viewport()->width())++columns;
            }
            requireStudio(sheet->size()==size && columns>=minimum && grid->currentItem()==woven &&
                          grid->viewport()->rect().contains(grid->visualItemRect(woven)) &&
                          hint->width()>=hint->fontMetrics().horizontalAdvance(hint->text()),
                          "columns, selection and keyboard hints fit the native browser at both widths");
        };
        inspectGrid({1260,820},4,"library-browser");
        inspectGrid({816,680},2,"library-browser-narrow");
        sheet->resize(1260,820);QTest::qWait(125);
        const auto category=categories->findItems("Seating",Qt::MatchExactly);
        requireStudio(category.size()==1,"discover Seating by category");
        categories->setCurrentItem(category.first());search->setText("indigo seating");
        button(sheet,"studio-list")->click();
        int visible=0;for(int i=0;i<grid->count();++i)if(!grid->item(i)->isHidden())++visible;
        requireStudio(count->text().endsWith("1 / 17"),"footer follows filtered results");
        requireStudio(visible==1 && grid->currentItem() && grid->currentItem()->text()=="Woven chair" &&
                      shelf->currentItem()->text()=="Woven chair" && query->text()=="Woven chair",
                      "tag and category filter leave the quick shelf independent");
        button(sheet,"studio-edit")->click();
        auto *parts=sheet->findChild<QTreeWidget *>("studio-parts");
        requireStudio(parts && parts->topLevelItemCount()==14,"13 separately editable chair components plus whole model");
        auto *width=sheet->findChild<QDoubleSpinBox *>("studio-size-x");
        auto *fit=sheet->findChild<QCheckBox *>("studio-fit-width");
        requireStudio(width && fit && !fit->isChecked() && width->value()==832,"chair starts in ordinary resize mode");
        fit->click();
        const auto enterWidth=[&](int mm){
            width->setFocus();width->selectAll();QTest::keyClicks(width,QString::number(mm));
            QTest::keyClick(width,Qt::Key_Return);
        };
        enterWidth(952);
        requireStudio(width->value()==952,"fit full chair width through the numeric field");
        capture(sheet,"library-chair-fit");
        enterWidth(170);
        requireStudio(width->value()==952,"width smaller than both armrests is rejected");
        button(sheet,"studio-undo")->click();
        requireStudio(width->value()==832,"one undo restores the entire assembly");
        button(sheet,"studio-redo")->click();
        parts->setCurrentItem(parts->topLevelItem(5));
        auto *offset=sheet->findChild<QDoubleSpinBox *>("studio-move-x");
        requireStudio(width->value()==48 && offset && offset->value()==-60,"left leg shifted intact by half the width change");
        parts->setCurrentItem(parts->topLevelItem(1));
        requireStudio(width->value()==820,"seat takes the entire width change");
        button(sheet,"studio-keep-width")->click();
        parts->setCurrentItem(parts->topLevelItem(2));
        auto *tilt=sheet->findChild<QDoubleSpinBox *>("studio-rotate-x");
        auto *lift=sheet->findChild<QDoubleSpinBox *>("studio-move-y");
        auto *name=sheet->findChild<QLineEdit *>("studio-name");
        requireStudio(tilt && lift && name,"edit component transform and model identity");
        auto *visibilityToggle=sheet->findChild<QCheckBox *>("studio-visible");
        requireStudio(visibilityToggle && visibilityToggle->isChecked(),"back cushion starts visible");
        visibilityToggle->click();
        requireStudio(!visibilityToggle->isChecked() && !parts->topLevelItem(2)->text(1).isEmpty(),"hide the selected cushion");
        visibilityToggle->click();requireStudio(visibilityToggle->isChecked(),"restore the cushion before editing");
        tilt->setValue(-12.5);lift->setValue(65);
        button(sheet,"studio-undo")->click();requireStudio(lift->value()==0,"studio undo affects only the model");
        button(sheet,"studio-redo")->click();
        button(sheet,"studio-paint-c46b48")->click();
        name->setText("Sienna chair");
        capture(sheet,"library-editor");
        button(sheet,"studio-save")->click();
        auto library=loadAssetLibrary(local,error);
        requireStudio(library && library->assets.size()==1 && library->assets.first().id!="woven" &&
                      library->assets.first().category=="Seating" && !library->assets.first().preview.isEmpty(),
                      "non-destructive save creates a new model identity, category and thumbnail");
        requireStudio(starting==doc.data() && undo==doc.undo.index() && query->text()=="Woven chair" &&
                      shelf->currentItem() && shelf->currentItem()->text()=="Woven chair",
                      "save did not change the open scene, selection, shelf search or undo history");
        capture(sheet,"library-saved");
        sheet->reject();QTest::qWait(60);return;
    }
    auto library=loadAssetLibrary(local,error);
    requireStudio(library && library->assets.size()==1,"saved model discovered in a fresh process");
    const auto copy=library->assets.first();
    const auto bytes=studioBytes(copy.file);
    const auto native=studio::Model::open(copy,bytes,true,error);
    requireStudio(native && native->state.pieces.size()==13 && native->state.pieces[1].transform.finish==QColor("#c46b48") &&
                  native->state.pieces[1].transform.rotation.x()==-12.5f,"native edit state retained after process restart");
    const auto mesh=native->evaluate();
    requireStudio(native->widthGuides==1 && native->state.pieces[0].keepWidth &&
                  std::abs(mesh.localSize.x()-.952)<.000002,"guide, size and fixed part survive restart");
    requireStudio(furnitureGlb(copy.name,mesh.mesh,mesh.materials)==bytes,"editable source reproduces the exact object-only placement GLB");
    auto *original=open("Woven chair");
    auto *grid=original->findChild<QListWidget *>("studio-grid");
    requireStudio(grid && grid->currentItem() && grid->currentItem()->text()=="Woven chair",
                  "original model is available for immediate placement");
    auto *woven=grid->currentItem();
    grid->setCurrentRow(0);grid->scrollToItem(woven,QAbstractItemView::PositionAtCenter);
    const auto at=grid->visualItemRect(woven).center();
    requireStudio(grid->itemAt(at)==woven,"original model is in view");
    QTest::mouseClick(grid->viewport(),Qt::LeftButton,Qt::NoModifier,at);
    QTest::keyClick(grid,Qt::Key_Return);
    QElapsedTimer placed;placed.start();
    while(doc.objects().isEmpty() && placed.elapsed()<5000)QTest::qWait(20);
    QTest::qWait(90);
    requireStudio(doc.objects().size()==1 && doc.selectedObject()["catalogId"]=="woven",
                  "click then immediate Enter places the selected model exactly once");
    const auto first=doc.selectedObject();
    requireStudio(doc.move(doc.moved({-.72,0})),"position original to the left");
    auto *saved=open("Sienna chair");button(saved,"studio-place")->click();QTest::qWait(90);
    requireStudio(doc.objects().size()==2 && doc.selectedObject()["catalogId"]==copy.id &&
                  doc.selectedObject()["asset"]==copy.sha256 && doc.selectedObject()["asset"]!=first["asset"] &&
                  doc.data()["assets"].toObject().size()==2,"place original and independent derivative in one document");
    doc.undo.undo();requireStudio(doc.objects().size()==1,"undo only the new placement");doc.undo.redo();
    auto *again=open("Sienna chair");button(again,"studio-edit")->click();
    auto *parts=again->findChild<QTreeWidget *>("studio-parts");
    requireStudio(parts && parts->topLevelItemCount()==14,"reopen saved model for continued component editing");
    auto *width=again->findChild<QDoubleSpinBox *>("studio-size-x");
    auto *fit=again->findChild<QCheckBox *>("studio-fit-width");
    requireStudio(width && fit && fit->isChecked() && width->value()==952,"saved width shown in the reopened editor");
    width->setValue(1012);
    parts->setCurrentItem(parts->topLevelItem(1));
    requireStudio(width->value()==820 && button(again,"studio-keep-width")->isChecked(),
                  "protected seat width stays fixed during the second fit");
    button(again,"studio-undo")->click();
    requireStudio(width->value()==952,"second fit undoes without touching the saved model");
    parts->setCurrentItem(parts->topLevelItem(2));
    auto *tilt=again->findChild<QDoubleSpinBox *>("studio-rotate-x");
    auto *lift=again->findChild<QDoubleSpinBox *>("studio-move-y");
    requireStudio(tilt && lift && tilt->value()==-12.5 && lift->value()==65,"recovered numerical values in editor");
    button(again,"studio-box")->click();button(again,"studio-cylinder")->click();
    button(again,"studio-duplicate")->click();button(again,"studio-remove")->click();
    requireStudio(parts->topLevelItemCount()==16,"repair with new geometry, duplicate and delete part");
    button(again,"studio-save-place")->click();QTest::qWait(90);
    auto next=loadAssetLibrary(local,error);
    requireStudio(next && next->assets.size()==2 && next->assets.last().id!=copy.id &&
                  doc.objects().size()==3 && studioBytes(copy.file)==bytes,
                  "continued edit saves and places a third design without replacing the first copy");
    // Drop two independent manifests beside the existing GLB. Do it at the
    // end to preserve the original browser, placement and reopen fixtures.
    const auto source=QString::fromUtf8(qgetenv("KRIV_LIBRARY_QA_MANIFEST"));
    const auto unchanged=doc.data();
    const auto history=doc.undo.index();
    const auto dir=QFileInfo(source).absoluteDir();
    QImage thumb(56,48,QImage::Format_RGB32);thumb.fill(QColor("#b17955"));
    requireStudio(dir.mkpath("media") &&
                  QFile::copy(dir.filePath("chair.glb"),dir.filePath("media/seat 1.glb")) &&
                  thumb.save(dir.filePath("media/seat 1.png")),"portable fixture with relative media");
    auto manifest=[&](QString name){
        auto json=QJsonDocument::fromJson(studioBytes(source)).object();
        auto item=json["assets"].toArray().first().toObject();
        item["name"]=name;item["id"]=name.toLower();
        item["file"]="media/seat 1.glb";item["preview"]="media/seat 1.png";
        json["assets"]=QJsonArray{item};json["name"]=name;
        QFile file(QFileInfo(source).absoluteDir().filePath(name+".json"));
        const auto raw=QJsonDocument(json).toJson();
        requireStudio(file.open(QIODevice::WriteOnly) && file.write(raw)==raw.size(),"create independent catalogue");
        file.close();
        return file.fileName();
    };
    QTest::qWait(150);
    const auto willow=manifest("Willow"),birch=manifest("Birch");
    const auto a=studioBytes(willow),b=studioBytes(birch);
    requireStudio(dropLocalJson(shelf->viewport(),willow),"drop on visible quick shelf copies a catalogue");
    const auto previous=query->text();
    requireStudio(dropLocalJson(query,willow) && query->text()==previous,
                  "drop over search imports a library, never the path as search text");
    choose("Willow");
    const auto registered=QSettings().value("catalog/manifests");
    const auto rows=shelf->count();
    auto *selection=shelf->currentItem();
    auto escaped=QJsonDocument::fromJson(a).object();
    auto entries=escaped["assets"].toArray();auto bad=entries.first().toObject();
    bad["id"]="invalid";bad["preview"]="../outside.png";entries.append(bad);
    escaped["assets"]=entries;
    QFile invalid(dir.filePath("invalid.json"));
    requireStudio(invalid.open(QIODevice::WriteOnly) && invalid.write(QJsonDocument(escaped).toJson())>0,
                  "prepare a mixed valid and invalid pack");
    invalid.close();
    QTimer dismiss;
    bool warned=false;
    QObject::connect(&dismiss,&QTimer::timeout,&window,[&]{
        if(auto *dialog=qobject_cast<QMessageBox *>(QApplication::activeModalWidget())){
            warned=true;dialog->accept();
        }
    });
    dismiss.start(35);
    const bool accepted=dropLocalJson(shelf->viewport(),invalid.fileName());
    dismiss.stop();
    requireStudio(!accepted && warned && QSettings().value("catalog/manifests")==registered &&
                  shelf->count()==rows && shelf->currentItem()==selection &&
                  doc.data()==unchanged && doc.undo.index()==history,
                  "failed drop rejects the entire pack and preserves selection, settings and Undo");
    capture(&window,"library-drop-shelf");
    auto *browser=open("Willow");
    auto *tiles=browser->findChild<QListWidget *>("studio-grid");
    requireStudio(tiles && dropLocalJson(tiles->viewport(),birch),"drop on visible model grid copies a catalogue");
    auto *search=browser->findChild<QLineEdit *>("studio-search");
    requireStudio(search && dropLocalJson(search,birch) && search->text().isEmpty(),
                  "browser search routes drops through the same importer");
    requireStudio(a==studioBytes(willow) && b==studioBytes(birch),"both external files remain intact");
    requireStudio(tiles && tiles->findItems("Birch",Qt::MatchExactly).size()==1 &&
                  shelf->findItems("Birch",Qt::MatchExactly).size()==1 && doc.data()==unchanged && doc.undo.index()==history,
                  "both catalogues refresh without changing the project");
    capture(browser,"library-drop-browser");
    browser->reject();
}
}
