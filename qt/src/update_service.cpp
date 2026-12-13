#include "update_service.hpp"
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
UpdatePlatform currentPlatform() {
    const auto arch=QSysInfo::buildCpuArchitecture().toLower();
    if(arch!="x86_64"&&arch!="amd64")return UpdatePlatform::Unsupported;
#ifdef Q_OS_WIN
    return QFileInfo::exists(QApplication::applicationDirPath()+"/kriv-installation.ini")
        ?UpdatePlatform::WindowsInstaller:UpdatePlatform::WindowsPortable;
#elif defined(Q_OS_LINUX)
    if(!qEnvironmentVariableIsEmpty("APPIMAGE")||qEnvironmentVariable("KRIV_INSTALL_KIND")=="appimage")
        return UpdatePlatform::LinuxAppImage;
    const auto appdir=QFileInfo(QApplication::applicationDirPath()).canonicalFilePath();
    if(qEnvironmentVariable("KRIV_INSTALL_KIND")=="pacman"||
       (appdir=="/opt/kriv"&&!QDir("/var/lib/pacman/local").entryList({"kriv-*"},QDir::Dirs|QDir::NoDotAndDotDot).isEmpty()))
        return UpdatePlatform::LinuxManaged;
    if(QFileInfo::exists(appdir+"/ARCH-RUNTIME.txt")||qEnvironmentVariable("KRIV_INSTALL_KIND")=="arch-archive")
        return UpdatePlatform::LinuxArchArchive;
    return UpdatePlatform::Unsupported;
#else
    return UpdatePlatform::Unsupported;
#endif
}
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
class UpdateService final:public QObject {
public:
    UpdateService(QMainWindow *window,QMenu *target):QObject(window),owner(window),network(this) {
        if(!target) {
            target=window->menuBar()->addMenu(text("&Updates","&Обновления","更新(&U)"));
            target->setObjectName("updates-menu");
        }
        auto *check=target->addAction(text("Check for updates…","Проверить обновления…","检查更新…"));
        check->setObjectName("check-for-updates");
        connect(check,&QAction::triggered,this,[this]{checkRelease(true);});
        auto *notify=target->addAction(text("Notify at startup","Уведомлять при запуске","启动时通知"));
        notify->setObjectName("notify-about-updates");notify->setCheckable(true);
        notify->setChecked(QSettings().value("updates/notifyOnStartup",false).toBool());
        connect(notify,&QAction::toggled,this,[](bool on){QSettings().setValue("updates/notifyOnStartup",on);});
        if(notify->isChecked()) {
            const auto last=QSettings().value("updates/lastCheck").toDateTime();
            if(!last.isValid()||last.secsTo(QDateTime::currentDateTimeUtc())>=24*60*60)
                QTimer::singleShot(8000,this,[this]{checkRelease(false);});
        }
    }
private:
    QMainWindow *owner;
    QNetworkAccessManager network;
    QPointer<QNetworkReply> active;
    QPointer<QDialog> dialog;
    QPointer<QLabel> status;
    QPointer<QPushButton> downloadButton;
    QPointer<QPushButton> pageButton;
    QPointer<QProgressBar> progress;
    UpdateInfo info;
    std::unique_ptr<QSaveFile> destination;
    std::unique_ptr<QCryptographicHash> hash;
    QString destinationPath,transferError;
    qint64 received=0;
    bool manual=false;

    void ensureDialog() {
        if(dialog){dialog->show();dialog->raise();dialog->activateWindow();return;}
        dialog=new QDialog(owner);dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(text("kriv updates","Обновления kriv","kriv 更新"));
        dialog->setObjectName("update-dialog");
        auto *layout=new QVBoxLayout(dialog);
        status=new QLabel(dialog);status->setObjectName("update-status");status->setWordWrap(true);
        status->setTextFormat(Qt::PlainText);status->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(status);
        progress=new QProgressBar(dialog);progress->hide();layout->addWidget(progress);
        auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close,dialog);
        pageButton=buttons->addButton(text("Release page","Страница релиза","版本页面"),QDialogButtonBox::ActionRole);
        downloadButton=buttons->addButton(text("Download and verify…","Скачать и проверить…","下载并验证…"),QDialogButtonBox::ActionRole);
        downloadButton->setObjectName("download-update");
        downloadButton->setEnabled(false);
        connect(pageButton,&QPushButton::clicked,this,[this]{
            QDesktopServices::openUrl(info.page.isEmpty()?QUrl(repository+"releases/latest"):info.page);
        });
        connect(downloadButton,&QPushButton::clicked,this,[this]{chooseDownload();});
        connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::close);
        connect(dialog,&QDialog::finished,this,[this]{
            if(active)active->abort();
            if(destination)destination->cancelWriting();
        });
        layout->addWidget(buttons);
        dialog->resize(540,250);dialog->show();
    }
    void message(const QString &s) {
        if(status)status->setText(s);
    }
    void fail(const QString &reason) {
        if(manual)message(text("Could not complete the update check: ","Не удалось завершить проверку: ","无法完成更新检查：")+reason);
        if(downloadButton)downloadButton->setEnabled(false);
        if(progress)progress->hide();
    }
    QNetworkRequest request(const QUrl &url) {
        QNetworkRequest r(url);
        r.setRawHeader("User-Agent",("kriv/"+QApplication::applicationVersion()+" update-check").toUtf8());
        r.setRawHeader("Accept-Encoding","identity");
        r.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        r.setTransferTimeout(30000);
        return r;
    }
    void bytes(const QUrl &url,qint64 limit,std::function<void(QByteArray,QString)> done,int redirects=0) {
        if(!permittedNetwork(url)||redirects>5){done({},"Untrusted update URL.");return;}
        auto *reply=network.get(request(url));active=reply;
        auto body=std::make_shared<QByteArray>();
        connect(reply,&QNetworkReply::readyRead,this,[reply,body,limit]{
            body->append(reply->readAll());
            if(body->size()>limit)reply->abort();
        });
        connect(reply,&QNetworkReply::finished,this,[this,reply,body,limit,done,redirects] {
            if(active==reply)active.clear();
            body->append(reply->readAll());
            const auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto redirect=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto next=reply->url().resolved(redirect);
            const auto error=reply->error();
            const auto detail=reply->errorString();
            reply->deleteLater();
            if(body->size()>limit){done({},"Update response is too large.");return;}
            if(code>=300&&code<400&&!redirect.isEmpty()){
                bytes(next,limit,done,redirects+1);return;
            }
            if(code==429 || (code==403 && reply->rawHeader("X-RateLimit-Remaining")=="0")){
                done({},text("GitHub request limit reached. Try later or open Releases.",
                    "Достигнут лимит запросов GitHub. Повторите позже или откройте релизы.",
                    "已达到 GitHub 请求上限。请稍后重试或打开发布页面。"));return;
            }
            if(code!=200||error!=QNetworkReply::NoError){
                done({},code>=400?QString("HTTP %1  %2").arg(code).arg(detail):detail);return;
            }
            done(*body,{});
        });
    }
    void checkRelease(bool explicitRequest) {
        if(explicitRequest)ensureDialog();
        if(active){message(text("A check or download is already running.","Проверка или скачивание уже выполняется.","正在检查或下载。"));return;}
        manual=explicitRequest;
        info={};
        if(downloadButton)downloadButton->setEnabled(false);
        message(text("Checking GitHub Releases…","Проверка GitHub Releases…","正在检查 GitHub Releases…"));
        QSettings().setValue("updates/lastCheck",QDateTime::currentDateTimeUtc());
        bytes(QUrl("https://api.github.com/repos/romantrnt/kriv/releases/latest"),2*1024*1024,
            [this](QByteArray body,QString error) {
                if(!error.isEmpty()){fail(error);return;}
                const auto result=inspectRelease(body,QApplication::applicationVersion(),currentPlatform());
                if(!result.error.isEmpty()){fail(result.error);return;}
                if(!result.newer) {
                    if(manual)message(text("No newer stable release is available.","Более новой стабильной версии нет.","暂无更新的稳定版本。"));
                    return;
                }
                info=result.release;
                if(info.managed) {
                    ensureDialog();
                    message(text("A newer release is available. This installation is managed by pacman; use the system package manager.\nVersion: ",
                                 "Доступен новый релиз. Эта установка управляется pacman; обновите её системным менеджером пакетов.\nВерсия: ",
                                 "有新版本可用。此安装由 pacman 管理，请使用系统软件包管理器更新。\n版本：")+info.version);
                    return;
                }
                if(!info.checksums.isEmpty()) {
                    bytes(info.checksums,512*1024,[this](QByteArray sums,QString error) {
                        if(!error.isEmpty()){fail(error);return;}
                        QString problem;
                        const auto expected=releaseChecksum(sums,info.assetName,&problem);
                        if(!problem.isEmpty()||(!info.expectedSha256.isEmpty()&&expected!=info.expectedSha256)){
                            fail(problem.isEmpty()?"GitHub digest and SHA256SUMS disagree.":problem);return;
                        }
                        info.expectedSha256=expected;ready();
                    });
                } else ready();
            });
    }
    void ready() {
        if(!sha256(info.expectedSha256)){fail("Missing package SHA-256.");return;}
        ensureDialog();
        message(text("Available version: ","Доступна версия: ","可用版本：")+info.version+"\n"+info.assetName+
                "\nSHA-256: "+info.expectedSha256+"\n\n"+
                text("Choose where to save it. Downloaded files are never started automatically.",
                     "Выберите место сохранения. Скачанные файлы не запускаются автоматически.",
                     "请选择保存位置。下载的文件不会自动运行。"));
        downloadButton->setEnabled(true);
    }
    void chooseDownload() {
        if(active||!sha256(info.expectedSha256))return;
        const auto folder=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        const auto path=QFileDialog::getSaveFileName(dialog,text("Save update","Сохранить обновление","保存更新"),folder+"/"+info.assetName);
        if(path.isEmpty())return;
        destination=std::make_unique<QSaveFile>(path);destination->setDirectWriteFallback(false);
        if(!destination->open(QIODevice::WriteOnly)){message(destination->errorString());destination.reset();return;}
        destinationPath=path;received=0;transferError.clear();
        hash=std::make_unique<QCryptographicHash>(QCryptographicHash::Sha256);
        downloadButton->setEnabled(false);progress->setRange(0,100);progress->setValue(0);progress->show();
        message(text("Downloading; checking SHA-256 before saving…","Скачивание; SHA-256 проверяется перед сохранением…","正在下载；保存前将验证 SHA-256…"));
        stream(info.download);
    }
    void stream(const QUrl &url,int redirects=0) {
        if(!permittedUpdateDownload(url)||redirects>5){finishDownload("Untrusted download redirect.");return;}
        auto *reply=network.get(request(url));active=reply;
        const auto consume=[this,reply] {
            if(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200)return;
            const auto chunk=reply->readAll();
            received+=chunk.size();
            if(received>info.size) {transferError="Package is larger than its release metadata.";reply->abort();return;}
            if(destination->write(chunk)!=chunk.size()){transferError=destination->errorString();reply->abort();return;}
            hash->addData(chunk);
            if(progress)progress->setValue(int(100.*received/info.size));
        };
        connect(reply,&QNetworkReply::readyRead,this,consume);
        connect(reply,&QNetworkReply::finished,this,[this,reply,consume,redirects] {
            if(active==reply)active.clear();
            const auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto redirect=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            const auto next=reply->url().resolved(redirect);
            const auto error=reply->error();const auto detail=reply->errorString();
            if(code==200)consume();
            reply->deleteLater();
            if(code>=300&&code<400&&!redirect.isEmpty()){stream(next,redirects+1);return;}
            if(!transferError.isEmpty()){finishDownload(transferError);return;}
            if(code!=200||error!=QNetworkReply::NoError){finishDownload(detail);return;}
            if(!verifiedUpdateDigest(received,hash->result(),info)){
                finishDownload("Package size or SHA-256 mismatch; no file was saved.");return;
            }
            if(!destination->commit()){finishDownload(destination->errorString());return;}
#ifdef Q_OS_WIN
            // Keep the Windows Internet-zone mark even though no browser is involved.
            QFile zone(destinationPath+":Zone.Identifier");
            if(zone.open(QIODevice::WriteOnly))
                zone.write(("[ZoneTransfer]\r\nZoneId=3\r\nReferrerUrl="+info.page.toString()+"\r\nHostUrl="+info.download.toString()+"\r\n").toUtf8());
#endif
            destination.reset();hash.reset();
            if(progress)progress->hide();
            message(text("Saved and SHA-256 verified. Nothing was launched:\n","Сохранено, SHA-256 совпал. Файл не запускался:\n","已保存并验证 SHA-256，未运行文件：\n")+destinationPath);
        });
    }
    void finishDownload(const QString &reason) {
        if(destination)destination->cancelWriting();
        destination.reset();hash.reset();
        if(progress)progress->hide();
        message(text("Download was not saved: ","Скачивание не сохранено: ","未保存下载：")+reason);
        if(downloadButton)downloadButton->setEnabled(!info.expectedSha256.isEmpty());
    }
};
}
void installUpdateMenu(QMainWindow *window,QMenu *target) {
    if(!window||window->findChild<QObject *>("kriv-update-service"))return;
    auto *service=new UpdateService(window,target);service->setObjectName("kriv-update-service");
}
}
