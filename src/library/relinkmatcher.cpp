#include "library/relinkmatcher.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

namespace {

#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

QString nameKey(const QString& name) {
    return kPathCase == Qt::CaseInsensitive ? name.toLower() : name;
}

/// Number of trailing folders that two file locations have in common
int commonFolders(const QString& first, const QString& second) {
    const QStringList a = QFileInfo(first).path().split('/');
    const QStringList b = QFileInfo(second).path().split('/');
    int count = 0;
    while (count < a.size() && count < b.size() &&
            a.at(a.size() - 1 - count).compare(b.at(b.size() - 1 - count), kPathCase) == 0) {
        ++count;
    }
    return count;
}

} // namespace

namespace mixxx {
namespace relink {

FolderChange deduceFolderChange(const QString& oldLocation, const QString& newLocation) {
    QStringList from = QFileInfo(oldLocation).path().split('/');
    QStringList to = QFileInfo(newLocation).path().split('/');
    // Keep at least the first part (drive letter or root)
    while (from.size() > 1 && to.size() > 1 &&
            from.last().compare(to.last(), kPathCase) == 0) {
        from.removeLast();
        to.removeLast();
    }
    return {from.join('/'), to.join('/')};
}

QString applyFolderChange(const FolderChange& change, const QString& location) {
    if (!location.startsWith(change.from + '/', kPathCase)) {
        return {};
    }
    return change.to + location.mid(change.from.size());
}

QStringList findCandidates(const QString& expectedLocation, const QStringList& namePatterns) {
    if (expectedLocation.isEmpty()) {
        return {};
    }
    const QFileInfo expected(expectedLocation);
    if (expected.isFile()) {
        return {expectedLocation};
    }
    QStringList candidates;
    const auto files = QDir(expected.path()).entryInfoList(namePatterns, QDir::Files);
    for (const auto& file : files) {
        if (file.completeBaseName().compare(expected.completeBaseName(), kPathCase) == 0) {
            candidates.append(file.absoluteFilePath());
        }
    }
    return candidates;
}

FileIndex indexFolder(const QString& root, const QStringList& namePatterns) {
    FileIndex index;
    QDirIterator it(root, namePatterns, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        index[nameKey(QFileInfo(path).completeBaseName())].append(path);
    }
    return index;
}

QStringList findInIndex(const FileIndex& index, const QString& oldLocation) {
    const QFileInfo oldFile(oldLocation);
    const QStringList sameBaseName = index.value(nameKey(oldFile.completeBaseName()));
    QStringList matches;
    for (const QString& path : sameBaseName) {
        if (QFileInfo(path).fileName().compare(oldFile.fileName(), kPathCase) == 0) {
            matches.append(path);
        }
    }
    if (matches.isEmpty()) {
        matches = sameBaseName;
    }
    QStringList best;
    int bestScore = -1;
    for (const QString& path : std::as_const(matches)) {
        const int score = commonFolders(oldLocation, path);
        if (score > bestScore) {
            bestScore = score;
            best.clear();
        }
        if (score == bestScore) {
            best.append(path);
        }
    }
    return best;
}

} // namespace relink
} // namespace mixxx
