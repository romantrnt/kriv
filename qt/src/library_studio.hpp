// SPDX-License-Identifier: MIT
#pragma once
#include "library_model.hpp"
#include <functional>

class QDialog;
class QWidget;

namespace kriv::studio {
struct Entry {
    QString manifest,library,kind;
    LibraryAsset asset;
    QString key() const {return manifest+QChar(0)+asset.id;}
};
using Builtin=std::function<QVector<Vertex>(const QString &)>;
using Place=std::function<bool(const Entry &,QString &error)>;
using Import=std::function<QVector<Entry>(const QString &)>;
using Saved=std::function<void(const AssetLibrary &)>;

// A separate native workspace: the browser and part editor share one surface,
// while the scene, quick shelf, undo stack and shortcuts retain their state.
QDialog *createLibraryStudio(QWidget *parent,QVector<Entry> entries,const QString &initial,
                            Builtin builtin,Place place,Saved saved,Import import={});
QString builtinCategory(const QString &kind);
}
