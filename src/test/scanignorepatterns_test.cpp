#include "library/scanner/scanignorepatterns.h"

#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QtDebug>
#include <optional>
#include <string_view>

using mixxx::ScanIgnorePatterns;

namespace {

struct IgnoreCase {
    std::string_view patterns;
    std::string_view path;
    bool isDir;
    bool ignored;
};

// Every expectation in this table has been confirmed with
// "git check-ignore --no-index" in a repository whose .gitignore
// contained the patterns.
const IgnoreCase kIgnoreCases[] = {
        {"\n# comment\nfoo", "foo", false, true},
        {"\n# comment\nfoo", "bar", false, false},
        {"\\#hash", "#hash", false, true},
        {"foo  ", "foo", false, true},
        {"foo\\ ", "foo ", false, true},
        {"foo\\ ", "foo", false, false},
        {"*.mp3\n!keep.mp3", "a.mp3", false, true},
        {"*.mp3\n!keep.mp3", "keep.mp3", false, false},
        {"*.mp3\n!keep.mp3", "sub/keep.mp3", false, false},
        {"*.mp3\n!keep.mp3", "sub/b.mp3", false, true},
        {"!keep.mp3\n*.mp3", "keep.mp3", false, true},
        {"sets/\n!sets/keep.mp3", "sets/keep.mp3", false, true},
        {"sets/\n!sets/keep.mp3", "sets", true, true},
        {"sets/*\n!sets/keep.mp3", "sets/keep.mp3", false, false},
        {"sets/*\n!sets/keep.mp3", "sets/other.mp3", false, true},
        {"\\!important!.txt", "!important!.txt", false, true},
        {"/Wife-rips/", "Wife-rips", true, true},
        {"/Wife-rips/", "Wife-rips/Sigur_Ros/Takk/02.mp3", false, true},
        {"/Wife-rips/", "x/Wife-rips", true, false},
        {"/Wife-rips/", "Wife-rips", false, false},
        {"doc/frotz/", "doc/frotz", true, true},
        {"doc/frotz/", "a/doc/frotz", true, false},
        {"frotz/", "frotz", true, true},
        {"frotz/", "a/frotz", true, true},
        {"frotz/", "frotz", false, false},
        {"frotz/", "a/frotz/x.mp3", false, true},
        {"dj sets/", "dj sets", true, true},
        {"dj sets/", "a/b/dj sets/x.mp3", false, true},
        {"dj sets/", "dj sets", false, false},
        {"dj sets/", "dj  sets", true, false},
        {"foo", "foo", false, true},
        {"foo", "a/foo", false, true},
        {"foo", "a/foo/bar.mp3", false, true},
        {"foo", "foobar", false, false},
        {"a/b", "a/b", false, true},
        {"a/b", "x/a/b", false, false},
        {"a/b", "a/b/c", false, true},
        {"/top", "top", false, true},
        {"/top", "a/top", false, false},
        {"*.m4a", "x.m4a", false, true},
        {"*.m4a", "a/b/x.m4a", false, true},
        {"*.m4a", "x.m4ab", false, false},
        {"*.m4a", ".m4a", false, true},
        {"*.m4a", "x.M4A", false, false},
        {"a*c", "abc", false, true},
        {"a*c", "ac", false, true},
        {"a*c", "a/c", false, false},
        {"a*c", "x/abbc", false, true},
        {"a/*.mp3", "a/x.mp3", false, true},
        {"a/*.mp3", "a/b/x.mp3", false, false},
        {"a/*.mp3", "z/a/x.mp3", false, false},
        {"?.mp3", "a.mp3", false, true},
        {"?.mp3", "ab.mp3", false, false},
        {"a?c", "abc", false, true},
        {"a?c", "a/c", false, false},
        {"[a-c]x", "bx", false, true},
        {"[a-c]x", "dx", false, false},
        {"[!a-c]x", "dx", false, true},
        {"[!a-c]x", "bx", false, false},
        {"x[]]", "x]", false, true},
        {"x[]]", "x", false, false},
        {"[[:digit:]]x", "1x", false, true},
        {"[[:digit:]]x", "ax", false, false},
        {"[a", "[a", false, false},
        {"[a", "a", false, false},
        {"a[/]b", "a/b", false, false},
        {"\\*", "*", false, true},
        {"\\*", "a", false, false},
        {"\\a", "a", false, true},
        {"foo\\", "foo", false, false},
        {"foo\\", "foo\\", false, false},
        {"**/foo", "foo", false, true},
        {"**/foo", "a/b/foo", false, true},
        {"**/foo", "a/foox", false, false},
        {"**/foo/bar", "foo/bar", false, true},
        {"**/foo/bar", "x/foo/bar", false, true},
        {"**/foo/bar", "bar", false, false},
        {"**/foo/bar", "foo/x/bar", false, false},
        {"abc/**", "abc/x", false, true},
        {"abc/**", "abc/x/y", false, true},
        {"abc/**", "abc", true, false},
        {"abc/**", "x/abc/y", false, false},
        {"a/**/b", "a/b", false, true},
        {"a/**/b", "a/x/b", false, true},
        {"a/**/b", "a/x/y/b", false, true},
        {"a/**/b", "a/xb", false, false},
        {"a/**/b", "z/a/b", false, false},
        {"a**b", "axb", false, true},
        {"a**b", "a/b", false, false},
        {"a/**/", "a/x", true, true},
        {"a/**/", "a/x", false, false},
        {"a/**/", "a/x/y", true, true},
        {"**", "a", false, true},
        {"**", "a/b", false, true},
        {"a/**b", "a/xb", false, true},
        {"a/**b", "a/x/b", false, false},
        {"Foo", "foo", false, false},
        {"Foo", "Foo", false, true},
        {"Chicken Dance*", "Chicken Dance-Mix 19", true, true},
        {"Chicken Dance*", "Chicken Dance-Mix 19/01 Extended Polka Version.m4a", false, true},
        {"/Wife-rips/\ndj sets/\n!/dj sets/keepers/", "dj sets", true, true},
        {"/Wife-rips/\ndj sets/\n!/dj sets/keepers/", "dj sets/keepers", true, true},
        {"/Wife-rips/\ndj sets/\n!/dj sets/keepers/", "Other/song.mp3", false, false},
        {"*\n!*/\n!*.flac", "a.mp3", false, true},
        {"*\n!*/\n!*.flac", "a.flac", false, false},
        {"*\n!*/\n!*.flac", "d", true, false},
        {"*\n!*/\n!*.flac", "d/e/a.flac", false, false},
        {"*\n!*/\n!*.flac", "d/e/a.mp3", false, true},
};

// The files and directories that the patterns are tested against. A
// trailing separator denotes an empty directory.
const QStringList kGitTree = {
        QStringLiteral("a.mp3"),
        QStringLiteral("keep.mp3"),
        QStringLiteral("skip.mp3"),
        QStringLiteral("0.mp3"),
        QStringLiteral("9z.mp3"),
        QStringLiteral("x.M4A"),
        QStringLiteral("foo"),
        QStringLiteral("foo "),
        QStringLiteral("foo\\"),
        QStringLiteral("foo\\ "),
        QStringLiteral("#hash"),
        QStringLiteral("!important!.txt"),
        QStringLiteral("a b.mp3"),
        QStringLiteral("a-b"),
        QStringLiteral("b-b"),
        QStringLiteral("--b"),
        QStringLiteral("abc"),
        QStringLiteral("file[1].mp3"),
        QStringLiteral("Wife-rips/one.mp3"),
        QStringLiteral("Wife-rips/sub/two.mp3"),
        QStringLiteral("sub/Wife-rips/three.mp3"),
        QStringLiteral("dj sets/a.mp3"),
        QStringLiteral("deep/dj sets/b.mp3"),
        QStringLiteral("deep/er/est/c.mp3"),
        QStringLiteral("deep/er/keep.mp3"),
        QStringLiteral("deep/samples/snare.wav"),
        QStringLiteral("sets/keep.mp3"),
        QStringLiteral("sets/other.mp3"),
        QStringLiteral("Podcasts/ep1.m4a"),
        QStringLiteral("samples/kick.wav"),
        QStringLiteral("a/b/c/d.flac"),
        QStringLiteral("a/x/c/d.flac"),
        QStringLiteral("a/d.flac"),
        QStringLiteral("abc.d/def.ogg"),
        QStringLiteral("doc/frotz/readme"),
        QStringLiteral("frotz/readme"),
        QStringLiteral("foo.d/bar"),
        QStringLiteral("empty/"),
        QStringLiteral("deep/empty/"),
};

// Lists of patterns, each tested against every path of the tree
const QStringList kGitPatterns = {
        QStringLiteral("foo"),
        QStringLiteral("foo  "),
        QStringLiteral("foo\\ "),
        QStringLiteral("foo\\\\ "),
        QStringLiteral("foo\\\\\\ "),
        QStringLiteral("foo\\\\"),
        QStringLiteral("# foo"),
        QStringLiteral("\\#hash"),
        QStringLiteral("#hash"),
        QStringLiteral("\\!important!.txt"),
        QStringLiteral("!important!.txt"),
        QStringLiteral("*.mp3"),
        QStringLiteral("*.MP3"),
        QStringLiteral("*.m4a"),
        QStringLiteral("x.[mM]4[aA]"),
        QStringLiteral("/a.mp3"),
        QStringLiteral("a.mp3/"),
        QStringLiteral("a b.mp3"),
        QStringLiteral("a\\ b.mp3"),
        QStringLiteral("Wife-rips"),
        QStringLiteral("/Wife-rips"),
        QStringLiteral("/Wife-rips/"),
        QStringLiteral("Wife-rips/"),
        QStringLiteral("sub/Wife-rips"),
        QStringLiteral("Wife-rips/sub"),
        QStringLiteral("dj sets/"),
        QStringLiteral("/dj sets/"),
        QStringLiteral("samples/"),
        QStringLiteral("deep/samples"),
        QStringLiteral("**/samples"),
        QStringLiteral("samples/**"),
        QStringLiteral("deep/**"),
        QStringLiteral("deep/**/c.mp3"),
        QStringLiteral("deep/**/keep.mp3"),
        QStringLiteral("**/keep.mp3"),
        QStringLiteral("a/**/d.flac"),
        QStringLiteral("a/*/d.flac"),
        QStringLiteral("a/*/c"),
        QStringLiteral("a/**"),
        QStringLiteral("a/**/"),
        QStringLiteral("**"),
        QStringLiteral("**/"),
        QStringLiteral("/**"),
        QStringLiteral("/**/c"),
        QStringLiteral("*"),
        QStringLiteral("/*"),
        QStringLiteral("/*/"),
        QStringLiteral("*/"),
        QStringLiteral("?"),
        QStringLiteral("???"),
        QStringLiteral("?.mp3"),
        QStringLiteral("de?p"),
        QStringLiteral("d*p/er"),
        QStringLiteral("abc**"),
        QStringLiteral("a**c"),
        QStringLiteral("**c"),
        QStringLiteral("a**/d.flac"),
        QStringLiteral("a/**c/d.flac"),
        QStringLiteral("s*"),
        QStringLiteral("s*/"),
        QStringLiteral("*s"),
        QStringLiteral("*.d"),
        QStringLiteral("*.d/"),
        QStringLiteral("foo.d/*"),
        QStringLiteral("*.*"),
        QStringLiteral("deep/er"),
        QStringLiteral("er/est"),
        QStringLiteral("/deep/er/"),
        QStringLiteral("est/"),
        QStringLiteral("empty"),
        QStringLiteral("empty/"),
        QStringLiteral("/empty/"),
        QStringLiteral("doc/frotz"),
        QStringLiteral("frotz/"),
        QStringLiteral("/frotz"),
        QStringLiteral("doc/**/readme"),
        QStringLiteral("*/readme"),
        QStringLiteral("[0-9].mp3"),
        QStringLiteral("[!0-9].mp3"),
        QStringLiteral("[^a].mp3"),
        QStringLiteral("[0-9]*"),
        QStringLiteral("[a-c]*"),
        QStringLiteral("[[:digit:]]*"),
        QStringLiteral("[[:alpha:]]bc"),
        QStringLiteral("[![:alpha:]]*"),
        QStringLiteral("[]a]*"),
        QStringLiteral("file\\[1\\].mp3"),
        QStringLiteral("file[[]1].mp3"),
        QStringLiteral("file[1].mp3"),
        QStringLiteral("*[1]*"),
        QStringLiteral("a-b"),
        QStringLiteral("[a\\-c]-b"),
        QStringLiteral("[a-]-b"),
        QStringLiteral("a[/]d.flac"),
        QStringLiteral("a?d.flac"),
        QStringLiteral("a*d.flac"),
        QStringLiteral("/a?d.flac"),
        QStringLiteral("/a*d.flac"),
        QStringLiteral("/a[/]d.flac"),
        QStringLiteral("/a[!x]d.flac"),
        QStringLiteral("a/?/c/d.flac"),
        // One question mark is escaped, because two of them followed by a
        // slash are a trigraph
        QStringLiteral("a/??\?/d.flac"),
        QStringLiteral("a/*/*/d.flac"),
        QStringLiteral("a/*"),
        QStringLiteral("deep/*/keep.mp3"),
        QStringLiteral("deep/*/c.mp3"),
        QStringLiteral("[a"),
        QStringLiteral("a\\"),
        QStringLiteral("[z-a]*"),
        QStringLiteral("*.mp3\n!keep.mp3"),
        QStringLiteral("!keep.mp3\n*.mp3"),
        QStringLiteral("sets/\n!sets/keep.mp3"),
        QStringLiteral("sets/*\n!sets/keep.mp3"),
        QStringLiteral("deep/\n!deep/er/"),
        QStringLiteral("deep/*\n!deep/er/"),
        QStringLiteral("/*\n!/deep/"),
        QStringLiteral("*\n!*/\n!*.mp3"),
        QStringLiteral("# comment\n\n/Wife-rips/\ndj sets/\nskip.mp3\n"),
};

// Returns the standard output of git or nullopt if it could not be run
std::optional<QByteArray> runGit(const QString& git,
        const QString& workDir,
        const QStringList& arguments,
        const QByteArray& input = QByteArray()) {
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // Do not let the configuration of the user or the system interfere
    env.insert(QStringLiteral("HOME"), workDir);
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), workDir + QStringLiteral("/.config"));
    env.insert(QStringLiteral("GIT_CONFIG_NOSYSTEM"), QStringLiteral("1"));
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(workDir);
    process.start(git, arguments);
    if (!process.waitForStarted()) {
        return std::nullopt;
    }
    process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished() || process.exitStatus() != QProcess::NormalExit) {
        return std::nullopt;
    }
    return process.readAllStandardOutput();
}

} // anonymous namespace

TEST(ScanIgnorePatternsTest, BehavesLikeGitignore) {
    for (const auto& c : kIgnoreCases) {
        const ScanIgnorePatterns patterns(QString::fromUtf8(c.patterns));
        EXPECT_EQ(c.ignored, patterns.isPathIgnored(QString::fromUtf8(c.path), c.isDir))
                << "patterns: " << c.patterns << "\npath: " << c.path
                << (c.isDir ? " (directory)" : " (file)");
    }
}

// Compares the result for every combination of the patterns and paths above
// with the result of "git check-ignore". Skipped if git is not installed.
TEST(ScanIgnorePatternsTest, AgreesWithGit) {
#ifdef Q_OS_WIN
    GTEST_SKIP() << "The tree contains names that are invalid on Windows";
#endif
    const QString git = QStandardPaths::findExecutable(QStringLiteral("git"));
    if (git.isEmpty()) {
        GTEST_SKIP() << "git is not installed";
    }
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString root = tempDir.path();
    ASSERT_TRUE(runGit(git, root, {QStringLiteral("init"), QStringLiteral("-q")}).has_value());

    QStringList paths;
    QSet<QString> dirs;
    const auto addPath = [&paths, &dirs](const QString& path, bool isDir) {
        // Parent directories first, each path only once
        qsizetype pos = 0;
        while ((pos = path.indexOf(QChar('/'), pos)) >= 0) {
            const QString parent = path.left(pos);
            if (!dirs.contains(parent)) {
                dirs.insert(parent);
                paths.append(parent);
            }
            ++pos;
        }
        if (isDir) {
            dirs.insert(path);
        }
        paths.append(path);
    };
    for (const QString& entry : kGitTree) {
        if (entry.endsWith(QChar('/'))) {
            const QString dirPath = entry.chopped(1);
            ASSERT_TRUE(QDir(root).mkpath(dirPath));
            addPath(dirPath, true);
            continue;
        }
        const QFileInfo fileInfo(root + QChar('/') + entry);
        ASSERT_TRUE(QDir().mkpath(fileInfo.path()));
        QFile file(fileInfo.filePath());
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.close();
        addPath(entry, false);
    }
    QByteArray input;
    for (const QString& path : std::as_const(paths)) {
        input += path.toUtf8();
        input += '\0';
    }

    int numCompared = 0;
    for (const QString& patterns : kGitPatterns) {
        QFile gitignore(root + QStringLiteral("/.gitignore"));
        ASSERT_TRUE(gitignore.open(QIODevice::WriteOnly | QIODevice::Truncate));
        gitignore.write(patterns.toUtf8());
        gitignore.write("\n");
        gitignore.close();

        // Prints "<source> NUL <line> NUL <pattern> NUL <path> NUL" for every
        // path. The pattern is the one that decided and it is empty if none
        // of them matched.
        const auto output = runGit(git,
                root,
                {QStringLiteral("-c"),
                        QStringLiteral("core.ignorecase=false"),
                        QStringLiteral("check-ignore"),
                        QStringLiteral("--no-index"),
                        QStringLiteral("--stdin"),
                        QStringLiteral("-z"),
                        QStringLiteral("--verbose"),
                        QStringLiteral("--non-matching")},
                input);
        ASSERT_TRUE(output.has_value());
        const QList<QByteArray> fields = output->split('\0');
        ASSERT_EQ(paths.size() * 4 + 1, fields.size())
                << "patterns: " << patterns.toStdString();

        const ScanIgnorePatterns ours(patterns);
        for (qsizetype i = 0; i < paths.size(); ++i) {
            const QByteArray& decidingPattern = fields[i * 4 + 2];
            ASSERT_EQ(paths[i].toUtf8(), fields[i * 4 + 3]);
            const bool ignoredByGit =
                    !decidingPattern.isEmpty() && !decidingPattern.startsWith('!');
            const bool isDir = dirs.contains(paths[i]);
            EXPECT_EQ(ignoredByGit, ours.isPathIgnored(paths[i], isDir))
                    << "patterns: " << patterns.toStdString()
                    << "\npath: " << paths[i].toStdString()
                    << (isDir ? " (directory)" : " (file)");
            ++numCompared;
        }
    }
    EXPECT_EQ(kGitPatterns.size() * paths.size(), numCompared);
}

TEST(ScanIgnorePatternsTest, CharactersOutsideTheBasicMultilingualPlane) {
    // These characters take two UTF-16 code units in a QString
    const QString note = QString::fromUtf8("\xF0\x9F\x8E\xB5");
    const QString drum = QString::fromUtf8("\xF0\x9F\xA5\x81");
    EXPECT_TRUE(ScanIgnorePatterns(note + QStringLiteral(".mp3"))
                    .isPathIgnored(note + QStringLiteral(".mp3"), false));
    const ScanIgnorePatterns wildcard(QChar('*') + note + QStringLiteral("*.mp3"));
    EXPECT_EQ(1, wildcard.size());
    EXPECT_TRUE(wildcard.isPathIgnored(
            QStringLiteral("a") + note + QStringLiteral("b.mp3"), false));
    EXPECT_FALSE(wildcard.isPathIgnored(
            QStringLiteral("a") + drum + QStringLiteral("b.mp3"), false));
    const ScanIgnorePatterns escaped(QStringLiteral("a?\\") + note);
    EXPECT_EQ(1, escaped.size());
    EXPECT_TRUE(escaped.isPathIgnored(QStringLiteral("ab") + note, false));
    const ScanIgnorePatterns range(QChar('[') + note + QStringLiteral("x]*"));
    EXPECT_EQ(1, range.size());
    EXPECT_TRUE(range.isPathIgnored(note + QStringLiteral(".mp3"), false));
    EXPECT_TRUE(range.isPathIgnored(QStringLiteral("x.mp3"), false));
    EXPECT_FALSE(range.isPathIgnored(drum + QStringLiteral(".mp3"), false));
    // A single question mark matches the whole character
    EXPECT_TRUE(ScanIgnorePatterns(QStringLiteral("?.mp3"))
                    .isPathIgnored(note + QStringLiteral(".mp3"), false));
    EXPECT_TRUE(ScanIgnorePatterns(QStringLiteral("[[:nope:]]*")).isEmpty());
    // Half of such a character is not valid text
    EXPECT_TRUE(ScanIgnorePatterns(QString(QChar(0xD83C)) + QStringLiteral("*")).isEmpty());
}

TEST(ScanIgnorePatternsTest, EmptyAndInvalidLines) {
    EXPECT_TRUE(ScanIgnorePatterns().isEmpty());
    EXPECT_TRUE(ScanIgnorePatterns(QString()).isEmpty());
    EXPECT_TRUE(ScanIgnorePatterns(QStringLiteral("\n  \n# comment\n/\n!\n")).isEmpty());
    // Trailing backslash, unterminated and reversed range
    EXPECT_TRUE(ScanIgnorePatterns(QStringLiteral("foo\\\n[a\n[z-a]")).isEmpty());
    EXPECT_EQ(2, ScanIgnorePatterns(QStringLiteral("a\r\nb\r\n")).size());
    EXPECT_FALSE(ScanIgnorePatterns().isPathIgnored(QStringLiteral("a/b"), false));
}

TEST(ScanIgnorePatternsTest, MatchesDoesNotConsiderParents) {
    const ScanIgnorePatterns patterns(QStringLiteral("sets/\n*.m4a"));
    EXPECT_TRUE(patterns.matches(QStringLiteral("sets"), QStringLiteral("sets"), true));
    EXPECT_TRUE(patterns.matches(QStringLiteral("a/sets"), QStringLiteral("sets"), true));
    // Only the traversal or isPathIgnored() account for excluded parents
    EXPECT_FALSE(patterns.matches(
            QStringLiteral("sets/a.mp3"), QStringLiteral("a.mp3"), false));
    EXPECT_TRUE(patterns.isPathIgnored(QStringLiteral("sets/a.mp3"), false));
    EXPECT_TRUE(patterns.matches(QStringLiteral("x/a.m4a"), QStringLiteral("a.m4a"), false));
}

TEST(ScanIgnorePatternsTest, RelativeToRootDir) {
    const QStringList rootDirs{
            QStringLiteral("/home/dj/Music"),
            QStringLiteral("/home/dj/sets/"),
            QStringLiteral("/mnt/usb")};
    EXPECT_EQ(QStringLiteral("a/b.mp3"),
            ScanIgnorePatterns::relativeToRootDir(
                    rootDirs, QStringLiteral("/home/dj/Music/a/b.mp3")));
    // A trailing separator of the music directory makes no difference
    EXPECT_EQ(QStringLiteral("b.mp3"),
            ScanIgnorePatterns::relativeToRootDir(
                    rootDirs, QStringLiteral("/home/dj/sets/b.mp3")));
    EXPECT_EQ(QString(),
            ScanIgnorePatterns::relativeToRootDir(
                    rootDirs, QStringLiteral("/home/dj/sets")));
    EXPECT_EQ(QString(),
            ScanIgnorePatterns::relativeToRootDir(
                    rootDirs, QStringLiteral("/mnt/usb")));
    EXPECT_EQ(std::nullopt,
            ScanIgnorePatterns::relativeToRootDir(
                    rootDirs, QStringLiteral("/home/dj/Musical/a.mp3")));
    EXPECT_EQ(std::nullopt,
            ScanIgnorePatterns::relativeToRootDir(
                    rootDirs, QStringLiteral("/home/dj")));
}
