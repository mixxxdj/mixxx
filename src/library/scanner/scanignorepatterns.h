#pragma once

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <optional>

namespace mixxx {

/// User-defined exclusion rules for the library scanner.
///
/// The rules use the pattern format that Git documents for .gitignore
/// files (https://git-scm.com/docs/gitignore#_pattern_format). This class
/// has been written from that documentation only and is not derived from
/// the source code of Git or of any other implementation.
///
/// All paths are relative to a music directory, use '/' as separator and
/// neither start nor end with a separator, e.g. "Podcasts/2024/ep1.mp3".
/// Matching is case-sensitive.
class ScanIgnorePatterns final {
  public:
    /// Name of the entry in the settings table of the library database.
    static const QString kSettingsName;

    ScanIgnorePatterns() = default;
    /// Parses one pattern per line. Lines that are no valid pattern are
    /// skipped.
    explicit ScanIgnorePatterns(const QString& text);

    bool isEmpty() const {
        return m_patterns.isEmpty();
    }
    qsizetype size() const {
        return m_patterns.size();
    }

    /// Decides if a single file or directory is excluded. The last pattern
    /// that matches wins.
    ///
    /// The parent directories are not considered. This is sufficient for a
    /// top-down traversal that does not descend into excluded directories.
    /// fileName must be the last component of relativePath.
    bool matches(const QString& relativePath, const QString& fileName, bool isDir) const;

    /// Decides if a file or directory is excluded, either by itself or
    /// because one of its parent directories is excluded. A path below an
    /// excluded directory cannot be re-included.
    bool isPathIgnored(const QString& relativePath, bool isDir) const;

    /// Decides if the track at the given absolute location is excluded.
    /// Tracks outside of the given music directories are never excluded.
    bool isTrackLocationIgnored(const QStringList& rootDirs, const QString& location) const;

    /// Returns the path relative to the one of the given directories that
    /// contains it, an empty string if path is one of the directories or
    /// std::nullopt if none of the directories contains the path. The
    /// directories and the path must be absolute.
    static std::optional<QString> relativeToRootDir(
            const QStringList& rootDirs,
            const QString& path);

  private:
    struct Pattern {
        /// Prefixed with '!': re-includes instead of excludes
        bool negated;
        /// Ended with '/': only applies to directories
        bool dirOnly;
        /// Contained a '/' at the beginning or in the middle: matched
        /// against the whole relative path instead of only the file name
        bool matchPath;
        QRegularExpression regex;
    };

    static std::optional<Pattern> parseLine(QStringView line);

    /// Same as the public overload, takes the file name from the path
    bool matches(const QString& relativePath, bool isDir) const;

    QList<Pattern> m_patterns;
};

} // namespace mixxx
