#include "update_install.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#ifdef Q_OS_UNIX
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wintrust.h>
#include <softpub.h>
#endif
namespace kriv {
namespace {
bool samePath(const QString &a,const QString &b) {
    if(a.isEmpty()||b.isEmpty())return false;
    const QFileInfo x(a),y(b);
    if(x.exists()&&y.exists())return x==y;
#ifdef Q_OS_WIN
    return x.absoluteFilePath().compare(y.absoluteFilePath(),Qt::CaseInsensitive)==0;
#else
    return x.absoluteFilePath()==y.absoluteFilePath();
#endif
}
bool privateDirectory(const QString &path,QString *error) {
    if(!QDir().mkpath(path)){if(error)*error="Cannot create the private update cache.";return false;}
    const QFileInfo f(path);
    if(f.isSymLink()||!f.isDir()){if(error)*error="Update cache is not a regular directory.";return false;}
#ifdef Q_OS_UNIX
    if(f.ownerId()!=::geteuid()){if(error)*error="Update cache belongs to another account.";return false;}
#endif
    if(!QFile::setPermissions(path,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)){
        if(error)*error="Cannot protect the update cache.";return false;
    }
    return true;
}
QByteArray digest(const QString &path) {
    QFile file(path);if(!file.open(QIODevice::ReadOnly))return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if(!hash.addData(&file))return {};
    return hash.result();
}
QString uniquePath(const QString &pattern,QString *error) {
    QTemporaryFile file(pattern);
    if(!file.open()){if(error)*error=file.errorString();return {};}
    const auto path=file.fileName();file.close(); // Reserve a random name before controlled use.
    return path;
}
bool write(const QString &path,const QByteArray &data,QString *error) {
    QSaveFile file(path);file.setDirectWriteFallback(false);
    if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit()){
        if(error)*error=file.errorString();return false;
    }
    QFile::setPermissions(path,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
    return true;
}
const char appImageHelper[]=R"KRIV_UPDATE(#!/bin/sh
# Runs only after in-app confirmation and normal project-aware application close.
set -u
parent=$1
package=$2
target=$3
backup=$4
previous=$5
expected=$6
version=$7
result=$8
failed=$9
closed=0
write_result() {
    printf '{"state":"%s","version":"%s","detail":"%s"}\n' "$1" "$version" "$2" > "$result.tmp.$$" &&
        mv -f -- "$result.tmp.$$" "$result"
}
digest() { sha256sum < "$1" | cut -c1-64; }
error() {
    write_result failed "$1"
    if [ "$closed" = 1 ] && [ -f "$target" ] && [ ! -L "$target" ] && [ "$(digest "$target")" = "$previous" ]; then
        "$target" >/dev/null 2>&1 &
    fi
    exit 1
}
case "$parent" in ''|*[!0-9]*) error "Invalid parent process.";; esac
for tool in sha256sum cut stat mv chmod timeout sleep id cat mkdir rmdir rm; do
    command -v "$tool" >/dev/null 2>&1 || error "Required system update tool is unavailable."
done
lock="${result}.lock"
mkdir -- "$lock" 2>/dev/null || error "Another update is applying. No installation was changed."
trap 'rmdir -- "$lock" 2>/dev/null || true' EXIT
uid=$(id -u)
write_result waiting "Waiting for kriv to close."
n=0
while kill -0 "$parent" 2>/dev/null; do
    n=$((n+1))
    [ "$n" -lt 60 ] || error "kriv did not close. No installation was changed."
    sleep 1
done
closed=1
[ -f "$package" ] && [ ! -L "$package" ] && [ "$(stat -c %u -- "$package")" = "$uid" ] ||
    error "Staged package is not a regular file owned by this account."
[ "$(digest "$package")" = "$expected" ] || error "Staged package SHA-256 changed."
[ -f "$target" ] && [ ! -L "$target" ] && [ "$(stat -c %u -- "$target")" = "$uid" ] ||
    error "The current AppImage is no longer an owned regular file."
[ "$(digest "$target")" = "$previous" ] || error "The current AppImage changed. No file was replaced."
[ "$(digest "$package")" = "$expected" ] || error "Staged package SHA-256 changed."
[ ! -e "$backup" ] && [ ! -L "$backup" ] && [ ! -e "$failed" ] && [ ! -L "$failed" ] ||
    error "Recovery destination already exists."
# Drop paths into the old mounted image; the new AppImage sets its own runtime.
unset APPIMAGE APPDIR ARGV0 LD_LIBRARY_PATH QT_PLUGIN_PATH QT_QPA_PLATFORM
chmod --reference="$target" -- "$package" && chmod u+x -- "$package" ||
    error "Cannot make the verified AppImage executable."
actual=$(QT_QPA_PLATFORM=offscreen APPIMAGE_EXTRACT_AND_RUN=1 timeout 15 "$package" --version 2>/dev/null) ||
    error "Verified AppImage could not report its version. The previous version is unchanged."
[ "$actual" = "kriv $version" ] || error "Verified AppImage reports a different version. The previous version is unchanged."
write_result installing "Replacing the writable AppImage; recovery copy is retained."
mv -T -- "$target" "$backup" || error "Cannot create the AppImage recovery copy."
if ! mv -T -- "$package" "$target"; then
    mv -T -- "$backup" "$target" || error "Replacement failed and automatic restoration failed. Recovery copy is retained."
    write_result failed "Replacement failed; previous AppImage was restored."
    "$target" >/dev/null 2>&1 &
    exit 1
fi
rm -f -- "$result.ready"
write_result restarting "Starting the verified updated AppImage."
"$target" >/dev/null 2>&1 &
child=$!
n=0
while [ "$n" -lt 30 ]; do
    if [ -f "$result.ready" ] && [ ! -L "$result.ready" ] && [ "$(cat "$result.ready")" = "$version" ]; then
        write_result completed "Updated AppImage confirmed startup. Previous AppImage is retained for recovery."
        exit 0
    fi
    kill -0 "$child" 2>/dev/null || break
    n=$((n+1))
    sleep 1
done
# Never terminate a running application: it may already contain new unsaved edits.
if kill -0 "$child" 2>/dev/null; then
    write_result unconfirmed "The new application is running but did not confirm startup. Recovery copy retained; close it normally before recovery."
    exit 1
fi
wait "$child" 2>/dev/null || true
if [ "$(digest "$target")" != "$expected" ]; then
    error "The replacement changed during startup. Recovery copy retained; no other file was overwritten."
fi
mv -T -- "$target" "$failed" && mv -T -- "$backup" "$target" ||
    error "Startup failed and automatic restoration failed. Recovery copy is retained."
write_result failed "The updated application exited during startup. Previous AppImage was restored and restarted."
"$target" >/dev/null 2>&1 &
exit 1
)KRIV_UPDATE";
}
UpdateInstallContext updateInstallContext(UpdatePlatform platform) {
    return {platform,QCoreApplication::applicationFilePath(),qEnvironmentVariable("APPIMAGE"),
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/updates",QCoreApplication::applicationPid()};
}
bool prepareUpdateCache(const UpdateInstallContext &c,QString *error) {return privateDirectory(c.cacheDirectory,error);}
QString selfUpdateUnavailable(const UpdateInstallContext &c) {
    if(c.platform==UpdatePlatform::LinuxManaged)return "This installation is managed by pacman. Use the system package manager.";
#ifdef Q_OS_WIN
    if(c.platform==UpdatePlatform::WindowsInstaller) {
        if(!QFileInfo::exists(QFileInfo(c.executable).absolutePath()+"/kriv-update-helper.exe"))
            return "The update helper is missing. Download the verified Setup and run it normally.";
        return {};
    }
#endif
#ifdef Q_OS_LINUX
    if(c.platform==UpdatePlatform::LinuxAppImage) {
        for(const auto &tool:{"sha256sum","cut","stat","mv","chmod","timeout","sleep","id","cat","mkdir","rmdir","rm"})
            if(QStandardPaths::findExecutable(tool).isEmpty())return "Required update tools are unavailable. Save the verified AppImage copy instead.";
        QFileInfo file(c.appImage),parent(file.absolutePath());
        bool fixture=false;
#ifdef KRIV_UPDATE_TESTING
        fixture=c.scriptAppImageFixture;
#endif
        QFile image(c.appImage);
        if(!fixture) {
            if(!image.open(QIODevice::ReadOnly))return "Cannot read this AppImage.";
            const auto header=image.read(11);
            if(!header.startsWith(QByteArray("\x7f" "ELF",4))||header.mid(8,3)!=QByteArray("AI\x02",3))
                return "The runtime path is not a type2 AppImage. Automatic replacement is unavailable.";
        }
        struct stat st{},dir{};
        const auto path=QFile::encodeName(c.appImage),folder=QFile::encodeName(file.absolutePath());
        if(c.appImage.isEmpty()||file.isSymLink()||!file.isFile()||!file.isExecutable()||
           ::lstat(path.constData(),&st)||::stat(folder.constData(),&dir)||
           st.st_uid!=::geteuid()||dir.st_uid!=::geteuid()||st.st_nlink!=1||
           (st.st_mode&(S_ISUID|S_ISGID|S_IWGRP|S_IWOTH))||(dir.st_mode&(S_IWGRP|S_IWOTH))||
           !(st.st_mode&S_IWUSR)||!(dir.st_mode&S_IWUSR)||!file.isWritable()||!parent.isWritable())
            return "This AppImage or its folder is read-only, shared or not owned by this account. Save the verified new copy to a writable folder.";
        return {};
    }
#endif
    return "Automatic installation is supported for the Windows Setup installation and an owned writable AppImage. This package can be downloaded and verified without replacing it.";
}
bool verifyUpdateFile(const QString &path,const UpdateInfo &info,QString *error) {
    const QFileInfo file(path);
    if(!file.isFile()||file.isSymLink()||!verifiedUpdateDigest(file.size(),digest(path),info)) {
        if(error)*error="Package size or SHA-256 changed. Download and verify it again.";return false;
    }
    return true;
}
bool markUpdateInternetZone(const QString &path,const UpdateInfo &info,QString *error) {
#ifdef Q_OS_WIN
    QFile zone(path+":Zone.Identifier");
    const auto data=("[ZoneTransfer]\r\nZoneId=3\r\nReferrerUrl="+info.page.toString()+"\r\nHostUrl="+info.download.toString()+"\r\n").toUtf8();
    if(!zone.open(QIODevice::WriteOnly)||zone.write(data)!=data.size()){
        if(error)*error="Cannot preserve the Windows Internet security mark. Installation was not enabled.";return false;
    }
#else
    Q_UNUSED(path);Q_UNUSED(info);Q_UNUSED(error);
#endif
    return true;
}
bool saveVerifiedUpdateCopy(const QString &sourcePath,const QString &path,const UpdateInfo &info,const UpdateInstallContext &c,QString *error) {
    if(samePath(path,c.executable)||samePath(path,c.appImage)){
        if(error)*error="Choose a new filename; a fallback copy cannot overwrite the running application.";return false;
    }
    if(!verifyUpdateFile(sourcePath,info,error))return false;
    if(QFileInfo(path)==QFileInfo(sourcePath))return true;
    QFile source(sourcePath);QSaveFile target(path);target.setDirectWriteFallback(false);
    if(!source.open(QIODevice::ReadOnly)||!target.open(QIODevice::WriteOnly)){
        if(error)*error=source.isOpen()?target.errorString():source.errorString();return false;
    }
    while(!source.atEnd()){
        const auto chunk=source.read(1024*1024);
        if(chunk.isEmpty()&&source.error()!=QFile::NoError){if(error)*error=source.errorString();target.cancelWriting();return false;}
        if(target.write(chunk)!=chunk.size()){if(error)*error=target.errorString();target.cancelWriting();return false;}
    }
    if(!target.commit()){if(error)*error=target.errorString();return false;}
    if(!verifyUpdateFile(path,info,error)||!markUpdateInternetZone(path,info,error))return false;
#ifdef Q_OS_LINUX
    if(c.platform==UpdatePlatform::LinuxAppImage&&!QFile::setPermissions(path,QFileInfo(path).permissions()|QFile::ExeOwner)){
        if(error)*error="The copy is verified, but it could not be made executable.";return false;
    }
#endif
    return true;
}
QString updatePublisherSignature(const QString &path,QString *error) {
#ifdef Q_OS_WIN
    const auto wide=path.toStdWString();
    WINTRUST_FILE_INFO file{};file.cbStruct=sizeof(file);file.pcwszFilePath=wide.c_str();
    WINTRUST_DATA trust{};trust.cbStruct=sizeof(trust);trust.dwUIChoice=WTD_UI_NONE;trust.fdwRevocationChecks=WTD_REVOKE_NONE;
    trust.dwUnionChoice=WTD_CHOICE_FILE;trust.pFile=&file;trust.dwStateAction=WTD_STATEACTION_VERIFY;
    GUID policy=WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const auto status=WinVerifyTrust(nullptr,&policy,&trust);
    trust.dwStateAction=WTD_STATEACTION_CLOSE;WinVerifyTrust(nullptr,&policy,&trust);
    if(status==ERROR_SUCCESS)return "signed";
    if(status==TRUST_E_NOSIGNATURE)return "unsigned";
    if(error)*error=QString("Windows could not validate the publisher signature (0x%1).").arg(quint32(status),8,16,QChar('0'));
    return {};
#else
    Q_UNUSED(path);Q_UNUSED(error);return "not applicable";
#endif
}
UpdateInstallPlan prepareUpdateInstall(const UpdateInstallContext &c,const UpdateInfo &info,const QString &package) {
    UpdateInstallPlan p;p.resultPath=c.cacheDirectory+"/last-result.json";
    p.error=selfUpdateUnavailable(c);if(!p.error.isEmpty())return p;
    if(!verifyUpdateFile(package,info,&p.error)||!privateDirectory(c.cacheDirectory,&p.error))return p;
    if(!QRegularExpression("^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$").match(info.version).hasMatch()){
        p.error="Invalid update version.";return p;
    }
#ifdef Q_OS_WIN
    if(c.platform==UpdatePlatform::WindowsInstaller) {
        const auto source=QFileInfo(c.executable).absolutePath()+"/kriv-update-helper.exe";
        const auto helper=uniquePath(c.cacheDirectory+"/apply-XXXXXX.exe",&p.error);
        if(helper.isEmpty())return p;
        p.temporaryFiles<<helper;
        QFile file(source);
        if(!file.open(QIODevice::ReadOnly)||!write(helper,file.readAll(),&p.error)||digest(helper)!=digest(source)){
            if(p.error.isEmpty())p.error="Could not stage the installed update helper.";abandonUpdateInstall(p);return p;
        }
        p.program=helper;
        p.arguments={"--parent",QString::number(c.parentPid),"--package",QFileInfo(package).absoluteFilePath(),
            "--sha256",info.expectedSha256,"--version",info.version,"--installed-exe",QFileInfo(c.executable).absoluteFilePath(),
            "--result",p.resultPath};
        return p;
    }
#endif
#ifdef Q_OS_LINUX
    if(c.platform==UpdatePlatform::LinuxAppImage) {
        bool fixture=false;
#ifdef KRIV_UPDATE_TESTING
        fixture=c.scriptAppImageFixture;
#endif
        if(!fixture) {
            QFile newImage(package);
            if(!newImage.open(QIODevice::ReadOnly)){p.error="Cannot read the verified AppImage.";return p;}
            const auto header=newImage.read(11);
            if(!header.startsWith(QByteArray("\x7f" "ELF",4))||header.mid(8,3)!=QByteArray("AI\x02",3)){
                p.error="The verified release file is not a type2 AppImage. No installation was changed.";return p;
            }
        }
        const auto target=QFileInfo(c.appImage).absoluteFilePath();
        const auto folder=QFileInfo(target).absolutePath();
        const auto previous=digest(target).toHex();
        if(previous.size()!=64){p.error="Cannot verify the currently installed AppImage.";return p;}
        p.stagedImage=uniquePath(folder+"/.kriv-update-XXXXXX.AppImage",&p.error);
        if(p.stagedImage.isEmpty())return p;
        p.temporaryFiles<<p.stagedImage;
        // The stage is on the target filesystem; no cross-filesystem overwrite is possible.
        QFile input(package);QSaveFile output(p.stagedImage);output.setDirectWriteFallback(false);
        if(!input.open(QIODevice::ReadOnly)||!output.open(QIODevice::WriteOnly)){
            p.error="Cannot stage the AppImage in its writable folder.";abandonUpdateInstall(p);return p;
        }
        while(!input.atEnd()) {
            const auto data=input.read(1024*1024);
            if(data.isEmpty()&&input.error()!=QFile::NoError){p.error=input.errorString();break;}
            if(output.write(data)!=data.size()){p.error=output.errorString();break;}
        }
        if(!p.error.isEmpty()||!output.commit()||!verifyUpdateFile(p.stagedImage,info,&p.error)){
            if(p.error.isEmpty())p.error="Could not commit the staged AppImage.";abandonUpdateInstall(p);return p;
        }
        const auto helper=uniquePath(c.cacheDirectory+"/apply-XXXXXX.sh",&p.error);
        if(helper.isEmpty()){abandonUpdateInstall(p);return p;}
        p.temporaryFiles<<helper;
        if(!write(helper,appImageHelper,&p.error)){abandonUpdateInstall(p);return p;}
        p.backupImage=p.stagedImage+".previous";
        p.program="/bin/sh";
        p.arguments={helper,QString::number(c.parentPid),p.stagedImage,target,p.backupImage,
            QString::fromLatin1(previous),info.expectedSha256,info.version,p.resultPath,p.stagedImage+".failed"};
        return p;
    }
#endif
    p.error="No supported install operation for this package.";return p;
}
void abandonUpdateInstall(const UpdateInstallPlan &p) {
    for(const auto &path:p.temporaryFiles)QFile::remove(path);
}
bool launchUpdateInstall(const UpdateInstallPlan &p,QString *error) {
    if(!p.error.isEmpty()||p.program.isEmpty()){if(error)*error=p.error;return false;}
    QProcess process;process.setProgram(p.program);process.setArguments(p.arguments);
    process.setWorkingDirectory(QFileInfo(p.resultPath).absolutePath());
    if(!process.startDetached()){if(error)*error=process.errorString();return false;}
    return true;
}
}
