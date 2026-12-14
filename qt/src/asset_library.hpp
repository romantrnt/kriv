#pragma once
#include <QCoreApplication>
#include <QDir>
#include "light_graph.hpp"
#include "asset_behavior.hpp"
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStringList>
#include <QVector>
#include <cmath>
#include <optional>

namespace kriv {
struct LibraryAsset {
    QString id,name,category,file,preview;
    QStringList tags;
    double metresPerUnit;
    int root;
    QJsonObject light{},behavior{};
    QString sha256{};
    int libraryGroup=-1;
    QString cacheKey{};  // manifest path + asset ID, process-local only
};
struct AssetLibrary {
    QString name;
    QVector<LibraryAsset> assets;
};

inline std::optional<AssetLibrary> loadAssetLibrary(const QString &path,QString &error) {
    const auto reject=[&error](const QString &message)->std::optional<AssetLibrary> {
        error=message;
        return {};
    };
    // Register and reload the same manifest, including when the file
    // manager handed us a link in another directory.
    const auto manifest=QFileInfo(path).canonicalFilePath();
    if(manifest.isEmpty() || !QFileInfo(manifest).isFile())
        return reject(QCoreApplication::translate("LibraryStudio","Expected a local library manifest."));
    QFile input(manifest);
    if (!input.open(QIODevice::ReadOnly)) return reject(input.errorString());
    constexpr qint64 limit=16'000'000;
    const auto bytes=input.read(limit+1);
    if (input.error()!=QFileDevice::NoError) return reject(input.errorString());
    if (bytes.size()>limit || !input.atEnd()) return reject("The library manifest exceeds 16 MB.");
    QJsonParseError parse;
    const auto doc=QJsonDocument::fromJson(bytes,&parse).object();
    if (parse.error!=QJsonParseError::NoError) return reject(parse.errorString());
    if (doc.value("schema")!=QJsonValue("kriv.asset-library") ||
        doc.value("version")!=QJsonValue(1) || !doc.value("assets").isArray())
        return reject("Expected a kriv asset-library version 1 manifest.");

    AssetLibrary result{doc.value("name").toString().trimmed(),{}};
    if (result.name.isEmpty()) return reject("The asset library needs a name.");
    const auto entries=doc.value("assets").toArray();
    if(entries.isEmpty())return reject(QCoreApplication::translate("LibraryStudio","The library contains no models."));
    // Do not reserve an entire array of full assets from an unvalidated
    // count. A small invalid JSON value can occupy a large number of rows.
    const auto base=QFileInfo(manifest).absoluteDir();
    const auto resolve=[&base](const QString &relative,const QStringList &extensions) {
        const auto segments=relative.split('/');
        if (QDir::isAbsolutePath(relative) || relative.contains('\\') || relative.contains(':') ||
            relative.contains(QChar::Null) || segments.contains("..") || segments.contains(".") || segments.contains(QString{})) return QString{};
        const QFileInfo file(base.filePath(relative));
        const auto canonical=file.canonicalFilePath();
        const auto local=base.relativeFilePath(canonical);
        if (canonical.isEmpty() || QDir::isAbsolutePath(local) || local.startsWith("../") ||
            !file.isFile() || !extensions.contains(file.suffix(),Qt::CaseInsensitive) ||
            !extensions.contains(QFileInfo(canonical).suffix(),Qt::CaseInsensitive)) return QString{};
        return canonical;
    };
    QSet<QString> ids;
    for (qsizetype i=0;i<entries.size();++i) {
        const auto row=entries.at(i).toObject();
        const auto id=row.value("id").toString().trimmed();
        const auto name=row.value("name").toString().trimmed();
        const auto category=row.value("category").toString().trimmed();
        const auto prefix=QString("Asset %1 (%2): ").arg(i+1).arg(id);
        const auto scale=row.value("metresPerUnit").toDouble();
        const auto root=row.value("root").toInt(-1);
        if (id.isEmpty() || ids.contains(id) || name.isEmpty() || category.isEmpty() ||
            !std::isfinite(scale) || scale<.001 || scale>1000 || root<0)
            return reject(prefix+"Expected a unique ID, name, category, valid scale and root index.");
        const auto file=resolve(row.value("file").toString(),{"glb"});
        if (file.isEmpty()) return reject(prefix+"Expected a GLB inside the library directory.");
        QString preview;
        if (row.contains("preview")) {
            preview=resolve(row.value("preview").toString(),{"png","jpg","jpeg","webp"});
            if (preview.isEmpty()) return reject(prefix+"Expected a preview inside the library directory.");
        }
        QStringList tags;
        if (row.contains("tags") && !row.value("tags").isArray()) return reject(prefix+"Expected a tags array.");
        for (const auto &tag : row.value("tags").toArray()) {
            const auto value=tag.toString().trimmed();
            if (value.isEmpty()) return reject(prefix+"Tags must be nonempty strings.");
            tags.append(value);
        }
        ids.insert(id);
        const auto light=row.value("light").toObject();
        if(row.contains("light") && (light.isEmpty() || !validEmitter(light)))
            return reject(prefix+"Expected a light object with valid power, kelvin, height or on.");
        const auto behavior=row.value("behavior").toObject();
        if(row.contains("behavior") && (!validBehavior(behavior) || !light.isEmpty()))
            return reject(prefix+"Unsupported or conflicting asset behavior.");
        const auto hash=row["sha256"].toString().toLower();
        if(row.contains("sha256") && (hash.size()!=64 || QByteArray::fromHex(hash.toLatin1()).toHex()!=hash.toLatin1()))
            return reject(prefix+"Invalid SHA-256.");
        result.assets.append({id,name,category,file,preview,tags,scale,root,light,behavior,hash});
    }
    return result;
}
}
