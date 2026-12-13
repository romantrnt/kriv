// SPDX-License-Identifier: MIT
#pragma once
#include <QImageReader>
#include <QPixmap>
#include <QSettings>
#include <QStringList>

namespace kriv {
inline QStringList enabledManifests(const QSettings &settings) {
    auto paths=settings.value("catalog/manifests").toStringList();
    for(const auto &path:settings.value("catalog/disabled").toStringList())paths.removeAll(path);
    return paths;
}
inline void clearDisabledManifest(QSettings &settings,const QString &path) {
    auto disabled=settings.value("catalog/disabled").toStringList();
    if(disabled.removeAll(path))settings.setValue("catalog/disabled",disabled);
}
inline QPixmap catalogImage(const QString &path,QSize limit) {
    if(path.isEmpty())return {};
    const auto format=QImageReader::imageFormat(path).toLower();
    if(format!="png" && format!="jpeg" && format!="jpg" && format!="webp")return {};
    QImageReader reader(path,format);
    reader.setAutoDetectImageFormat(false);
    const auto size=reader.size();
    if(size.isEmpty() || size.width()>4096 || size.height()>4096)return {};
    reader.setScaledSize(size.scaled(limit,Qt::KeepAspectRatio));
    return QPixmap::fromImage(reader.read());
}
}
