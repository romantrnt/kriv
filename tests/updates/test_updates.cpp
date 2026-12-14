#include "update_service.hpp"
#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
using namespace kriv;
namespace {
QByteArray release(const QStringList &names,const QString &version="0.8.0") {
    QJsonArray assets;
    for(const auto &name:names)assets.append(QJsonObject{
        {"name",name},{"size",12},{"digest","sha256:"+QString(64,'a')},
        {"browser_download_url","https://github.com/romantrnt/kriv/releases/download/v"+version+"/"+name}});
    return QJsonDocument(QJsonObject{{"tag_name","v"+version},{"draft",false},{"prerelease",false},
        {"html_url","https://github.com/romantrnt/kriv/releases/tag/v"+version},{"assets",assets}}).toJson();
}
QStringList packages() {return {"kriv-0.8.0-windows-x64-setup.exe","kriv-0.8.0-windows-x64.zip",
    "kriv-0.8.0-linux-x86_64.AppImage","kriv-0.8.0-arch-x86_64.tar.gz","kriv-0.8.0-arch-portable-x86_64.tar.gz","SHA256SUMS"};}
}
class UpdatesTest:public QObject {
    Q_OBJECT
    QTemporaryDir settings;
private slots:
    void initTestCase() {
        QApplication::setOrganizationName("kriv-update-tests");
        QApplication::setApplicationName("kriv-update-tests");
        QApplication::setApplicationVersion("0.8.0");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,settings.path());
    }
    void platformsStaySeparate() {
        const auto json=release(packages());
        for(const auto &row:QList<QPair<UpdatePlatform,QString>>{
            {UpdatePlatform::WindowsInstaller,"kriv-0.8.0-windows-x64-setup.exe"},
            {UpdatePlatform::WindowsPortable,"kriv-0.8.0-windows-x64.zip"},
            {UpdatePlatform::LinuxAppImage,"kriv-0.8.0-linux-x86_64.AppImage"},
            {UpdatePlatform::LinuxArchPortable,"kriv-0.8.0-arch-portable-x86_64.tar.gz"},
            {UpdatePlatform::LinuxArchArchive,"kriv-0.8.0-arch-x86_64.tar.gz"}}) {
            const auto result=inspectRelease(json,"0.7.0",row.first);
            QVERIFY2(result.error.isEmpty(),qPrintable(result.error));QVERIFY(result.newer);
            QCOMPARE(result.release.assetName,row.second);
        }
        const auto managed=inspectRelease(json,"0.7.0",UpdatePlatform::LinuxManaged);
        QVERIFY(managed.newer);QVERIFY(managed.release.managed);QVERIFY(managed.release.download.isEmpty());
        QVERIFY(!inspectRelease(release({"kriv-0.8.0-windows-x64.zip"}),"0.7.0",UpdatePlatform::WindowsInstaller).error.isEmpty());
        QVERIFY(!inspectRelease(release({"kriv-0.8.0-arch-x86_64.tar.gz"}),"0.7.0",UpdatePlatform::LinuxAppImage).error.isEmpty());
    }
    void archArchiveFormatsCannotSubstituteForEachOther() {
        const auto thin=release({"kriv-0.8.0-arch-x86_64.tar.gz"});
        const auto full=release({"kriv-0.8.0-arch-portable-x86_64.tar.gz"});
        QVERIFY(!inspectRelease(thin,"0.7.0",UpdatePlatform::LinuxArchPortable).error.isEmpty());
        QVERIFY(!inspectRelease(full,"0.7.0",UpdatePlatform::LinuxArchArchive).error.isEmpty());
    }
    void stableNewerOnly() {
        QVERIFY(!inspectRelease(release(packages()),"0.8.0",UpdatePlatform::WindowsPortable).newer);
        QVERIFY(!inspectRelease(release(packages()),"0.9.0",UpdatePlatform::WindowsPortable).newer);
        QVERIFY(!inspectRelease(release(packages(),"0.9.0-rc.1"),"0.7.0",UpdatePlatform::WindowsPortable).error.isEmpty());
        auto json=QJsonDocument::fromJson(release(packages())).object();json["draft"]=true;
        QVERIFY(!inspectRelease(QJsonDocument(json).toJson(),"0.7.0",UpdatePlatform::WindowsPortable).error.isEmpty());
    }
    void rejectForeignAssets() {
        auto json=QJsonDocument::fromJson(release(packages())).object();
        auto assets=json["assets"].toArray();auto item=assets[1].toObject();
        item["browser_download_url"]="https://example.org/evil.exe";assets[1]=item;json["assets"]=assets;
        QVERIFY(!inspectRelease(QJsonDocument(json).toJson(),"0.7.0",UpdatePlatform::WindowsPortable).error.isEmpty());
        QVERIFY(!permittedUpdateDownload(QUrl("http://github.com/romantrnt/kriv")));
        QVERIFY(!permittedUpdateDownload(QUrl("https://github.com.example.org/file")));
        QVERIFY(!permittedUpdateDownload(QUrl("https://user@github.com/file")));
        QVERIFY(!permittedUpdateDownload(QUrl("file:///tmp/program")));
        QVERIFY(permittedUpdateDownload(QUrl("https://release-assets.githubusercontent.com/file?token=signed")));
    }
    void checksumsMustBeUniqueAndExact() {
        QString error;const auto name="kriv-0.8.0-windows-x64.zip";
        const auto line=QByteArray(64,'a')+"  "+name+"\r\n";
        QCOMPARE(releaseChecksum(line,name,&error),QString(64,'a'));QVERIFY(error.isEmpty());
        QVERIFY(releaseChecksum(line+line,name,&error).isEmpty());QVERIFY(!error.isEmpty());
        QVERIFY(releaseChecksum(line,"other.zip",&error).isEmpty());
        QVERIFY(releaseChecksum(QByteArray(64,'z')+"  "+name+"\n",name,&error).isEmpty());
    }
    void integrityRejectsTamperAndTruncation() {
        UpdateInfo info;const QByteArray original="verified package";
        info.size=original.size();info.expectedSha256=QString::fromLatin1(QCryptographicHash::hash(original,QCryptographicHash::Sha256).toHex());
        QVERIFY(verifiedUpdateDigest(original.size(),QCryptographicHash::hash(original,QCryptographicHash::Sha256),info));
        QVERIFY(!verifiedUpdateDigest(original.size()-1,QCryptographicHash::hash(original,QCryptographicHash::Sha256),info));
        QVERIFY(!verifiedUpdateDigest(original.size(),QCryptographicHash::hash("tampered package",QCryptographicHash::Sha256),info));
    }
    void noNotificationsUnlessOptedIn() {
        QSettings().clear();QMainWindow window;QMenu help("Help",&window);
        installUpdateMenu(&window,&help);
        auto *notify=window.findChild<QAction *>("notify-about-updates");
        QVERIFY(notify);QVERIFY(!notify->isChecked());
        QVERIFY(window.findChild<QAction *>("check-for-updates"));
        notify->setChecked(true);QVERIFY(QSettings().value("updates/notifyOnStartup").toBool());
        notify->setChecked(false);QVERIFY(!QSettings().value("updates/notifyOnStartup").toBool());
    }
    void manualLiveCheck() {
        if(!qEnvironmentVariableIsSet("KRIV_UPDATE_LIVE"))QSKIP("Explicit opt-in for live GitHub request");
        QSettings().clear();QMainWindow window;installUpdateMenu(&window);
        window.findChild<QAction *>("check-for-updates")->trigger();
        auto *status=window.findChild<QLabel *>("update-status");QVERIFY(status);
        QTRY_VERIFY_WITH_TIMEOUT(!status->text().startsWith("Checking GitHub Releases"),45000);
        QCOMPARE(status->text(),QString("No newer stable release is available."));
    }
};
QTEST_MAIN(UpdatesTest)
#include "test_updates.moc"
