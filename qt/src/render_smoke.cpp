#include "window.hpp"
#include "viewport.hpp"
#include "final_render.hpp"
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QTemporaryDir>
#include <QScrollArea>
#include <stdexcept>

namespace kriv {
namespace {
void require(bool value,const char *message) { if (!value) throw std::runtime_error(message); }
bool until(const std::function<bool()> &condition,int timeout=90000) {
    QElapsedTimer timer;timer.start();
    while (!condition() && timer.elapsed()<timeout) QTest::qWait(10);
    return condition();
}
QByteArray bytes(const QString &path) { QFile file(path);require(file.open(QIODevice::ReadOnly),"Could not read test image.");return file.readAll(); }
void approveOverwrite() {
    QTimer::singleShot(30,[] {
        auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (box && box->button(QMessageBox::Yes)) QTest::mouseClick(box->button(QMessageBox::Yes),Qt::LeftButton);
    });
}
}
int runRenderSmoke(Window &window,const QString &evidence) {
    try {
        require(QDir().mkpath(evidence),"Could not create render evidence directory.");
        require(window.openPath(":/assets/demo.kriv"),"Could not open the public synthetic room.");
        window.setViewMode(ViewMode::Rendered);
        QTest::qWait(200);
        const auto original=window.document().data();
        auto *action=window.findChild<QAction *>("final-render");
        require(action,"The native File menu render action is missing.");
        action->trigger();QTest::qWait(80);
        auto *dialog=window.findChild<FinalRenderDialog *>("final-render-dialog");
        require(dialog && dialog->isVisible() && !dialog->isWindow() && !dialog->isModal() &&
                dialog->window()==&window,"F12 did not open in the main window.");
        auto *output=dialog->findChild<QLineEdit *>("render-output");
        auto *width=dialog->findChild<QSpinBox *>("render-width");
        auto *height=dialog->findChild<QSpinBox *>("render-height");
        auto *samples=dialog->findChild<QSpinBox *>("render-samples");
        auto *threads=dialog->findChild<QSpinBox *>("render-threads");
        auto *start=dialog->findChild<QPushButton *>("render-start");
        auto *cancel=dialog->findChild<QPushButton *>("render-cancel");
        require(output && width && height && samples && threads && start && cancel,"Render controls are missing.");
        QSignalSpy finished(dialog,&FinalRenderDialog::completed);
        // Exercise the displayed command, not a hidden widget. In particular
        // the previous job's completion can precede the next layout pass.
        auto clickCommand=[&](QPushButton *button) {
            QCoreApplication::processEvents();
            require(until([&]{
                const auto pt=button->mapTo(&window,button->rect().center());
                return button->isVisible() && button->isEnabled() && !button->rect().isEmpty()
                    && window.childAt(pt)==button;
            },1500),"Render or cancel command is obscured.");
            if(button==start && QFile::exists(output->text()))approveOverwrite();
            QSignalSpy click(button,&QPushButton::clicked);
            QTest::mouseClick(button,Qt::LeftButton);
            require(click.size()==1,"Render command missed a native mouse click.");
        };
        auto render=[&]{
            require(!dialog->running() && finished.isEmpty(),"Previous render did not settle.");
            clickCommand(start);
            require(dialog->running() || !finished.isEmpty(),"Render command did not start a job.");
        };
        const auto frame=QDir(evidence).absoluteFilePath("Native render frame.png");
        // Limit only the review frames, not users' renders or ordinary acceptance.
        const bool quickReview=qEnvironmentVariableIntValue("KRIV_REVIEW_CAPTURE")==1;
        const int roomSamples=quickReview?20:32;
        const int seatedSamples=quickReview?20:64;
        output->setText(frame);width->setValue(640);height->setValue(400);samples->setValue(roomSamples);threads->setValue(2);
        render();
        if(qEnvironmentVariableIsSet("KRIV_EXPECT_PROGRESS")){
            auto *preview=dialog->findChild<QLabel *>("render-preview");
            require(until([&]{return preview->property("liveSample").toInt()>0 || !finished.isEmpty();}),"Cycles progress timed out");
            require(finished.isEmpty() && preview->property("liveSample").toInt()>0 && preview->property("liveSample").toInt()<roomSamples && !preview->pixmap().isNull(),"No in-flight Combined pass");
            require(dialog->grab().save(QDir(evidence).filePath("in-flight.png")),"Could not capture live sample");
            const QSize before=preview->pixmap().size();
            window.resize(window.width()+240,window.height()+160);
            require(until([&]{return !finished.isEmpty() || preview->pixmap().size()!=before;},1500),
                    "Resizing the render preview did not refit its in-flight image");
            require(!preview->pixmap().isNull(),"Resizing lost the in-flight image");
        }
        require(until([&]{return !finished.isEmpty();}),"Native CPU render timed out.");
        require(finished.size()==1 && finished[0][0].toBool() && !finished[0][1].toBool(),qPrintable(dialog->findChild<QLabel *>("render-status")->text()));
        QImageReader reader(frame,"png");const auto image=reader.read();
        require(!image.isNull() && image.size()==QSize(640,400),"The native render did not save a valid PNG.");
        int low=255,high=0;
        for (int y=0;y<image.height();y+=4) for (int x=0;x<image.width();x+=4) {
            const int gray=qGray(image.pixel(x,y));low=std::min(low,gray);high=std::max(high,gray);
        }
        require(high-low>40,"The rendered room is blank or uniform.");
        require(!dialog->findChild<QLabel *>("render-preview")->pixmap().isNull(),"The image is not displayed inside kriv.");
        require(window.document().data()==original,"Rendering modified the room document.");
        const auto repeat=QDir(evidence).filePath("Saved frame copy.png");
        QString copyError;
        require(dialog->savePreview(repeat,&copyError) && QImage(repeat)==QImage(output->text()),
                "Save copy must match the full Cycles result, not the lower resolution viewport");
        require(dialog->grab().save(QDir(evidence).filePath("native-render-dialog.png")),"Could not capture render dialog.");
        require(window.grab().save(QDir(evidence).filePath("native-window.png")),"Could not capture native window.");
        const auto before=bytes(frame);
        // The first real image used system scratch. Exercise the alternate
        // location on this page, not a process-global TMPDIR override.
        auto *toggle=dialog->findChild<QToolButton *>("render-advanced-toggle");
        auto *scratch=dialog->findChild<QLineEdit *>("render-scratch");
        auto *inspector=dialog->findChild<QScrollArea *>("photo-inspector");
        require(toggle && scratch && inspector && scratch->text().isEmpty(),"Temporary folder should default to the system.");
        if(!toggle->isChecked())QTest::mouseClick(toggle,Qt::LeftButton);
        QTest::qWait(60);inspector->ensureWidgetVisible(scratch,4,4);QTest::qWait(50);
        require(scratch->isVisible() && scratch->visibleRegion().contains(scratch->rect().center()),
                "Advanced should reveal the temporary folder field.");
        QTemporaryDir scratchHome;
        require(scratchHome.isValid(),"No isolated render folder available.");
        const auto folder=scratchHome.filePath("test scratch");
        require(QDir().mkdir(folder),"Scratch test parent not writable.");
        const auto kept=QDir(folder).filePath("keep.txt");
        {QFile marker(kept);require(marker.open(QIODevice::WriteOnly)&&marker.write("keep")==4,"Cannot place test marker.");}
        auto clean=[&]{return QDir(folder).entryList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot)==QStringList{"keep.txt"} &&
                              bytes(kept)=="keep";};
        // Keep the reference frame untouched for its hash receipt. Seed a
        // second, already valid output and keep that same destination for
        // rejection, cancellation and the successful retry in this workspace.
        const auto retry=scratchHome.filePath("Retry frame.png");
        require(QFile::copy(frame,retry) && bytes(retry)==before,"Could not seed an existing PNG target.");
        output->setText(retry);scratch->setText(kept);finished.clear();
        render();
        require(finished.size()==1 && !finished[0][0].toBool() && !finished[0][1].toBool() &&
                output->text()==retry && bytes(retry)==before && clean() &&
                !dialog->findChild<QLabel *>("render-status")->text().contains(kept),
                "An invalid staging directory must fail without fallback, path disclosure or writes.");
        scratch->setText(folder);
        finished.clear();samples->setValue(4096);threads->setValue(1);
        render();
        require(until([&]{
            for (auto *process:dialog->findChildren<QProcess *>()) if (process->state()==QProcess::Running) return true;
            return false;
        },5000),"No real CPU render process started for the cancellation check.");
        const auto children=QDir(folder).entryList({"kriv-render-*"},QDir::Dirs|QDir::NoDotAndDotDot);
        require(children.size()==1 && !scratch->isEnabled(),"The active render needs exactly one private child.");
        const auto job=QDir(folder).filePath(children.first());
        require(QFileInfo(QDir(job).filePath("scene.xml")).size()>0,"The selected staging directory did not receive the scene.");
#ifndef Q_OS_WIN
        require(!(QFileInfo(job).permissions() & (QFile::ReadGroup|QFile::WriteGroup|QFile::ExeGroup|
                                                 QFile::ReadOther|QFile::WriteOther|QFile::ExeOther)),
                "Temporary render contents must be private.");
#endif
        clickCommand(cancel);
        require(until([&]{return !finished.isEmpty();},10000),"Cancel did not stop the render.");
        require(finished.size()==1 && !finished[0][0].toBool() && finished[0][1].toBool(),"Cancellation was reported as a completed image.");
        require(output->text()==retry && bytes(retry)==before && clean() && scratch->isEnabled(),
                "Cancellation must preserve the previous image, release scratch and keep unrelated files.");
        for (auto *process:dialog->findChildren<QProcess *>()) require(process->state()==QProcess::NotRunning,"A render process survived cancellation.");
        finished.clear();width->setValue(128);height->setValue(96);samples->setValue(4);threads->setValue(2);
        render();
        require(until([&]{return !finished.isEmpty();}),"Retry did not finish.");
        require(finished.size()==1 && finished[0][0].toBool() && output->text()==retry &&
                QImage(retry).size()==QSize(128,96) && bytes(retry)!=before && bytes(frame)==before,
                "Only a successful render may replace the existing PNG.");
        require(until(clean,1800),"Successful retry left files in the scratch parent.");
        scratch->clear();QTest::mouseClick(toggle,Qt::LeftButton);
        qInfo("PASS: temporary folder override, private XML, invalid target, cancellation and success cleanup");
        auto *style=dialog->findChild<QComboBox *>("render-style");
        require(style && style->isVisible(),"No independent render look control");
        const auto second=QDir(evidence).absoluteFilePath("window-light.png");
        output->setText(second);width->setValue(640);height->setValue(400);samples->setValue(roomSamples);
        style->setCurrentIndex(2);finished.clear();
        render();
        require(until([&]{return !finished.isEmpty();}),"Window light timed out");
        require(finished[0][0].toBool() && QImage(second).size()==image.size() && QImage(second)!=image &&
                window.document().data()==original,"Window light did not make an independent frame");
        qInfo()<<"CYCLES A/B 640x400,"<<roomSamples<<"spp"<<QCryptographicHash::hash(before,QCryptographicHash::Sha256).toHex()
               <<QCryptographicHash::hash(bytes(second),QCryptographicHash::Sha256).toHex();
        if(qEnvironmentVariableIsSet("KRIV_EXPECT_PROGRESS")) {
            const auto prior=QDir(evidence).absoluteFilePath("legacy-window.png");
            require(window.document().setWindowLook({{"exposure",.35},{"windows",1.},{"lamps",1.15}}),"legacy Window light setup");
            output->setText(prior);finished.clear();
            render();
            require(until([&]{return !finished.isEmpty();}) && finished[0][0].toBool() && QImage(prior).size()==image.size() && QImage(prior)!=QImage(second),"legacy and new lighting compared at fixed camera and samples");
            window.document().undo.undo();
            require(window.document().data()==original,"lighting A/B left original document intact");
            // A seated viewpoint makes window fill, human scale and lamp balance
            // easier to assess than the cutaway. Keep film, lens and pose fixed.
            auto *view=window.viewport();
            require(view->placeCamera({1.72,1.82},{-1.75,-.38},1.02),"could not compose the living room");
            // F12 takes its lens from the dialog at Start, including when
            // the viewport has been reframed after the dialog opened.
            auto *fov=dialog->findChild<QDoubleSpinBox *>("photo-fov");
            auto *dof=dialog->findChild<QCheckBox *>("photo-dof");
            auto *roof=dialog->findChild<QCheckBox *>("photo-ceiling");
            auto *grain=dialog->findChild<QCheckBox *>("photo-smooth");
            auto *trim=dialog->findChild<QDoubleSpinBox *>("photo-compensation");
            require(fov && dof && roof && grain && trim && trim->isEnabled(),"missing F12 photo controls");
            fov->setValue(44);dof->setChecked(false);
            dialog->findChild<QDoubleSpinBox *>("photo-focus")->setValue(3000);
            QTest::qWait(120);
            const auto camera=view->cameraView();
            auto inside=[&](QString name){
                const auto path=QDir(evidence).absoluteFilePath(name+".png");
                output->setText(path);finished.clear();
                render();
                require(until([&]{return !finished.isEmpty();}) && finished[0][0].toBool() &&
                    QImage(path).size()==image.size() && view->cameraView()==camera &&
                    view->photoCamera().fieldOfView==44. && view->photoCamera().fStop==0.,"inside comparison failed");
                return bytes(path);
            };
            samples->setValue(seatedSamples);
            const auto roomB=inside("seated-window");
            require(window.document().setWindowLook({{"exposure",.35},{"windows",1.},{"lamps",1.15}}),"seated original profile");
            const auto roomA=inside("seated-legacy");
            window.document().undo.undo();
            require(roomB!=roomA && window.document().data()==original,"seated pair must use independent lights, identical scene");
            qInfo()<<"Seated Cycles 640x400"<<seatedSamples<<"spp, 44 degrees, pinhole"
                   <<QCryptographicHash::hash(roomA,QCryptographicHash::Sha256).toHex()
                   <<QCryptographicHash::hash(roomB,QCryptographicHash::Sha256).toHex();
            roof->setChecked(true);
            const auto ceiling=inside("seated-ceiling");
            grain->setChecked(true);trim->setValue(.55);
            const auto finishedRoom=inside("seated-photo");
            require(roomB!=ceiling && ceiling!=finishedRoom && window.document().data()==original,
                    "ceiling or finishing failed, or mutated the project");
            roof->setChecked(false);grain->setChecked(false);trim->setValue(0);
            view->fit();
            QString invalid;
            require(!view->exportCycles(QDir(evidence).filePath("invalid-ceiling.xml"),{640,400},&invalid,2,true)
                && !invalid.isEmpty(),"ceiling should not cover an overhead camera");
        }
        style->setCurrentIndex(0);
        finished.clear();const auto missing=QDir(evidence).absoluteFilePath("missing-runtime.png");
        output->setText(missing);const auto runtime=qgetenv("KRIV_CYCLES_RUNTIME");
        qputenv("KRIV_CYCLES_RUNTIME",QDir(evidence).absoluteFilePath("no-such-renderer").toUtf8());
        render();
        if (runtime.isNull()) qunsetenv("KRIV_CYCLES_RUNTIME");else qputenv("KRIV_CYCLES_RUNTIME",runtime);
        require(finished.size()==1 && !finished[0][0].toBool() && !finished[0][1].toBool() && !QFile::exists(missing),"Missing runtime was reported as a successful render.");
        require(!dialog->running() && start->isEnabled(),"A failed render left the dialog stuck.");
        QString error;require(window.viewport()->exportCycles(QDir(evidence).filePath("synthetic-room.xml"),{640,400},&error),qPrintable(error));
        QFile receipt(QDir(evidence).filePath("render-acceptance.json"));require(receipt.open(QIODevice::WriteOnly),"Could not write acceptance receipt.");
        receipt.write(QJsonDocument(QJsonObject{{"engine","Standalone Cycles CPU"},{"source_room","public synthetic assets/demo.kriv"},
            {"image",frame},{"image_sha256",QString::fromLatin1(QCryptographicHash::hash(before,QCryptographicHash::Sha256).toHex())},
            {"samples",roomSamples},{"native_menu_dialog",false},{"embedded_photo_workspace",true},{"cpu_image_and_preview",true},{"cancel_preserves_previous_image",true},
            {"retry_after_cancel",true},{"same_output_preserved_until_retry",true},{"missing_runtime_error",true},{"document_unchanged",window.document().data()==original}}).toJson());
        dialog->reject();QTest::qWait(30);
        qInfo("PASS: native render menu, real CPU room PNG and in-app preview, cancellation, retry, missing runtime, unchanged document.");
        return 0;
    } catch (const std::exception &error) { qCritical("Final render acceptance: %s",error.what());return 1; }
}
}
