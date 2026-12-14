#pragma once
#include "update_service.hpp"
#include <QStringList>
#include <functional>
class QNetworkAccessManager;
namespace kriv {
struct UpdateInstallContext {
    UpdatePlatform platform=UpdatePlatform::Unsupported;
    QString executable,appImage,cacheDirectory;
    qint64 parentPid=0;
#ifdef KRIV_UPDATE_TESTING
    bool scriptAppImageFixture=false;
#endif
};
struct UpdateInstallPlan {
    QString program,resultPath,stagedImage,backupImage;
    QStringList arguments,temporaryFiles;
    QString error;
};
UpdateInstallContext updateInstallContext(UpdatePlatform platform);
bool prepareUpdateCache(const UpdateInstallContext &context,QString *error);
QString selfUpdateUnavailable(const UpdateInstallContext &context);
bool verifyUpdateFile(const QString &path,const UpdateInfo &info,QString *error);
bool markUpdateInternetZone(const QString &path,const UpdateInfo &info,QString *error);
bool saveVerifiedUpdateCopy(const QString &source,const QString &destination,const UpdateInfo &info,const UpdateInstallContext &context,QString *error);
QString updatePublisherSignature(const QString &path,QString *error);
UpdateInstallPlan prepareUpdateInstall(const UpdateInstallContext &context,const UpdateInfo &info,const QString &verifiedPackage);
void abandonUpdateInstall(const UpdateInstallPlan &plan);
bool launchUpdateInstall(const UpdateInstallPlan &plan,QString *error);
#ifdef KRIV_UPDATE_TESTING
void installUpdateMenuForTest(QMainWindow *,QMenu *,QNetworkAccessManager *,const UpdateInstallContext &,const QString &,std::function<bool(const UpdateInstallPlan &,QString *)> launcher={});
#endif
}
