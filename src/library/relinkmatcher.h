#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

namespace mixxx {
namespace relink {

/// The part of a folder path that changed when a file was moved.
struct FolderChange {
    QString from;
    QString to;
};

/// Strips the trailing folders that both locations have in common, e.g.
/// D:/Music/House/a.mp3 -> E:/DJ/House/a.mp3 gives D:/Music -> E:/DJ
FolderChange deduceFolderChange(const QString& oldLocation, const QString& newLocation);

/// Returns an empty string if the location is not below change.from.
QString applyFolderChange(const FolderChange& change, const QString& location);

/// The file at the expected location if it exists. Otherwise all files in
/// that folder with the same base name but another supported extension.
QStringList findCandidates(const QString& expectedLocation, const QStringList& namePatterns);

/// Audio files of a folder and all its subfolders, keyed by base name.
using FileIndex = QHash<QString, QStringList>;

FileIndex indexFolder(const QString& root, const QStringList& namePatterns);

/// Files with the same name, else the same base name with another extension.
/// Of those, only the ones whose parent folders best match the old location.
QStringList findInIndex(const FileIndex& index, const QString& oldLocation);

} // namespace relink
} // namespace mixxx
