#include "update_install.hpp"
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <cstring>
using namespace kriv;
namespace {
QByteArray digest(const QByteArray &s){return QCryptographicHash::hash(s,QCryptographicHash::Sha256).toHex();}
void put(const QString &path,const QByteArray &data,bool executable=false) {
    QDir().mkpath(QFileInfo(path).absolutePath());QFile f(path);if(!f.open(QIODevice::WriteOnly))qFatal("fixture write failed");
    f.write(data);f.close();f.setPermissions(QFile::ReadOwner|QFile::WriteOwner|(executable?QFile::ExeOwner:QFile::Permissions()));
}
QByteArray get(const QString &path){QFile f(path);if(!f.open(QIODevice::ReadOnly))return {};return f.readAll();}
struct Response {QByteArray body;int http=200;QNetworkReply::NetworkError error=QNetworkReply::NoError;int chunk=0,delay=0;};
class Reply:public QNetworkReply {
    Response response; qint64 position=0,available=0;bool ended=false;
public:
    Reply(const QNetworkRequest &r,const Response &s,QObject *parent):QNetworkReply(parent),response(s) {
        setRequest(r);setUrl(r.url());setOperation(QNetworkAccessManager::GetOperation);setOpenMode(QIODevice::ReadOnly|QIODevice::Unbuffered);
        if(s.http)setAttribute(QNetworkRequest::HttpStatusCodeAttribute,s.http);
        QTimer::singleShot(0,this,[this]{deliver();});
    }
    void abort() override {if(ended)return;ended=true;setError(OperationCanceledError,"Fixture cancelled");setFinished(true);QTimer::singleShot(0,this,[this]{emit finished();});}
    qint64 bytesAvailable()const override{return available-position+QNetworkReply::bytesAvailable();}
protected:
    qint64 readData(char *data,qint64 max)override {const auto n=qMin(max,available-position);if(n<=0)return ended?-1:0;std::memcpy(data,response.body.constData()+position,size_t(n));position+=n;return n;}
private:
    void deliver() {
        if(ended)return;
        if(response.error!=NoError){ended=true;setError(response.error,"Fixture network unavailable");setFinished(true);emit finished();return;}
        available=qMin<qint64>(response.body.size(),response.chunk?available+response.chunk:response.body.size());
        emit readyRead();
        if(available==response.body.size()){ended=true;setFinished(true);emit finished();}
        else QTimer::singleShot(response.delay,this,[this]{deliver();});
    }
};
class Network:public QNetworkAccessManager {
public:
    QHash<QString,Response> routes;QStringList requested;
protected:
    QNetworkReply *createRequest(Operation,const QNetworkRequest &r,QIODevice *)override {
        requested<<r.url().toString();
        return new Reply(r,routes.value(r.url().toString(),Response{{},404}),this);
    }
};
class Window:public QMainWindow {
public:
    bool dirty=false;int closes=0;QString project;
protected:
    void closeEvent(QCloseEvent *e)override {
        ++closes;
        if(dirty) {
            QMessageBox box(QMessageBox::Warning,"Unsaved room","Save this fixture project?",QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,this);
            const auto choice=box.exec();
            if(choice==QMessageBox::Cancel){e->ignore();return;}
            if(choice==QMessageBox::Save){put(project,"saved fixture project\n");dirty=false;}
        }
        QSettings().setValue("fixture/workspace","retained");e->accept();
    }
};
struct Fixture {
    QTemporaryDir root;Window window;Network network;UpdateInstallContext context;QByteArray payload;UpdateInfo info;
    int launches=0;bool launchOk=true;UpdateInstallPlan captured;
    explicit Fixture(bool useCurrent=false) {
        Q_UNUSED(useCurrent);
        context.cacheDirectory=root.path()+"/profile/updates";context.parentPid=999999999;
#ifdef Q_OS_WIN
        context.platform=UpdatePlatform::WindowsInstaller;context.executable=QApplication::applicationFilePath();
        payload=get(context.executable);
        info.assetName="kriv-0.9.0-windows-x64-setup.exe";
#else
        context.platform=UpdatePlatform::LinuxAppImage;context.executable="/fixture/old/kriv";
        context.scriptAppImageFixture=true;context.appImage=root.path()+"/Application.AppImage";put(context.appImage,"#!/bin/sh\necho 'kriv 0.8.0'\n",true);
        payload="#!/bin/sh\necho 'kriv 0.9.0'\n";info.assetName="kriv-0.9.0-linux-x86_64.AppImage";
#endif
#ifdef Q_OS_LINUX
        if(useCurrent) {
            context.platform=currentUpdatePlatform();
            context.appImage.clear();
            payload="synthetic portable archive";
            info.assetName="kriv-0.9.0-arch-portable-x86_64.tar.gz";
        }
#endif
        window.project=root.path()+"/owner-project.kriv";put(window.project,"original fixture project\n");
        info.version="0.9.0";info.size=payload.size();info.expectedSha256=QString::fromLatin1(digest(payload));
        info.page=QUrl("https://github.com/romantrnt/kriv/releases/tag/v0.9.0");
        info.download=QUrl("https://github.com/romantrnt/kriv/releases/download/v0.9.0/"+info.assetName);
        info.checksums=QUrl("https://github.com/romantrnt/kriv/releases/download/v0.9.0/SHA256SUMS");
        configure();window.show();
        installUpdateMenuForTest(&window,nullptr,&network,context,"0.8.0",[this](const UpdateInstallPlan &p,QString *error){
            ++launches;captured=p;if(!launchOk&&error)*error="Fixture system policy refused the helper";return launchOk;
        });
    }
    void configure() {
        const auto asset=[this](const QString &name,qint64 size,const QString &hash) {
            return QJsonObject{{"name",name},{"size",double(size)},{"digest","sha256:"+hash},
                {"browser_download_url","https://github.com/romantrnt/kriv/releases/download/v0.9.0/"+name}};
        };
        const QJsonArray assets{asset(info.assetName,payload.size(),info.expectedSha256),QJsonObject{{"name","SHA256SUMS"},{"browser_download_url",info.checksums.toString()}}};
        const auto metadata=QJsonDocument(QJsonObject{{"tag_name","v0.9.0"},{"draft",false},{"prerelease",false},{"html_url",info.page.toString()},
            {"body","A stable fixture release.\nSettings and projects are retained."},{"assets",assets}}).toJson();
        network.routes["https://api.github.com/repos/romantrnt/kriv/releases/latest"]={metadata};
        network.routes[info.checksums.toString()]={info.expectedSha256.toUtf8()+"  "+info.assetName.toUtf8()+"\n"};
        network.routes[info.download.toString()]={payload};
    }
    void check(){window.findChild<QAction *>("check-for-updates")->trigger();}
    QString state()const {auto *d=window.findChild<QDialog *>("update-dialog");return d?d->property("updateState").toString():QString();}
    QPushButton *button(const char *name){return window.findChild<QPushButton *>(name);}
    QString downloadPath()const{return context.cacheDirectory+"/0.9.0/"+info.assetName;}
};
void answer(QTimer &timer,QList<QMessageBox::StandardButton> choices) {
    QObject::connect(&timer,&QTimer::timeout,&timer,[&timer,choices=std::move(choices)]()mutable{
        auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if(!box||choices.isEmpty())return;
        const auto choice=choices.takeFirst();if(auto *button=box->button(choice))button->click();
        if(choices.isEmpty())timer.stop();
    });timer.start(10);
}
}
class UpdateCenterTest:public QObject {
    Q_OBJECT
    QTemporaryDir profile;
private slots:
    void initTestCase(){
        QApplication::setOrganizationName("kriv-update-fixtures");QApplication::setApplicationName("update-center-tests");QApplication::setApplicationVersion("0.8.0");
        QApplication::setQuitOnLastWindowClosed(false);
        QSettings::setDefaultFormat(QSettings::IniFormat);QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,profile.path());
    }
    void init(){QSettings().clear();}
    void disablingStartupNotificationsCancelsTheScheduledCheck() {
        QSettings().setValue("updates/notifyOnStartup",true);
        Fixture f;
        f.window.findChild<QAction *>("notify-about-updates")->setChecked(false);
        QTest::qWait(8100);
        QCOMPARE(f.network.requested.size(),0);
        QVERIFY(!QSettings().value("updates/notifyOnStartup").toBool());
    }
#ifdef Q_OS_LINUX
    void portableArchiveKeepsItsBundledDependencies() {
        const auto previous=qgetenv("KRIV_INSTALL_KIND");
        qputenv("KRIV_INSTALL_KIND","arch-portable");
        Fixture f(true);
        if(previous.isNull())qunsetenv("KRIV_INSTALL_KIND");else qputenv("KRIV_INSTALL_KIND",previous);
        QCOMPARE(f.context.platform,UpdatePlatform::LinuxArchPortable);
        f.window.dirty=true;
        f.check();QTRY_COMPARE(f.state(),QString("available"));
        QVERIFY(f.window.findChild<QLabel *>("update-package")->text().contains(f.info.assetName));
        f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        QCOMPARE(get(f.downloadPath()),f.payload);
        QVERIFY(f.button("save-update-copy")->isVisible());
        QVERIFY(!f.button("install-update")->isEnabled());
        QCOMPARE(f.launches,0);QCOMPARE(f.window.closes,0);
        QVERIFY(f.window.dirty);
    }
#endif
    void oneWindowShowsVersionsAndNotes() {
        Fixture f;f.check();QTRY_COMPARE(f.state(),QString("available"));
        QVERIFY(f.window.findChild<QLabel *>("installed-version")->text().contains("0.8.0"));
        QVERIFY(f.window.findChild<QLabel *>("available-version")->text().contains("0.9.0"));
        QVERIFY(f.window.findChild<QPlainTextEdit *>("update-release-notes")->toPlainText().contains("stable fixture"));
        QCOMPARE(f.network.requested.first(),QString("https://api.github.com/repos/romantrnt/kriv/releases/latest"));
        for(const auto &url:f.network.requested)QVERIFY(url.startsWith("https://github.com/romantrnt/kriv/releases/")||url=="https://api.github.com/repos/romantrnt/kriv/releases/latest");
        QVERIFY(!QSettings().value("updates/notifyOnStartup",false).toBool());
        QVERIFY(!f.button("install-update")->isEnabled());
    }
    void upToDateAndNetworkAreDistinct() {
        Fixture f;auto d=QJsonDocument::fromJson(f.network.routes.value("https://api.github.com/repos/romantrnt/kriv/releases/latest").body).object();
        d["tag_name"]="v0.8.0";d["html_url"]="https://github.com/romantrnt/kriv/releases/tag/v0.8.0";
        f.network.routes["https://api.github.com/repos/romantrnt/kriv/releases/latest"]={QJsonDocument(d).toJson()};
        f.check();QTRY_COMPARE(f.state(),QString("up-to-date"));
        f.network.routes["https://api.github.com/repos/romantrnt/kriv/releases/latest"]={{},0,QNetworkReply::HostNotFoundError};
        f.button("check-update-now")->click();QTRY_COMPARE(f.state(),QString("no-network"));
        QVERIFY(!f.button("install-update")->isEnabled());QCOMPARE(f.launches,0);
    }
    void pacmanNeverOffersInstaller() {
        QTemporaryDir root;Window window;Network network;UpdateInstallContext context{UpdatePlatform::LinuxManaged,"/opt/kriv/kriv-qt",{},root.path(),999999999};
        network.routes["https://api.github.com/repos/romantrnt/kriv/releases/latest"]={QJsonDocument(QJsonObject{{"tag_name","v0.9.0"},{"draft",false},{"prerelease",false},
            {"html_url","https://github.com/romantrnt/kriv/releases/tag/v0.9.0"},{"body","Managed fixture"}}).toJson()};
        installUpdateMenuForTest(&window,nullptr,&network,context,"0.8.0");window.findChild<QAction *>("check-for-updates")->trigger();
        QTRY_COMPARE(window.findChild<QDialog *>("update-dialog")->property("updateState").toString(),QString("managed"));
        QVERIFY(window.findChild<QLabel *>("update-status")->text().contains("pacman"));
        QVERIFY(!window.findChild<QPushButton *>("install-update")->isEnabled());QCOMPARE(network.requested.size(),1);
    }
    void corruptAndCancelledDownloadsDoNotReplaceCache() {
        Fixture f;put(f.downloadPath(),"previous verified fixture\n");
        f.network.routes[f.info.download.toString()]={"corrupted fixture"};
        f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("verification-error"));
        QCOMPARE(get(f.downloadPath()),QByteArray("previous verified fixture\n"));QCOMPARE(f.launches,0);
        f.network.routes[f.info.download.toString()]={f.payload,200,QNetworkReply::NoError,1,30};
        f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("downloading"));f.button("cancel-update")->click();
        QTRY_COMPARE(f.state(),QString("cancelled"));QTest::qWait(80);
        QCOMPARE(get(f.downloadPath()),QByteArray("previous verified fixture\n"));QCOMPARE(f.launches,0);
    }
    void finalConfirmationCancelDoesNotCloseProject() {
        Fixture f;f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        QTimer timer;answer(timer,{QMessageBox::Cancel});f.button("install-update")->click();
        QCOMPARE(f.launches,0);QCOMPARE(f.window.closes,0);QVERIFY(f.window.isVisible());QCOMPARE(f.state(),QString("ready"));
    }
    void unsavedCancelThenSaveAndExplicitHandoff() {
        Fixture f;f.window.dirty=true;QSettings().setValue("fixture/grid",true);
        f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        const auto original=get(f.context.appImage);
        {QTimer timer;answer(timer,{QMessageBox::Ok,QMessageBox::Cancel});f.button("install-update")->click();}
        QCOMPARE(f.launches,0);QVERIFY(f.window.dirty);QVERIFY(f.window.isVisible());QCOMPARE(get(f.window.project),QByteArray("original fixture project\n"));
        {QTimer timer;answer(timer,{QMessageBox::Ok,QMessageBox::Save});f.button("install-update")->click();}
        QCOMPARE(f.launches,1);QVERIFY(f.captured.error.isEmpty());QVERIFY(!f.window.isVisible());QCOMPARE(get(f.window.project),QByteArray("saved fixture project\n"));
        QCOMPARE(get(f.context.appImage),original);QVERIFY(QSettings().value("fixture/grid").toBool());QCOMPARE(QSettings().value("fixture/workspace").toString(),QString("retained"));
        abandonUpdateInstall(f.captured);
    }
    void failedHelperLaunchRestoresTheOpenApplication() {
        Fixture f;f.launchOk=false;f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        QTimer timer;answer(timer,{QMessageBox::Ok});f.button("install-update")->click();
        QCOMPARE(f.launches,1);QCOMPARE(f.state(),QString("install-error"));QVERIFY(f.window.isVisible());QCOMPARE(get(f.window.project),QByteArray("original fixture project\n"));
    }
    void stagedFileTamperCannotBeInstalled() {
        Fixture f;f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        put(f.downloadPath(),"modified after verification");f.button("install-update")->click();
        QCOMPARE(f.state(),QString("verification-error"));QCOMPARE(f.launches,0);QCOMPARE(f.window.closes,0);
    }
    void readOnlyAppImageHasVerifiedCopyFallback() {
#ifndef Q_OS_LINUX
        QSKIP("Linux filesystem installation case");
#else
        Fixture f;QFile::setPermissions(f.context.appImage,QFile::ReadOwner|QFile::ExeOwner);
        f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        QVERIFY(!f.button("install-update")->isEnabled());QVERIFY(f.button("save-update-copy")->isVisible());QCOMPARE(f.launches,0);
        QFile::setPermissions(f.context.appImage,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
#endif
    }
    void verifiedCopyFallbackIsUsableAndProtectsCurrentApplication() {
        Fixture f;f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        QString error;const auto destination=f.root.path()+"/new-copy/"+f.info.assetName;QDir().mkpath(QFileInfo(destination).absolutePath());
        QVERIFY2(saveVerifiedUpdateCopy(f.downloadPath(),destination,f.info,f.context,&error),qPrintable(error));
        QCOMPARE(digest(get(destination)),f.info.expectedSha256.toLatin1());
#ifdef Q_OS_LINUX
        QVERIFY(QFileInfo(destination).isExecutable());
        const auto protectedPath=f.context.appImage;
#else
        const auto protectedPath=f.context.executable;
#endif
        const auto original=digest(get(protectedPath));
        QVERIFY(!saveVerifiedUpdateCopy(f.downloadPath(),protectedPath,f.info,f.context,&error));
        QCOMPARE(digest(get(protectedPath)),original);QCOMPARE(f.launches,0);
    }
    void linuxAtomicReplacementAndRecovery_data() {
        QTest::addColumn<QString>("mode");
        QTest::newRow("successful-confirmed-start")<<"success";
        QTest::newRow("wrong-version-keeps-original")<<"wrong-version";
        QTest::newRow("startup-failure-restores-original")<<"crash";
        QTest::newRow("tampered-stage-keeps-original")<<"tamper";
    }
    void linuxAtomicReplacementAndRecovery() {
#ifndef Q_OS_LINUX
        QSKIP("Linux helper fixtures");
#else
        QFETCH(QString,mode);QTemporaryDir root;
        const auto cache=root.path()+"/profile/updates",target=root.path()+"/Application.AppImage",package=root.path()+"/download.AppImage";
        const auto result=cache+"/last-result.json";
        const auto old=QByteArray("#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'kriv 0.8.0'; exit; fi\nexit 0\n");
        put(target,old,true);
        QByteArray next="#!/bin/sh\nif [ \"$1\" = --version ]; then echo 'kriv "+QByteArray(mode=="wrong-version"?"0.7.0":"0.9.0")+"'; exit; fi\n";
        if(mode=="success")next+="printf '0.9.0\\n' > '"+result.toUtf8()+".ready'\nsleep 3\n";
        else next+="exit 42\n";
        put(package,next,true);put(root.path()+"/project.kriv","owner project");put(root.path()+"/preferences.ini","grid=true\n");
        UpdateInfo info;info.version="0.9.0";info.size=next.size();info.expectedSha256=QString::fromLatin1(digest(next));
        UpdateInstallContext context{UpdatePlatform::LinuxAppImage,"/fixture/old",target,cache,999999999};
        context.scriptAppImageFixture=true;
        auto plan=prepareUpdateInstall(context,info,package);QVERIFY2(plan.error.isEmpty(),qPrintable(plan.error));
        if(mode=="tamper")put(plan.stagedImage,"changed");
        QProcess helper;helper.start(plan.program,plan.arguments);QVERIFY(helper.waitForStarted());QVERIFY(helper.waitForFinished(25000));
        const auto record=QJsonDocument::fromJson(get(result)).object();
        if(mode=="success"){QCOMPARE(record["state"].toString(),QString("completed"));QCOMPARE(get(target),next);QCOMPARE(get(plan.backupImage),old);}
        else {QCOMPARE(record["state"].toString(),QString("failed"));QCOMPARE(get(target),old);}
        QCOMPARE(get(root.path()+"/project.kriv"),QByteArray("owner project"));QCOMPARE(get(root.path()+"/preferences.ini"),QByteArray("grid=true\n"));
#endif
    }
    void windowsNativeHelperFixtures_data() {
        QTest::addColumn<QString>("mode");
        QTest::newRow("ordinary-setup-and-restart")<<"success";
        QTest::newRow("cancel-wizard-and-reopen-old")<<"cancel";
        QTest::newRow("corrupt-package-is-never-launched")<<"corrupt";
    }
    void windowsNativeHelperFixtures() {
#ifndef Q_OS_WIN
        QSKIP("Windows native ShellExecute helper fixtures");
#else
        QFETCH(QString,mode);QTemporaryDir root;const auto build=QApplication::applicationDirPath();
        const auto fixtureApp=build+"/fixture-app.exe",fixtureSetup=build+"/fixture-setup.exe";
        QVERIFY(QFileInfo::exists(fixtureApp));QVERIFY(QFileInfo::exists(fixtureSetup));
        const auto install=root.path()+"/fixture install";QDir().mkpath(install);
        const auto exe=install+"/kriv-qt.exe",package=root.path()+"/fixture-setup.exe",result=root.path()+"/result.json";
        QVERIFY(QFile::copy(fixtureApp,exe));QVERIFY(QFile::copy(fixtureApp,root.path()+"/next-app.exe"));QVERIFY(QFile::copy(fixtureSetup,package));
        put(install+"/version.txt","0.8.0\n");put(install+"/owner-project.kriv","owner project");put(install+"/preferences.ini","grid=true\n");
        const auto expected=QString::fromLatin1(digest(get(package)));
        if(mode=="cancel")put(root.path()+"/cancel-install.flag","cancel the disposable fixture wizard");
        if(mode=="corrupt")put(package,"corrupted fixture setup");
        QProcess helper;helper.start(build+"/kriv-update-helper.exe",{"--parent","999999999","--package",package,"--sha256",expected,
            "--version","0.9.0","--installed-exe",exe,"--result",result});
        QVERIFY(helper.waitForStarted());QVERIFY2(helper.waitForFinished(25000),qPrintable(helper.errorString()));
        const auto record=QJsonDocument::fromJson(get(result)).object();
        if(mode=="success"){QCOMPARE(record["state"].toString(),QString("completed"));QCOMPARE(get(install+"/version.txt"),QByteArray("0.9.0\n"));QTRY_COMPARE(get(install+"/started.txt"),QByteArray("0.9.0"));}
        else {QCOMPARE(record["state"].toString(),mode=="cancel"?QString("cancelled"):QString("failed"));QCOMPARE(get(install+"/version.txt"),QByteArray("0.8.0\n"));QTRY_COMPARE(get(install+"/started.txt"),QByteArray("0.8.0"));}
        if(mode=="corrupt")QVERIFY(!QFileInfo::exists(root.path()+"/setup-arguments.txt"));
        else {const auto arguments=get(root.path()+"/setup-arguments.txt");QVERIFY(arguments.contains("/D="));QVERIFY(!QRegularExpression("(^|\\s)/S(\\s|$)",QRegularExpression::CaseInsensitiveOption).match(QString::fromUtf8(arguments)).hasMatch());}
        QCOMPARE(get(install+"/owner-project.kriv"),QByteArray("owner project"));QCOMPARE(get(install+"/preferences.ini"),QByteArray("grid=true\n"));
        QTest::qWait(500); // Only the self-closing fixture window, never a user's process.
#endif
    }
    void windowsShowsUnsignedPublisherAndKeepsInternetMark() {
#ifndef Q_OS_WIN
        QSKIP("Windows publisher/Internet-zone metadata");
#else
        Fixture f;f.check();QTRY_COMPARE(f.state(),QString("available"));f.button("download-update")->click();QTRY_COMPARE(f.state(),QString("ready"));
        QVERIFY(get(f.downloadPath()+":Zone.Identifier").contains("ZoneId=3"));
        QVERIFY(f.window.findChild<QLabel *>("update-signature")->text().contains("unsigned"));
#endif
    }
    void onlyVisibleNewVersionAcknowledgesItsOwnStartup() {
#ifndef Q_OS_LINUX
        QSKIP("AppImage startup protocol");
#else
        QTemporaryDir root;const auto result=root.path()+"/last-result.json";
        put(result,QJsonDocument(QJsonObject{{"state","restarting"},{"version","0.9.0"}}).toJson());
        Window window;window.show();Network network;UpdateInstallContext context{UpdatePlatform::LinuxAppImage,"/fixture",{},root.path(),999999999};
        installUpdateMenuForTest(&window,nullptr,&network,context,"0.9.0");
        QTRY_COMPARE(get(result+".ready"),QByteArray("0.9.0\n"));QCOMPARE(network.requested.size(),0);
#endif
    }
};
QTEST_MAIN(UpdateCenterTest)
#include "test_center.moc"
