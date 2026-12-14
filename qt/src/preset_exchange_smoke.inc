// SPDX-License-Identifier: MIT
// Use the Qt file chooser, not a direct call to the serialiser. A local profile
// and a discarded photograph are the only inputs to the two follow-up launches.
static bool choosePresetFile(QPushButton *action, const QString &path) {
    if (!action || !action->isEnabled() || !action->isVisible()) return false;
    const bool old = QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    bool entered = false;
    QTimer picker, bail;
    picker.setSingleShot(true);
    bail.setSingleShot(true);
    QObject::connect(&picker, &QTimer::timeout, action, [&] {
        if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
            if (auto *name = dialog->findChild<QLineEdit *>("fileNameEdit")) {
                name->setFocus();
                name->setText(path);
                entered = true;
                QTest::keyClick(name, Qt::Key_Return);
            } else dialog->reject();
        }
    });
    QObject::connect(&bail, &QTimer::timeout, action, [&] {
        if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) dialog->reject();
        entered = false;
    });
    picker.start(140); bail.start(4500);
    QTest::mouseClick(action, Qt::LeftButton);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, old);
    return entered;
}

static void reloadPreset(Window &window, const QDir &out) {
    auto check=[](bool ok, const char *reason) {
        if (!ok) throw std::runtime_error(reason);
        qInfo() << "PASS" << reason;
    };
    const auto fileName = qEnvironmentVariable("KRIV_PHOTO_PROFILE_FILE");
    const auto mode = qEnvironmentVariable("KRIV_PHOTO_PROFILE_QA");
    check(qEnvironmentVariableIsSet("GITHUB_ACTIONS") && QApplication::platformName()=="xcb" &&
          (mode=="import" || mode=="restart"), "isolated native Photo profile");
    const bool fresh = mode=="import";
    QFile file(fileName);
    check(file.open(QIODevice::ReadOnly),"exported Photo preset exists");
    const auto expected = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    check(expected["name"]=="Dusk" && expected["lighting"]==2, "named preset survived transfer");
    auto *render = window.findChild<QAction *>("final-render");
    auto &doc = window.document();
    auto *view = window.viewport();
    window.setViewMode(ViewMode::Rendered);
    doc.select("demo-2");
    QTest::qWait(180);
    const auto eye = view->cameraPosition();
    const auto original = doc.data();
    const auto selection = doc.selection();
    const auto history = doc.undo.index();
    check(render && render->isEnabled() && !selection.isEmpty(), "light scene available to receive the profile");
    render->trigger(); QTest::qWait(300);
    auto *page = window.findChild<FinalRenderDialog *>("final-render-dialog");
    check(page && page->isVisible(), "fresh Photo workspace is available");
    auto *open = page->findChild<QPushButton *>("render-presets");
    auto *fov = page->findChild<QDoubleSpinBox *>("photo-fov");
    auto *samples = page->findChild<QSpinBox *>("render-samples");
    auto *ceiling = page->findChild<QCheckBox *>("photo-ceiling");
    auto *grain = page->findChild<QCheckBox *>("photo-smooth");
    check(open && fov && samples && ceiling && grain, "manual Photo controls exposed to imported settings");
    fov->setValue(83.); samples->setValue(8);
    bool ok = false;
    QTimer::singleShot(110,page,[&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto *list = dialog->findChild<QListWidget *>("render-preset-list");
        auto *apply = dialog->findChild<QPushButton *>("apply-render-preset");
        const auto key = QStringLiteral("renderPresets/itemsV1");
        ok = list && apply && list->count()==(fresh ? 0 : 1);
        if (ok && fresh)
            ok = choosePresetFile(dialog->findChild<QPushButton *>("import-render-preset"),fileName);
        const auto entries = QSettings().value(key).toList();
        ok = ok && entries.size()==1 && QJsonDocument::fromJson(entries.first().toByteArray()).object()==expected &&
             list->count()==1 && list->currentItem() && list->currentItem()->text()=="Dusk" &&
             fov->value()==83. && samples->value()==8 && !ceiling->isChecked() && !grain->isChecked() &&
             doc.data()==original && doc.undo.index()==history &&
             apply->isEnabled() && dialog->grab().save(out.filePath("preset-"+mode+".png"));
        if (ok) QTest::mouseClick(apply,Qt::LeftButton); else dialog->reject();
    });
    QTest::mouseClick(open,Qt::LeftButton); QTest::qWait(180);
    check(ok, fresh ? "Import file stays inert until Apply" : "Photo preset survives a full restart");
    const auto values = expected["render"].toObject();
    check(fov->value()==values["fov"].toDouble() && samples->value()==values["samples"].toInt() &&
          ceiling->isChecked() && grain->isChecked() && grain->isEnabled() &&
          doc.data()["objects"]==original["objects"] && view->cameraPosition()==eye &&
          doc.selection()==selection && doc.room()["lighting"]==expected["lighting"] &&
          doc.undo.index()==history+1,"Apply restores rendering and lighting, not geometry or eye position");
    doc.undo.undo();
    check(doc.data()==original,"Undo reverses just the scene lighting");
}

static void verifyPresetExchange(const QDir &out, const QString &fileName) {
    QTemporaryDir profile;
    if (!profile.isValid()) throw std::runtime_error("No clean Photo settings path");
    for (const auto *mode : {"import", "restart"}) {
        QProcess app;
        auto env = QProcessEnvironment::systemEnvironment();
        env.remove("KRIV_MOTION_QA");
        env.insert("XDG_CONFIG_HOME",profile.filePath("config"));
        env.insert("XDG_DATA_HOME",profile.filePath("data"));
        env.insert("XDG_CACHE_HOME",profile.filePath("cache"));
        env.insert("KRIV_PHOTO_PROFILE_QA",mode);
        env.insert("KRIV_PHOTO_PROFILE_FILE",fileName);
        app.setProcessEnvironment(env);
        app.setProcessChannelMode(QProcess::ForwardedChannels);
        app.start(QCoreApplication::applicationFilePath(),{"--verify-workspace",out.absolutePath()});
        if (!app.waitForFinished(25000) || app.exitStatus()!=QProcess::NormalExit || app.exitCode()!=0)
            throw std::runtime_error("Photo profile did not survive native transfer");
    }
}
