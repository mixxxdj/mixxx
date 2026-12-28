#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QMap>
#include <QSignalSpy>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "library/scanner/libraryscanner.h"
#include "test/librarytest.h"

class LibraryScannerTest : public LibraryTest {
  protected:
    LibraryScannerTest()
            : m_libraryScanner(dbConnectionPooler(), config()) {
    }

    void copyTestTrack(const QString& targetPath) {
        ASSERT_TRUE(QDir().mkpath(QFileInfo(targetPath).absolutePath()));
        ASSERT_TRUE(QFile::copy(
                getTestDir().filePath(QStringLiteral("id3-test-data/artist.mp3")),
                targetPath));
    }

    void setIgnorePatterns(const QString& patterns) {
        ASSERT_TRUE(internalCollection()->setScanIgnorePatterns(patterns));
        ASSERT_EQ(patterns, internalCollection()->getScanIgnorePatterns());
    }

    void scanAndWait() {
        if (!m_libraryScanner.isRunning()) {
            // The scanner thread is not started by the constructor
            m_libraryScanner.start();
        }
        QSignalSpy scanFinished(&m_libraryScanner, &LibraryScanner::scanFinished);
        m_libraryScanner.scan();
        ASSERT_TRUE(scanFinished.wait(60000));
    }

    // Returns the missing state of all tracks, keyed by their path
    // relative to rootDir.
    QMap<QString, bool> missingByRelativePath(const QString& rootDir) {
        QMap<QString, bool> result;
        QSqlQuery query(dbConnection());
        EXPECT_TRUE(query.exec(QStringLiteral(
                "SELECT location,fs_deleted FROM track_locations")));
        while (query.next()) {
            result.insert(
                    QDir(rootDir).relativeFilePath(query.value(0).toString()),
                    query.value(1).toBool());
        }
        return result;
    }

    LibraryScanner m_libraryScanner;
};

TEST_F(LibraryScannerTest, ScannerRoundtrip) {
    // Normal flow:
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);
    m_libraryScanner.changeScannerState(LibraryScanner::STARTING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::STARTING);
    m_libraryScanner.changeScannerState(LibraryScanner::SCANNING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::SCANNING);
    m_libraryScanner.changeScannerState(LibraryScanner::FINISHED);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);

    // No Tracks:
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);
    m_libraryScanner.changeScannerState(LibraryScanner::STARTING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::STARTING);
    m_libraryScanner.changeScannerState(LibraryScanner::IDLE);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);

    // Cancel during scanning:
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);
    m_libraryScanner.changeScannerState(LibraryScanner::STARTING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::STARTING);
    m_libraryScanner.changeScannerState(LibraryScanner::SCANNING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::SCANNING);
    m_libraryScanner.changeScannerState(LibraryScanner::CANCELING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::CANCELING);
    m_libraryScanner.changeScannerState(LibraryScanner::FINISHED);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);
    m_libraryScanner.changeScannerState(LibraryScanner::IDLE);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);

    // restart during canceling :
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);
    m_libraryScanner.changeScannerState(LibraryScanner::CANCELING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::CANCELING);
    m_libraryScanner.changeScannerState(LibraryScanner::STARTING);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::CANCELING);
    m_libraryScanner.changeScannerState(LibraryScanner::IDLE);
    EXPECT_EQ(m_libraryScanner.m_state, LibraryScanner::IDLE);
}

TEST_F(LibraryScannerTest, IgnorePatterns) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString rootDir = QDir(tempDir.path()).canonicalPath();
    const QString kept = QStringLiteral("keep/a.mp3");
    const QString inAnchoredDir = QStringLiteral("Wife-rips/album/b.mp3");
    const QString inNestedDir = QStringLiteral("mixes/dj sets/c.mp3");
    const QString ignoredFile = QStringLiteral("keep/skip.mp3");
    const QString notAnchored = QStringLiteral("keep/Wife-rips/d.mp3");
    for (const QString& path :
            {kept, inAnchoredDir, inNestedDir, ignoredFile, notAnchored}) {
        copyTestTrack(rootDir + QChar('/') + path);
    }
    ASSERT_EQ(DirectoryDAO::AddResult::Ok,
            trackCollectionManager()->addDirectory(mixxx::FileInfo(rootDir)));

    // Without patterns all tracks are added
    scanAndWait();
    QMap<QString, bool> missing = missingByRelativePath(rootDir);
    ASSERT_EQ(5, missing.size());
    for (auto it = missing.cbegin(); it != missing.cend(); ++it) {
        EXPECT_FALSE(it.value()) << qPrintable(it.key());
    }

    // The preview predicts the effect of new patterns without a scan
    const QString patterns = QStringLiteral("# comment\n/Wife-rips/\ndj sets/\nskip.mp3\n");
    const QStringList excludedLocations{
            rootDir + QChar('/') + inAnchoredDir,
            rootDir + QChar('/') + ignoredFile,
            rootDir + QChar('/') + inNestedDir};
    auto preview = internalCollection()->previewScanIgnorePatterns(patterns);
    EXPECT_EQ(excludedLocations, preview.excludedTracks);
    EXPECT_TRUE(preview.restoredTracks.isEmpty());

    // Excluded tracks that are already in the library become missing
    setIgnorePatterns(patterns);
    scanAndWait();
    missing = missingByRelativePath(rootDir);
    ASSERT_EQ(5, missing.size());
    EXPECT_FALSE(missing.value(kept));
    EXPECT_TRUE(missing.value(inAnchoredDir));
    EXPECT_TRUE(missing.value(inNestedDir));
    EXPECT_TRUE(missing.value(ignoredFile));
    EXPECT_FALSE(missing.value(notAnchored));

    // Nothing left to exclude, removing the patterns would restore them
    preview = internalCollection()->previewScanIgnorePatterns(patterns);
    EXPECT_TRUE(preview.excludedTracks.isEmpty());
    EXPECT_TRUE(preview.restoredTracks.isEmpty());
    preview = internalCollection()->previewScanIgnorePatterns(QString());
    EXPECT_TRUE(preview.excludedTracks.isEmpty());
    EXPECT_EQ(excludedLocations, preview.restoredTracks);

    // The result is stable when nothing changes
    scanAndWait();
    EXPECT_EQ(missing, missingByRelativePath(rootDir));

    // Excluded files are not added
    copyTestTrack(rootDir + QStringLiteral("/Wife-rips/new.mp3"));
    scanAndWait();
    EXPECT_EQ(missing, missingByRelativePath(rootDir));

    // Removing the patterns restores the tracks and adds the new one
    setIgnorePatterns(QString());
    scanAndWait();
    missing = missingByRelativePath(rootDir);
    ASSERT_EQ(6, missing.size());
    for (auto it = missing.cbegin(); it != missing.cend(); ++it) {
        EXPECT_FALSE(it.value()) << qPrintable(it.key());
    }
}

TEST_F(LibraryScannerTest, IgnoredTracksAreNotRelocated) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString rootDir = QDir(tempDir.path()).canonicalPath();
    const QString excluded = QStringLiteral("Wife-rips/album/01.mp3");
    copyTestTrack(rootDir + QChar('/') + excluded);
    ASSERT_EQ(DirectoryDAO::AddResult::Ok,
            trackCollectionManager()->addDirectory(mixxx::FileInfo(rootDir)));
    scanAndWait();
    setIgnorePatterns(QStringLiteral("/Wife-rips/"));
    scanAndWait();
    QMap<QString, bool> missing = missingByRelativePath(rootDir);
    ASSERT_EQ(1, missing.size());
    ASSERT_TRUE(missing.value(excluded));

    // A new file with the same name and duration is not the excluded track
    // at a new location, because the excluded file has not been moved.
    const QString added = QStringLiteral("other/album/01.mp3");
    copyTestTrack(rootDir + QChar('/') + added);
    scanAndWait();
    missing = missingByRelativePath(rootDir);
    ASSERT_EQ(2, missing.size());
    EXPECT_TRUE(missing.contains(excluded));
    EXPECT_TRUE(missing.value(excluded));
    EXPECT_TRUE(missing.contains(added));
    EXPECT_FALSE(missing.value(added));
}
