#pragma once
#include <QByteArray>
#include <QString>
#include <QUrl>
class QMainWindow;
class QMenu;
namespace kriv {
enum class UpdatePlatform { WindowsInstaller, WindowsPortable, LinuxAppImage, LinuxArchArchive, LinuxManaged, Unsupported, LinuxArchPortable };
UpdatePlatform currentUpdatePlatform();
struct UpdateInfo {
    QString version, assetName, expectedSha256;
    QUrl page, download, checksums;
    qint64 size=0;
    bool managed=false;
    QString notes;
};
struct UpdateCheck { bool newer=false; UpdateInfo release; QString error; };
UpdateCheck inspectRelease(const QByteArray &json,const QString &current,UpdatePlatform platform);
QString releaseChecksum(const QByteArray &text,const QString &assetName,QString *error);
bool verifiedUpdateDigest(qint64 size,const QByteArray &digest,const UpdateInfo &info);
bool permittedUpdateDownload(const QUrl &url);
// Optional target lets the UX owner move these actions into Help without changing the service.
void installUpdateMenu(QMainWindow *window,QMenu *target=nullptr);
}
