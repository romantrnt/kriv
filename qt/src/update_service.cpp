#include "update_service.hpp"
#include "update_install.hpp"
#include <QPlainTextEdit>
#include <QMessageBox>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QVBoxLayout>
#include <QVersionNumber>
#include <QRegularExpression>
#include <functional>
#include <memory>
namespace kriv {
namespace {
const QString repository=QStringLiteral("https://github.com/romantrnt/kriv/");
QString text(const char *en,const char *ru,const char *zh) {
    return QString::fromUtf8(QLocale().language()==QLocale::Russian?ru:
        QLocale().language()==QLocale::Chinese?zh:en);
}
bool stableVersion(const QString &s) {
    static const QRegularExpression pattern(QStringLiteral("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$"));
    return pattern.match(s).hasMatch();
}
bool sha256(const QString &s) {
    static const QRegularExpression pattern(QStringLiteral("^[0-9a-fA-F]{64}$"));
    return pattern.match(s).hasMatch();
}
QString assetUrl(const QString &tag,const QString &name) {
    return repository+"releases/download/"+tag+"/"+name;
}
} // namespace
UpdatePlatform currentUpdatePlatform() {
    const auto arch=QSysInfo::buildCpuArchitecture().toLower();
    if(arch!="x86_64"&&arch!="amd64")return UpdatePlatform::Unsupported;
#ifdef Q_OS_WIN
    return QFileInfo::exists(QApplication::applicationDirPath()+"/kriv-installation.ini")
        ?UpdatePlatform::WindowsInstaller:UpdatePlatform::WindowsPortable;
#elif defined(Q_OS_LINUX)
    const auto kind=qEnvironmentVariable("KRIV_INSTALL_KIND");
    if(kind=="arch-portable")return UpdatePlatform::LinuxArchPortable;
    if(!qEnvironmentVariableIsEmpty("APPIMAGE")||kind=="appimage")
        return UpdatePlatform::LinuxAppImage;
    const auto appdir=QFileInfo(QApplication::applicationDirPath()).canonicalFilePath();
    if(kind=="pacman"||
       (appdir=="/opt/kriv"&&!QDir("/var/lib/pacman/local").entryList({"kriv-*"},QDir::Dirs|QDir::NoDotAndDotDot).isEmpty()))
        return UpdatePlatform::LinuxManaged;
    // Older portable launchers used the same marker as the system-library
    // archive. Never swap a bundled Qt/OIIO kit for that smaller package.
    if(QFileInfo::exists(appdir+"/ARCH-RUNTIME.txt")||kind=="arch-archive") {
        if(QFileInfo::exists(appdir+"/lib/libQt6Core.so.6"))
            return UpdatePlatform::LinuxArchPortable;
        return UpdatePlatform::LinuxArchArchive;
    }
    return UpdatePlatform::Unsupported;
#else
    return UpdatePlatform::Unsupported;
#endif
}
bool permittedUpdateDownload(const QUrl &url) {
    const auto host=url.host().toLower();
    return url.isValid()&&url.scheme()=="https"&&url.userInfo().isEmpty()
        &&(url.port()==-1||url.port()==443)
        &&(host=="github.com"||host=="release-assets.githubusercontent.com"||host=="objects.githubusercontent.com");
}
UpdateCheck inspectRelease(const QByteArray &bytes,const QString &current,UpdatePlatform platform) {
    UpdateCheck result;
    if(bytes.size()>2*1024*1024){result.error="Release metadata is too large.";return result;}
    QJsonParseError error;
    const auto document=QJsonDocument::fromJson(bytes,&error);
    if(error.error!=QJsonParseError::NoError||!document.isObject()){result.error="Invalid release metadata.";return result;}
    const auto json=document.object();
    const auto tag=json.value("tag_name").toString();
    const auto version=tag.startsWith('v')?tag.mid(1):QString();
    if(!stableVersion(current)||!stableVersion(version)||!json.value("draft").isBool()||!json.value("prerelease").isBool()
       ||json.value("draft").toBool()||json.value("prerelease").toBool()
       ||json.value("html_url").toString()!=repository+"releases/tag/"+tag) {
        result.error="The release is not a stable kriv version.";return result;
    }
    result.release.version=version;result.release.page=QUrl(repository+"releases/tag/"+tag);
    result.release.notes=json.value("body").toString().left(256*1024);
    result.release.managed=platform==UpdatePlatform::LinuxManaged;
    if(QVersionNumber::fromString(version)<=QVersionNumber::fromString(current))return result;
    if(platform==UpdatePlatform::LinuxManaged) {
        result.newer=true;result.release.version=version;
        result.release.page=QUrl(repository+"releases/tag/"+tag);
        result.release.managed=true;return result;
    }
    QStringList names;
    if(platform==UpdatePlatform::WindowsInstaller)names={QString("kriv-%1-windows-x64-setup.exe").arg(version)};
    if(platform==UpdatePlatform::WindowsPortable)names={QString("kriv-%1-windows-x64.zip").arg(version)};
    if(platform==UpdatePlatform::LinuxAppImage)names={QString("kriv-%1-linux-x86_64.AppImage").arg(version)};
    if(platform==UpdatePlatform::LinuxArchArchive)names={QString("kriv-%1-arch-x86_64.tar.gz").arg(version)};
    if(platform==UpdatePlatform::LinuxArchPortable)names={QString("kriv-%1-arch-portable-x86_64.tar.gz").arg(version)};
    if(names.isEmpty()){result.error="No update package for this platform.";return result;}
    QJsonObject asset; QUrl checksums;
    const auto assets=json.value("assets").toArray();
    for(const auto &value:assets) {
        const auto item=value.toObject();
        if(item.value("name").toString()=="SHA256SUMS") {
            if(!checksums.isEmpty()||item.value("browser_download_url").toString()!=assetUrl(tag,"SHA256SUMS")) {
                result.error="Invalid checksum asset.";return result;
            }
            checksums=QUrl(assetUrl(tag,"SHA256SUMS"));
        }
    }
    for(const auto &name:names) {
        for(const auto &value:assets) {
            const auto item=value.toObject();
            if(item.value("name").toString()!=name)continue;
            if(!asset.isEmpty()){result.error="Duplicate update asset.";return result;}
            asset=item;
        }
        if(!asset.isEmpty())break;
    }
    if(asset.isEmpty()){result.error="No compatible package in this release. Open the release page to review its supported platforms.";return result;}
    const auto name=asset.value("name").toString();
    const auto size=asset.value("size").toDouble();
    if(asset.value("browser_download_url").toString()!=assetUrl(tag,name)||size<1||size>4.*1024*1024*1024||size!=qint64(size)) {
        result.error="Invalid update download.";return result;
    }
    QString expected;
    const auto digest=asset.value("digest").toString();
    if(!digest.isEmpty()) {
        if(!digest.startsWith("sha256:")||!sha256(digest.mid(7))){result.error="Invalid GitHub SHA-256 digest.";return result;}
        expected=digest.mid(7).toLower();
    }
    if(expected.isEmpty()&&checksums.isEmpty()){result.error="This release has no integrity information for the package.";return result;}
    result.newer=true;
    result.release={version,name,expected,QUrl(repository+"releases/tag/"+tag),QUrl(assetUrl(tag,name)),checksums,qint64(size)};
    result.release.notes=json.value("body").toString().left(256*1024);
    return result;
}
bool verifiedUpdateDigest(qint64 size,const QByteArray &digest,const UpdateInfo &info) {
    return size==info.size&&sha256(info.expectedSha256)&&digest.toHex()==info.expectedSha256.toLatin1();
}
QString releaseChecksum(const QByteArray &bytes,const QString &name,QString *error) {
    if(error)error->clear();
    if(bytes.size()>512*1024){if(error)*error="Checksum file is too large.";return {};}
    QString answer;
    const auto lines=QString::fromUtf8(bytes).split('\n');
    for(auto line:lines) {
        if(line.endsWith('\r'))line.chop(1);
        if(line.size()<67)continue;
        if(line.mid(66)!=name)continue;
        if(!answer.isEmpty()||!sha256(line.left(64))||line[64]!=' '||(line[65]!=' '&&line[65]!='*')) {
            if(error)*error="Ambiguous or invalid package checksum.";return {};
        }
        answer=line.left(64).toLower();
    }
    if(answer.isEmpty()&&error)*error="Package checksum is missing.";
    return answer;
}

namespace {
bool permittedNetwork(const QUrl &url) {
    return permittedUpdateDownload(url)||url==QUrl("https://api.github.com/repos/romantrnt/kriv/releases/latest");
}
using InstallerLauncher=std::function<bool(const UpdateInstallPlan &,QString *)>;
class UpdateService final:public QObject {
public:
    UpdateService(QMainWindow *window,QMenu *target,UpdateInstallContext context=updateInstallContext(currentUpdatePlatform()),
        QNetworkAccessManager *provided=nullptr,QString installed={},InstallerLauncher launcher={},bool quit=true)
        :QObject(window),owner(window),network(this),transport(provided?provided:&network),installContext(std::move(context)),
        installedVersion(installed.isEmpty()?QApplication::applicationVersion():installed),launch(launcher?std::move(launcher):launchUpdateInstall),quitAfterHandoff(quit) {
        if(!target) {
            target=window->menuBar()->addMenu(text("&Updates","&Обновления","更新(&U)"));
            target->setObjectName("updates-menu");
        }
        auto *check=target->addAction(text("Update center…","Центр обновлений…","更新中心…"));
        check->setObjectName("check-for-updates");
        connect(check,&QAction::triggered,this,[this]{ensureDialog();if(!active)checkRelease(true);});
        notify=target->addAction(text("Notify at startup","Уведомлять при запуске","启动时通知"));
        notify->setObjectName("notify-about-updates");notify->setCheckable(true);
        notify->setChecked(QSettings().value("updates/notifyOnStartup",false).toBool());
        connect(notify,&QAction::toggled,this,[](bool on){QSettings().setValue("updates/notifyOnStartup",on);});
        QTimer::singleShot(500,this,[this]{acknowledgeStartup();});
        if(notify->isChecked()) {
            const auto last=QSettings().value("updates/lastCheck").toDateTime();
            if(!last.isValid()||last.secsTo(QDateTime::currentDateTimeUtc())>=24*60*60)
                QTimer::singleShot(8000,this,[this]{
                    if(!notify->isChecked()||dialog)return;
                    const auto recent=QSettings().value("updates/lastCheck").toDateTime();
                    if(!recent.isValid()||recent.secsTo(QDateTime::currentDateTimeUtc())>=24*60*60)checkRelease(false);
                });
        }
    }
private:
    QMainWindow *owner;
    QNetworkAccessManager network;
    QNetworkAccessManager *transport;
    UpdateInstallContext installContext;
    QString installedVersion;
    InstallerLauncher launch;
    bool quitAfterHandoff;
    QAction *notify=nullptr;
    QPointer<QNetworkReply> active;
    QPointer<QDialog> dialog;
    QPointer<QLabel> status,available,packageLabel,signature,lastInstall;
    QPointer<QPlainTextEdit> notes;
    QPointer<QPushButton> downloadButton,installButton,checkButton,cancelButton,copyButton;
    QPointer<QProgressBar> progress;
    UpdateInfo info;
    std::unique_ptr<QSaveFile> destination;
    std::unique_ptr<QCryptographicHash> hash;
    QString destinationPath,transferError,state="idle",lastStatus;
    qint64 received=0;
    quint64 operation=0;
    bool manual=false,newer=false,verified=false;
    void ensureDialog() {
        if(dialog){dialog->show();dialog->raise();dialog->activateWindow();return;}
        dialog=new QDialog(owner);dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(text("kriv update center","Центр обновлений kriv","kriv 更新中心"));
        dialog->setObjectName("update-dialog");
        auto *layout=new QVBoxLayout(dialog);
        auto *installed=new QLabel(text("Installed: ","Установлено: ","已安装：")+installedVersion,dialog);
        installed->setObjectName("installed-version");layout->addWidget(installed);
        available=new QLabel(dialog);available->setObjectName("available-version");layout->addWidget(available);
        packageLabel=new QLabel(dialog);packageLabel->setObjectName("update-package");packageLabel->setWordWrap(true);layout->addWidget(packageLabel);
        auto *source=new QLabel("<a href=\"https://github.com/romantrnt/kriv/releases\">GitHub Releases | romantrnt/kriv</a>",dialog);source->setOpenExternalLinks(true);
        layout->addWidget(source);
        auto *location=new QLabel(text("This installation: ","Эта установка: ","当前安装：")+(installContext.platform==UpdatePlatform::LinuxAppImage?installContext.appImage:QFileInfo(installContext.executable).absolutePath()),dialog);location->setObjectName("update-install-location");location->setTextFormat(Qt::PlainText);location->setWordWrap(true);layout->addWidget(location);
        status=new QLabel(dialog);status->setObjectName("update-status");status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);status->setTextInteractionFlags(Qt::TextSelectableByMouse);layout->addWidget(status);
        notes=new QPlainTextEdit(dialog);notes->setObjectName("update-release-notes");notes->setReadOnly(true);
        notes->setPlaceholderText(text("Release notes will appear here.","Здесь появятся заметки релиза.","此处显示版本说明。"));
        notes->setMinimumHeight(150);layout->addWidget(notes);
        signature=new QLabel(dialog);signature->setObjectName("update-signature");signature->setWordWrap(true);layout->addWidget(signature);
        lastInstall=new QLabel(dialog);lastInstall->setObjectName("last-update-result");lastInstall->setWordWrap(true);layout->addWidget(lastInstall);
        progress=new QProgressBar(dialog);progress->setObjectName("update-progress");progress->hide();layout->addWidget(progress);
        auto *notifyBox=new QCheckBox(text("Notify about stable updates at startup","Уведомлять о стабильных обновлениях при запуске","启动时通知稳定版本更新"),dialog);
        notifyBox->setChecked(notify->isChecked());notifyBox->setObjectName("update-notifications");
        connect(notifyBox,&QCheckBox::toggled,notify,&QAction::setChecked);
        connect(notify,&QAction::toggled,notifyBox,&QCheckBox::setChecked);layout->addWidget(notifyBox);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,dialog);
        checkButton=buttons->addButton(text("Check","Проверить","检查"),QDialogButtonBox::ActionRole);checkButton->setObjectName("check-update-now");
        downloadButton=buttons->addButton(text("Download update","Скачать обновление","下载更新"),QDialogButtonBox::ActionRole);downloadButton->setObjectName("download-update");
        installButton=buttons->addButton(text("Update and restart","Обновить и перезапустить","更新并重启"),QDialogButtonBox::ActionRole);installButton->setObjectName("install-update");
        cancelButton=buttons->addButton(text("Cancel","Отменить","取消"),QDialogButtonBox::ActionRole);cancelButton->setObjectName("cancel-update");
        copyButton=new QPushButton(text("Save verified copy…","Сохранить проверенную копию…","保存已验证副本…"),dialog);copyButton->setObjectName("save-update-copy");
        connect(checkButton,&QPushButton::clicked,this,[this]{checkRelease(true);});
        connect(downloadButton,&QPushButton::clicked,this,[this]{download();});
        connect(installButton,&QPushButton::clicked,this,[this]{install();});
        connect(cancelButton,&QPushButton::clicked,this,[this]{cancel();});
        connect(copyButton,&QPushButton::clicked,this,[this]{saveCopy();});
        connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::close);
        connect(dialog,&QDialog::finished,this,[this]{if(active)cancel();});
        layout->addWidget(copyButton);layout->addWidget(buttons);dialog->resize(760,520);
        reflect();setState(state,lastStatus);dialog->show();
        readInstallResult();
    }
    void reflect() {
        if(available)available->setText(text("Latest stable: ","Последняя стабильная: ","最新稳定版：")+(info.version.isEmpty()?QString("—"):info.version));
        if(notes)notes->setPlainText(info.notes.left(256*1024));
        if(packageLabel)packageLabel->setText(info.managed?text("Managed by pacman","Управляется pacman","由 pacman 管理"):info.assetName);
        const bool busy=bool(active)||state=="installing";
        if(checkButton)checkButton->setEnabled(!busy);
        if(downloadButton)downloadButton->setEnabled(!busy&&newer&&!info.managed&&sha256(info.expectedSha256));
        if(installButton)installButton->setEnabled(!busy&&verified&&selfUpdateUnavailable(installContext).isEmpty());
        if(copyButton)copyButton->setVisible(verified&&!selfUpdateUnavailable(installContext).isEmpty());
        if(copyButton)copyButton->setEnabled(!busy&&verified);
        if(cancelButton)cancelButton->setEnabled(bool(active));
    }
    void setState(const QString &name,const QString &message) {
        state=name;lastStatus=message;
        if(status)status->setText(message);
        if(dialog)dialog->setProperty("updateState",name);
        reflect();
    }
    void fail(const QString &reason,const QString &name="check-error") {
        if(progress)progress->hide();
        if(manual||dialog)setState(name,reason);
    }
    void cancel() {
        ++operation;
        if(active){active->abort();active.clear();}
        if(destination)destination->cancelWriting();
        destination.reset();hash.reset();
        if(progress)progress->hide();
        setState("cancelled",text("Cancelled. No installation was changed.","Отменено. Установленная версия не менялась.","已取消，未更改安装。"));
    }
    QNetworkRequest request(const QUrl &url) {
        QNetworkRequest r(url);
        r.setRawHeader("User-Agent",("kriv/"+installedVersion+" update-center").toUtf8());
        r.setRawHeader("Accept-Encoding","identity");
        r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        r.setTransferTimeout(30000);return r;
    }
    void bytes(const QUrl &url,qint64 limit,std::function<void(QByteArray,QString,bool)> done,int redirects=0) {
        if(!permittedNetwork(url)||redirects>5){done({},"Untrusted update URL.",false);return;}
        const auto token=operation;
        auto *reply=transport->get(request(url));active=reply;reflect();
        auto body=std::make_shared<QByteArray>();
        connect(reply,&QNetworkReply::readyRead,this,[reply,body,limit]{body->append(reply->readAll());if(body->size()>limit)reply->abort();});
        connect(reply,&QNetworkReply::finished,this,[this,reply,body,limit,done,redirects,token] {
            if(active==reply)active.clear();
            body->append(reply->readAll());
            const auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto redirect=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto next=reply->url().resolved(redirect);
            const auto error=reply->error();const auto detail=reply->errorString();
            const auto limited=code==429||(code==403&&reply->rawHeader("X-RateLimit-Remaining")=="0");
            reply->deleteLater();if(token!=operation)return;
            if(body->size()>limit){done({},"Update response is too large.",false);return;}
            if(code>=300&&code<400&&!redirect.isEmpty()){bytes(next,limit,done,redirects+1);return;}
            if(limited){done({},text("GitHub request limit reached. Try again later.","Достигнут лимит запросов GitHub. Повторите позже.","已达到 GitHub 请求上限，请稍后重试。"),false);return;}
            if(code!=200||error!=QNetworkReply::NoError){done({},code>=400?QString("HTTP %1  %2").arg(code).arg(detail):detail,code==0);return;}
            done(*body,{},false);
        });
    }
    void checkRelease(bool explicitRequest) {
        if(active)return;
        if(explicitRequest)ensureDialog();
        manual=explicitRequest;++operation;info={};newer=false;verified=false;
        if(signature)signature->clear();
        setState("checking",text("Checking GitHub Releases…","Проверка GitHub Releases…","正在检查 GitHub Releases…"));
        if(progress){progress->setRange(0,0);progress->show();}
        QSettings().setValue("updates/lastCheck",QDateTime::currentDateTimeUtc());
        bytes(QUrl("https://api.github.com/repos/romantrnt/kriv/releases/latest"),2*1024*1024,
            [this](QByteArray body,QString error,bool offline) {
                if(!error.isEmpty()){
                    fail((offline?text("No network connection: ","Нет сети: ","无法连接网络："):text("Update check failed: ","Ошибка проверки: ","更新检查失败："))+error,offline?"no-network":"check-error");return;
                }
                const auto result=inspectRelease(body,installedVersion,installContext.platform);
                info=result.release;reflect();
                if(!result.error.isEmpty()){fail(result.error);return;}
                newer=result.newer;
                if(info.managed) {
                    if(manual||newer)ensureDialog();
                    if(progress)progress->hide();
                    setState("managed",text("This package is managed by pacman. Update it with the system package manager (pacman -Syu).",
                        "Пакет управляется pacman. Обновляйте его системным менеджером пакетов (pacman -Syu).",
                        "此软件包由 pacman 管理，请通过系统软件包管理器更新（pacman -Syu）。"));return;
                }
                if(!newer) {
                    if(progress)progress->hide();
                    if(manual)setState("up-to-date",text("No newer stable release is available.","Более новой стабильной версии нет.","暂无更新的稳定版本。"));
                    return;
                }
                if(!info.checksums.isEmpty()) {
                    bytes(info.checksums,512*1024,[this](QByteArray sums,QString error,bool offline) {
                        if(!error.isEmpty()){fail(error,offline?"no-network":"verification-error");return;}
                        QString problem;const auto expected=releaseChecksum(sums,info.assetName,&problem);
                        if(!problem.isEmpty()||(!info.expectedSha256.isEmpty()&&expected!=info.expectedSha256)){
                            fail(problem.isEmpty()?"GitHub digest and SHA256SUMS disagree.":problem,"verification-error");return;
                        }
                        info.expectedSha256=expected;ready();
                    });
                } else ready();
            });
    }
    void ready() {
        if(!sha256(info.expectedSha256)){fail("Missing package SHA-256.","verification-error");return;}
        ensureDialog();if(progress)progress->hide();
        setState("available",text("A stable update is available. Download it here before installing.",
            "Доступно стабильное обновление. Скачайте его здесь перед установкой.",
            "有稳定版更新，请先在此处下载再安装。"));
    }
    void download() {
        if(active||!sha256(info.expectedSha256)||!newer)return;
        QString cacheError;if(!prepareUpdateCache(installContext,&cacheError)){fail(cacheError,"download-error");return;}
        const auto folder=installContext.cacheDirectory+"/"+info.version;
        if(QFileInfo(folder).isSymLink()||!QDir().mkpath(folder)||!QFile::setPermissions(folder,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)){
            fail(text("Cannot create the private download cache.","Не удалось создать личный кэш обновления.","无法创建私有更新缓存。"),"download-error");return;
        }
        destinationPath=folder+"/"+info.assetName;
        QString cachedError;
        if(verifyUpdateFile(destinationPath,info,&cachedError)){verifiedPackageReady();return;}
        destination=std::make_unique<QSaveFile>(destinationPath);destination->setDirectWriteFallback(false);
        if(!destination->open(QIODevice::WriteOnly)){fail(destination->errorString(),"download-error");destination.reset();return;}
        received=0;transferError.clear();verified=false;++operation;
        hash=std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);
        if(progress){progress->setRange(0,100);progress->setValue(0);progress->show();}
        setState("downloading",text("Downloading the selected GitHub release package…","Скачивание подходящего пакета GitHub Release…","正在下载匹配的 GitHub 发布软件包…"));
        stream(info.download);
    }
    void stream(const QUrl &url,int redirects=0) {
        if(!permittedUpdateDownload(url)||redirects>5){finishDownload("Untrusted download redirect.");return;}
        const auto token=operation;
        auto *reply=transport->get(request(url));active=reply;reflect();
        const auto consume=[this,reply,token] {
            if(token!=operation||!destination||reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200)return;
            const auto chunk=reply->readAll();received+=chunk.size();
            if(received>info.size){transferError="Package exceeds its published size.";reply->abort();return;}
            if(destination->write(chunk)!=chunk.size()){transferError=destination->errorString();reply->abort();return;}
            hash->addData(chunk);
            if(progress)progress->setValue(int(100.*received/info.size));
        };
        connect(reply,&QNetworkReply::readyRead,this,consume);
        connect(reply,&QNetworkReply::finished,this,[this,reply,consume,redirects,token] {
            if(active==reply)active.clear();
            const auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto redirect=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto next=reply->url().resolved(redirect);const auto error=reply->error();const auto detail=reply->errorString();
            if(code==200)consume();reply->deleteLater();if(token!=operation)return;
            if(code>=300&&code<400&&!redirect.isEmpty()){stream(next,redirects+1);return;}
            if(!transferError.isEmpty()){finishDownload(transferError);return;}
            if(code!=200||error!=QNetworkReply::NoError){finishDownload(text("Download connection failed: ","Ошибка соединения при загрузке: ","下载连接失败：")+detail,code==0||error!=QNetworkReply::NoError?"no-network":"download-error");return;}
            setState("verifying",text("Checking package size and SHA-256…","Проверка размера и SHA-256…","正在验证软件包大小和 SHA-256…"));
            if(!verifiedUpdateDigest(received,hash->result(),info)){
                finishDownload(text("Package size or SHA-256 mismatch. Nothing was installed.","Размер или SHA-256 не совпал. Ничего не установлено.","大小或 SHA-256 不匹配，未安装任何内容。"));return;
            }
            if(!destination->commit()){finishDownload(destination->errorString());return;}
            destination.reset();hash.reset();
            verifiedPackageReady();
        });
    }
    void verifiedPackageReady() {
    QString problem;
    if(!markUpdateInternetZone(destinationPath,info,&problem)){fail(problem,"verification-error");return;}
    const auto publisher=installContext.platform==UpdatePlatform::WindowsInstaller?updatePublisherSignature(destinationPath,&problem):QString();
    if(!problem.isEmpty()){fail(problem,"verification-error");return;}
    if(signature&&publisher=="unsigned")signature->setText(text("Publisher signature: unsigned. Windows will show its normal security checks.",
        "Подпись издателя отсутствует. Windows покажет обычные проверки безопасности.",
        "发布者未签名，Windows 将显示正常的安全检查。"));
    if(signature&&publisher=="signed")signature->setText(text("Windows publisher signature verified.","Подпись издателя проверена Windows.","Windows 已验证发布者签名。"));
    verified=true;if(progress)progress->hide();
    const auto unsupported=selfUpdateUnavailable(installContext);
    setState("ready",unsupported.isEmpty()?text("SHA-256 verified. Choose Update and restart to confirm installation.",
        "SHA-256 проверен. Нажмите «Обновить и перезапустить» для подтверждения установки.",
        "SHA-256 已验证。选择“更新并重启”以确认安装。"):
        text("SHA-256 verified. Automatic installation is unavailable for this copy. Save a verified copy to a writable folder.\n",
            "SHA-256 проверен. Эта копия не поддерживает автоматическую установку. Сохраните проверенную копию в доступную папку.\n",
            "SHA-256 已验证，此副本不支持自动安装，请将验证后的副本保存到可写目录。\n")+unsupported);
    }
    void finishDownload(const QString &reason,const QString &failure="verification-error") {
        if(destination)destination->cancelWriting();
        destination.reset();hash.reset();verified=false;
        fail(reason,failure);
    }
    void install() {
        if(active||!verified)return;
        QString problem;
        if(!verifyUpdateFile(destinationPath,info,&problem)){verified=false;fail(problem,"verification-error");return;}
        const auto unavailable=selfUpdateUnavailable(installContext);
        if(!unavailable.isEmpty()){fail(unavailable,"install-error");return;}
        QString details=text("Install version ","Установить версию ","安装版本 ")+info.version+"?\n\n";
        if(installContext.platform==UpdatePlatform::WindowsInstaller)
            details+=text("kriv will ask about unsaved changes, then close. Windows will open the normal Setup wizard. Complete it in the current install folder; kriv will restart when installation succeeds. No silent installation or security bypass is used.",
                "kriv спросит о несохранённых изменениях и закроется. Windows откроет обычный мастер Setup. Завершите его в текущей папке установки; после успешной установки kriv перезапустится. Тихой установки и обхода защиты нет.",
                "kriv 将先询问未保存的更改，然后关闭。Windows 将打开正常安装向导，请使用当前安装目录。成功后 kriv 将重启，不使用静默安装或绕过安全检查。");
        else details+=text("kriv will ask about unsaved changes, replace this writable AppImage and restart. A recovery copy is retained; an immediate startup failure restores and restarts the previous version.",
                "kriv спросит о несохранённых изменениях, заменит эту доступную для записи AppImage и перезапустится. Старая копия сохраняется; при ошибке запуска она будет восстановлена и запущена.",
                "kriv 将询问未保存的更改，替换此可写 AppImage 并重启。系统会保留恢复副本；若新版本启动失败，将恢复并启动旧版本。");
        if(signature&&!signature->text().isEmpty())details+="\n\n"+signature->text();
        QMessageBox confirmation(QMessageBox::Question,text("Install update","Установить обновление","安装更新"),details,QMessageBox::Ok|QMessageBox::Cancel,dialog);
        confirmation.setObjectName("confirm-update-install");
        confirmation.button(QMessageBox::Ok)->setText(text("Update and restart","Обновить и перезапустить","更新并重启"));
        confirmation.setDefaultButton(QMessageBox::Cancel);
        if(confirmation.exec()!=QMessageBox::Ok)return;
        auto plan=prepareUpdateInstall(installContext,info,destinationPath);
        if(!plan.error.isEmpty()){fail(plan.error,"install-error");return;}
        const auto quitOnClose=QApplication::quitOnLastWindowClosed();
        QApplication::setQuitOnLastWindowClosed(false);
        // Use the application's normal closeEvent: Save / Discard / Cancel, workspace, recovery.
        if(!owner->close()) {
            QApplication::setQuitOnLastWindowClosed(quitOnClose);abandonUpdateInstall(plan);
            setState("ready",text("Update postponed. The project is still open.","Обновление отложено. Проект остаётся открытым.","更新已推迟，项目仍保持打开。"));return;
        }
        QSettings().sync();
        if(!launch(plan,&problem)) {
            abandonUpdateInstall(plan);owner->show();
            if(dialog)dialog->show();
            QApplication::setQuitOnLastWindowClosed(quitOnClose);
            fail(problem,"install-error");return;
        }
        setState("installing",text("Installation handed off. kriv will restart after the installer completes.","Установка запущена. kriv перезапустится после её завершения.","已开始安装，完成后 kriv 将重启。"));
        if(!plan.backupImage.isEmpty())QSettings().setValue("updates/appImageBackup",plan.backupImage);
        QSettings().sync();
        QApplication::setQuitOnLastWindowClosed(quitOnClose);
        if(quitAfterHandoff)QCoreApplication::quit();
    }
    void saveCopy() {
        if(!verified||active)return;
        QString problem;if(!verifyUpdateFile(destinationPath,info,&problem)){verified=false;fail(problem,"verification-error");return;}
        const auto path=QFileDialog::getSaveFileName(dialog,text("Save verified update","Сохранить проверенное обновление","保存已验证更新"),
            QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)+"/"+info.assetName);
        if(path.isEmpty())return;
        if(QFileInfo(path)==QFileInfo(destinationPath))return;
        if(QFileInfo(path)==QFileInfo(installContext.executable)||(!installContext.appImage.isEmpty()&&QFileInfo(path)==QFileInfo(installContext.appImage))){fail(text("Choose a new filename for the fallback copy.","Для запасной копии выберите новое имя файла.","请为备用副本选择新的文件名。"),"download-error");return;}
        if(!saveVerifiedUpdateCopy(destinationPath,path,info,installContext,&problem)){fail(problem,"download-error");return;}
        setState("ready",text("Verified copy saved. The running installation was not replaced.","Проверенная копия сохранена. Работающая установка не заменялась.","已保存验证后的副本，未替换当前安装。"));
    }
    void acknowledgeStartup() {
#ifdef Q_OS_LINUX
        QFile result(installContext.cacheDirectory+"/last-result.json");
        if(!owner->isVisible()||!result.open(QIODevice::ReadOnly)||result.size()>64*1024)return;
        const auto pending=QJsonDocument::fromJson(result.readAll()).object();
        if(pending.value("state")!="restarting"||pending.value("version").toString()!=installedVersion)return;
        QSaveFile ready(installContext.cacheDirectory+"/last-result.json.ready");ready.setDirectWriteFallback(false);
        const auto data=(installedVersion+"\n").toUtf8();
        if(ready.open(QIODevice::WriteOnly)&&ready.write(data)==data.size())ready.commit();
#endif
    }
    void readInstallResult() {
        QFile result(installContext.cacheDirectory+"/last-result.json");
        if(!result.open(QIODevice::ReadOnly)||result.size()>64*1024)return;
        const auto record=QJsonDocument::fromJson(result.readAll()).object();
        const auto outcome=record.value("state").toString();
        if(lastInstall)lastInstall->setText(text("Last installation: ","Последняя установка: ","上次安装：")+record.value("detail").toString());
        if(outcome=="failed"||outcome=="cancelled"||outcome=="unconfirmed")
            setState("install-error",text("The update did not complete. ","Обновление не завершено. ","更新未完成。")+record.value("detail").toString());
        else if(outcome=="completed")
            setState("completed",text("The update completed. Installed version: ","Обновление завершено. Установленная версия: ","更新完成，已安装版本：")+installedVersion);
        else if(outcome=="waiting"||outcome=="installing"||outcome=="restarting")
            QTimer::singleShot(2000,this,[this]{if(dialog)readInstallResult();});
    }
};
}
void installUpdateMenu(QMainWindow *window,QMenu *target) {
    if(!window||window->findChild<QObject *>("kriv-update-service"))return;
    auto *service=new UpdateService(window,target);service->setObjectName("kriv-update-service");
}
#ifdef KRIV_UPDATE_TESTING
void installUpdateMenuForTest(QMainWindow *window,QMenu *menu,QNetworkAccessManager *network,
    const UpdateInstallContext &context,const QString &version,
    std::function<bool(const UpdateInstallPlan &,QString *)> launcher) {
    auto *service=new UpdateService(window,menu,context,network,version,std::move(launcher),false);
    service->setObjectName("kriv-update-service");
}
#endif
}
