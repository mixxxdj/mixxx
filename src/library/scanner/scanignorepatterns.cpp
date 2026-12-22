#include "library/scanner/scanignorepatterns.h"

#include <algorithm>

#include "util/assert.h"
#include "util/fileinfo.h"

namespace {

const QChar kSeparator = QChar('/');
const QChar kEscape = QChar('\\');

// Matches any number of characters within a single path component
const QString kRegexAnyInComponent = QStringLiteral("[^/]*");
// Matches a single character that is not a separator
const QString kRegexOneInComponent = QStringLiteral("[^/]");
// Matches zero or more whole directories including their trailing separator
const QString kRegexAnyDirectories = QStringLiteral("(?:.*/)?");
// Matches everything inside of a directory
const QString kRegexEverythingInside = QStringLiteral(".+");

// Returns the number of UTF-16 code units that the character at the given
// position occupies: 2 for a surrogate pair, 1 for all other characters and
// 0 for half of a surrogate pair, which is not valid text.
qsizetype characterLength(QStringView text, qsizetype position) {
    DEBUG_ASSERT(position >= 0 && position < text.size());
    const QChar c = text[position];
    if (!c.isSurrogate()) {
        return 1;
    }
    if (c.isHighSurrogate() && position + 1 < text.size() && text[position + 1].isLowSurrogate()) {
        return 2;
    }
    return 0;
}

// The character must be complete, see characterLength(). Half of a
// surrogate pair makes the regular expression invalid.
void appendLiteral(QString& regex, QStringView character) {
    DEBUG_ASSERT(characterLength(character, 0) == character.size());
    regex += QRegularExpression::escape(character);
}

// Translates a range notation like [a-z], [!a-z] or [[:digit:]] into a
// character class of a regular expression. begin is the position after the
// opening bracket. Returns the position after the closing bracket or -1 if
// the range is invalid, e.g. because the closing bracket is missing.
qsizetype appendRange(QStringView pattern, qsizetype begin, QString& regex) {
    const qsizetype size = pattern.size();
    DEBUG_ASSERT(begin > 0 && begin <= size && pattern[begin - 1] == QChar('['));
    qsizetype i = begin;
    bool negated = false;
    if (i < size && (pattern[i] == QChar('!') || pattern[i] == QChar('^'))) {
        negated = true;
        ++i;
    }
    QString characters;
    bool first = true;
    while (true) {
        if (i >= size) {
            return -1;
        }
        const QChar c = pattern[i];
        if (c == QChar(']') && !first) {
            ++i;
            break;
        }
        first = false;
        if (c == kEscape) {
            if (i + 1 >= size) {
                return -1;
            }
            const qsizetype length = characterLength(pattern, i + 1);
            if (length == 0) {
                return -1;
            }
            appendLiteral(characters, pattern.mid(i + 1, length));
            i += 1 + length;
            continue;
        }
        if (c == QChar('[') && i + 1 < size && pattern[i + 1] == QChar(':')) {
            // Named character class like [:alpha:]
            const qsizetype end = pattern.indexOf(QStringLiteral(":]"), i + 2);
            if (end > i + 2) {
                const QStringView name = pattern.mid(i + 2, end - (i + 2));
                const bool isName = std::all_of(name.cbegin(), name.cend(), [](QChar n) {
                    return n >= QChar('a') && n <= QChar('z');
                });
                if (isName) {
                    characters += pattern.mid(i, end + 2 - i);
                    i = end + 2;
                    continue;
                }
            }
        }
        if (c == QChar('-')) {
            characters += c;
            ++i;
            continue;
        }
        const qsizetype length = characterLength(pattern, i);
        if (length == 0) {
            return -1;
        }
        appendLiteral(characters, pattern.mid(i, length));
        i += length;
    }
    // A range never matches the separator
    regex += QStringLiteral("(?!/)[");
    if (negated) {
        regex += QChar('^');
    }
    regex += characters;
    regex += QChar(']');
    return i;
}

} // anonymous namespace

namespace mixxx {

const QString ScanIgnorePatterns::kSettingsName =
        QStringLiteral("mixxx.library.scan_ignore_patterns");

ScanIgnorePatterns::ScanIgnorePatterns(const QString& text) {
    const auto lines = QStringView(text).split(QChar('\n'));
    for (const QStringView line : lines) {
        auto pattern = parseLine(line);
        if (pattern) {
            m_patterns.append(std::move(*pattern));
        }
    }
}

// static
std::optional<ScanIgnorePatterns::Pattern> ScanIgnorePatterns::parseLine(QStringView line) {
    // Not part of the pattern format: tolerate Windows line endings
    if (line.endsWith(QChar('\r'))) {
        line.chop(1);
    }
    // Trailing spaces are dropped unless they are escaped. A space is escaped
    // if an odd number of backslashes precedes it: "foo\ " keeps its space,
    // while in "foo\\ " the backslashes escape each other, which leaves the
    // space unescaped.
    while (line.endsWith(QChar(' '))) {
        qsizetype numEscapes = 0;
        for (qsizetype i = line.size() - 2; i >= 0 && line[i] == kEscape; --i) {
            ++numEscapes;
        }
        if (numEscapes % 2 == 1) {
            break;
        }
        line.chop(1);
    }
    // Blank lines are separators and lines starting with a hash are comments
    if (line.isEmpty() || line.startsWith(QChar('#'))) {
        return std::nullopt;
    }

    Pattern pattern;
    // A leading exclamation mark re-includes what a previous line excluded
    pattern.negated = line.startsWith(QChar('!'));
    if (pattern.negated) {
        line = line.mid(1);
    }
    // A trailing separator restricts the pattern to directories
    pattern.dirOnly = line.endsWith(kSeparator);
    if (pattern.dirOnly) {
        line.chop(1);
    }
    // A separator at the beginning or in the middle ties the pattern to
    // the music directory. Otherwise it applies at any level, which is the
    // same as testing only the name of the file or directory.
    pattern.matchPath = line.contains(kSeparator);
    if (line.startsWith(kSeparator)) {
        line = line.mid(1);
    }
    if (line.isEmpty()) {
        return std::nullopt;
    }

    QString regex;
    bool hasRange = false;
    const qsizetype size = line.size();
    qsizetype i = 0;
    while (i < size) {
        const QChar c = line[i];
        if (c == kEscape) {
            // A backslash makes the next character literal. A backslash at
            // the end is an invalid pattern that never matches.
            if (i + 1 >= size) {
                return std::nullopt;
            }
            const qsizetype length = characterLength(line, i + 1);
            if (length == 0) {
                return std::nullopt;
            }
            appendLiteral(regex, line.mid(i + 1, length));
            i += 1 + length;
            continue;
        }
        if (c == QChar('*')) {
            qsizetype end = i;
            while (end < size && line[end] == QChar('*')) {
                ++end;
            }
            const bool startsComponent = i == 0 || line[i - 1] == kSeparator;
            if (pattern.matchPath && end - i == 2 && startsComponent) {
                if (end < size && line[end] == kSeparator) {
                    // "**/" at the beginning or "/**/" in the middle:
                    // zero or more directories
                    regex += kRegexAnyDirectories;
                    i = end + 1;
                    continue;
                }
                if (end == size && i > 0) {
                    // "/**" at the end: everything inside
                    regex += kRegexEverythingInside;
                    i = end;
                    continue;
                }
            }
            // All other asterisks, also consecutive ones, match anything
            // but a separator
            regex += kRegexAnyInComponent;
            i = end;
            continue;
        }
        if (c == QChar('?')) {
            regex += kRegexOneInComponent;
            ++i;
            continue;
        }
        if (c == QChar('[')) {
            const qsizetype end = appendRange(line, i + 1, regex);
            if (end < 0) {
                // An unterminated range is an invalid pattern that never
                // matches, as observed with "git check-ignore".
                return std::nullopt;
            }
            DEBUG_ASSERT(end > i + 1 && end <= size);
            hasRange = true;
            i = end;
            continue;
        }
        const qsizetype length = characterLength(line, i);
        if (length == 0) {
            // Half of a surrogate pair is not valid text
            return std::nullopt;
        }
        appendLiteral(regex, line.mid(i, length));
        i += length;
    }
    DEBUG_ASSERT(i == size);

    // Every pattern becomes a regular expression, also those that could be
    // matched by comparing strings. A lot has been written about making the
    // processing of gitignore files faster, but music libraries are small
    // compared to source trees, so code that is easier to read is preferred.
    pattern.regex = QRegularExpression(
            QRegularExpression::anchoredPattern(regex),
            QRegularExpression::DotMatchesEverythingOption);
    if (!pattern.regex.isValid()) {
        // The content of a range is the only part of the regular
        // expression that is taken from the user without knowing if it
        // is valid, e.g. a reversed range like [z-a] or an unknown
        // class like [[:nope:]]. Everything else is either escaped or
        // one of the constants above and must always compile.
        DEBUG_ASSERT(hasRange);
        return std::nullopt;
    }
    // Compile now, the patterns are shared between scanner threads
    pattern.regex.optimize();
    return pattern;
}

bool ScanIgnorePatterns::matches(
        const QString& relativePath,
        const QString& fileName,
        bool isDir) const {
    // The last matching pattern decides, so start at the end and stop at
    // the first match.
    for (auto it = m_patterns.crbegin(); it != m_patterns.crend(); ++it) {
        if (it->dirOnly && !isDir) {
            continue;
        }
        if (it->regex.match(it->matchPath ? relativePath : fileName).hasMatch()) {
            return !it->negated;
        }
    }
    return false;
}

bool ScanIgnorePatterns::matches(const QString& relativePath, bool isDir) const {
    return matches(relativePath,
            relativePath.mid(relativePath.lastIndexOf(kSeparator) + 1),
            isDir);
}

bool ScanIgnorePatterns::isPathIgnored(const QString& relativePath, bool isDir) const {
    if (m_patterns.isEmpty()) {
        return false;
    }
    qsizetype pos = 0;
    while ((pos = relativePath.indexOf(kSeparator, pos)) >= 0) {
        if (matches(relativePath.left(pos), true)) {
            return true;
        }
        ++pos;
    }
    return matches(relativePath, isDir);
}

bool ScanIgnorePatterns::isTrackLocationIgnored(
        const QStringList& rootDirs, const QString& location) const {
    if (m_patterns.isEmpty()) {
        return false;
    }
    const auto relativePath = relativeToRootDir(rootDirs, location);
    return relativePath && isPathIgnored(*relativePath, false);
}

// static
std::optional<QString> ScanIgnorePatterns::relativeToRootDir(
        const QStringList& rootDirs,
        const QString& path) {
    if (path.isEmpty()) {
        return std::nullopt;
    }
    // Music directories are never nested, see DirectoryDAO::addDirectory(),
    // so at most one of them contains the path.
    for (QString rootDir : rootDirs) {
        while (rootDir.size() > 1 && rootDir.endsWith(kSeparator)) {
            rootDir.chop(1);
        }
        if (rootDir.isEmpty() || !FileInfo::isRootSubCanonicalLocation(rootDir, path)) {
            continue;
        }
        // Skip the separator that follows the music directory
        return path.mid(rootDir.size() + 1);
    }
    return std::nullopt;
}

} // namespace mixxx
