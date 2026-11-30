#include "library/dao/directorydao.h"

#include <QDir>

#include "library/queryutil.h"
#include "util/db/fwdsqlquery.h"
#include "util/logger.h"

namespace {

const mixxx::Logger kLogger("DirectoryDAO");

const QString kTable = QStringLiteral("directories");
const QString kLocationColumn = QStringLiteral("directory");

} // anonymous namespace

void DirectoryDAO::repairDatabase(const QSqlDatabase& database) {
    // Ensure the `directory` column in `track_locations` table is correct.
    // Use the directory part of the `location` column
    const QString repairDirStatemenet = QStringLiteral(
            "WITH RECURSIVE dir_path_finder AS ("
            "    SELECT id, location, length(location) AS idx "
            "    FROM track_locations "
            "    UNION ALL "
            // Looking for a /, starting from the end of `location`
            // Once found, store the position before that / as idx
            "    SELECT id, location, idx - 1 FROM dir_path_finder "
            "    WHERE idx > 1 AND substr(location, idx, 1) != '/'"
            ") "
            // For all rows where `directory` is not equal the part of `location`
            // before the last / (idx)
            // set `directory` to that `location` substring
            "UPDATE track_locations "
            "SET directory = substr(dpf.location, 1, dpf.idx - 1) "
            "FROM dir_path_finder dpf "
            "WHERE track_locations.id = dpf.id "
            "  AND substr(dpf.location, dpf.idx, 1) = '/' "
            "  AND track_locations.directory "
            "      IS NOT substr(dpf.location, 1, dpf.idx - 1);");

    FwdSqlQuery query(database, repairDirStatemenet);
    if (!query.execPrepared()) {
        LOG_FAILED_QUERY(query) << "Failed to execute track_locations directory path repair";
    }
}

QList<mixxx::FileInfo> DirectoryDAO::loadAllDirectories(
        bool skipInvalidOrMissing) const {
    DEBUG_ASSERT(m_database.isOpen());
    const auto statement =
            QStringLiteral("SELECT %1 FROM %2")
                    .arg(
                            kLocationColumn,
                            kTable);
    FwdSqlQuery query(
            m_database,
            statement);
    VERIFY_OR_DEBUG_ASSERT(query.execPrepared()) {
        return {};
    }

    QList<mixxx::FileInfo> allDirs;
    const auto locationIndex = query.fieldIndex(kLocationColumn);
    while (query.next()) {
        const auto locationValue =
                query.fieldValue(locationIndex).toString();
        auto fileInfo = mixxx::FileInfo(locationValue);
        if (skipInvalidOrMissing) {
            if (!fileInfo.exists() || !fileInfo.isDir()) {
                kLogger.debug()
                        << "Skipping to load invalid or missing directory"
                        << fileInfo;
                continue;
            }
        }
        allDirs.append(std::move(fileInfo));
    }
    return allDirs;
}

QList<DirectoryDAO::RootDirectoryInfo> DirectoryDAO::getRootDirectories() const {
    DEBUG_ASSERT(m_database.isOpen());
    const auto statement = QStringLiteral(
            "SELECT d.%1, COUNT(t.directory) AS total_track, SUM(l.duration) "
            "AS total_runtime FROM %2 d LEFT JOIN track_locations t ON d.%3 = "
            "t.directory LEFT JOIN library l ON t.id = l.id GROUP BY d.%4;")
                                   .arg(kLocationColumn,
                                           kTable,
                                           kLocationColumn,
                                           kLocationColumn);
    FwdSqlQuery query(
            m_database,
            statement);
    VERIFY_OR_DEBUG_ASSERT(query.execPrepared()) {
        return {};
    }

    QList<DirectoryDAO::RootDirectoryInfo> allDirs;
    const auto locationIndex = query.fieldIndex(kLocationColumn);
    const auto totalTrackIndex = query.fieldIndex("total_track");
    const auto totalRuntimeIndex = query.fieldIndex("total_runtime");
    while (query.next()) {
        const auto locationValue =
                query.fieldValue(locationIndex).toString();
        const auto totalTrackValue =
                query.fieldValue(totalTrackIndex).toUInt();
        const auto totalRuntimeValue =
                query.fieldValue(totalRuntimeIndex).toUInt();
        allDirs.append(DirectoryDAO::RootDirectoryInfo{
                locationValue, totalTrackValue, totalRuntimeValue});
    }
    return allDirs;
}

DirectoryDAO::AddResult DirectoryDAO::addDirectory(
        const mixxx::FileInfo& newDir) const {
    DEBUG_ASSERT(m_database.isOpen());
    if (!newDir.exists() || !newDir.isDir()) {
        kLogger.warning()
                << "Failed to add"
                << newDir.location()
                << ": Directory does not exist or is inaccessible";
        return AddResult::InvalidOrMissingDirectory;
    }
    if (!newDir.isReadable()) {
        kLogger.warning()
                << "Aborting to to add"
                << newDir.location()
                << ": Directory can not be read";
        return AddResult::UnreadableDirectory;
    }
    const auto newCanonicalLocation = newDir.canonicalLocation();
    DEBUG_ASSERT(!newCanonicalLocation.isEmpty());
    QList<mixxx::FileInfo> obsoleteChildDirs;
    // Ignore invalid or missing directories in order to allow adding new dirs
    // while the list contains e.g. currently unmounted removable drives.
    // Worst that can happen is that we have orphan tracks in the database that
    // would be moved to missing after the rescan (which is required anyway after
    // having added a new dir).
    for (auto&& oldDir : loadAllDirectories(true /* ignore missing */)) {
        const auto oldCanonicalLocation = oldDir.canonicalLocation();
        DEBUG_ASSERT(!oldCanonicalLocation.isEmpty());
        if (mixxx::FileInfo::isRootSubCanonicalLocation(
                    oldCanonicalLocation,
                    newCanonicalLocation)) {
            // New dir is a child of an existing dir, return
            return AddResult::AlreadyWatching;
        }
        if (mixxx::FileInfo::isRootSubCanonicalLocation(
                    newCanonicalLocation,
                    oldCanonicalLocation)) {
            // New dir is the parent of an existing dir. Remove the child from
            // the dir list.
            obsoleteChildDirs.append(std::move(oldDir));
        }
    }

    const auto statement =
            QStringLiteral("INSERT INTO %1 (%2) VALUES (:location)")
                    .arg(
                            kTable,
                            kLocationColumn);
    FwdSqlQuery query(m_database, statement);
    query.bindValue(
            QStringLiteral(":location"),
            newDir.location());
    VERIFY_OR_DEBUG_ASSERT(query.execPrepared()) {
        return AddResult::SqlError;
    }

    for (const auto& oldDir : obsoleteChildDirs) {
        if (RemoveResult::Ok != removeDirectory(oldDir)) {
            kLogger.warning()
                    << "Failed to remove obsolete child directory"
                    << oldDir.location();
            DEBUG_ASSERT(!"removeDirectory failed");
            continue;
        }
    }

    return AddResult::Ok;
}

DirectoryDAO::RemoveResult DirectoryDAO::removeDirectory(
        const mixxx::FileInfo& oldDir) const {
    DEBUG_ASSERT(m_database.isOpen());
    const auto statement =
            QStringLiteral("DELETE FROM %1 WHERE %2=:location")
                    .arg(
                            kTable,
                            kLocationColumn);
    FwdSqlQuery query(
            m_database,
            statement);
    query.bindValue(
            QStringLiteral(":location"),
            oldDir.location());
    VERIFY_OR_DEBUG_ASSERT(query.execPrepared()) {
        return RemoveResult::SqlError;
    }

    if (query.numRowsAffected() < 1) {
        return RemoveResult::NotFound;
    }
    DEBUG_ASSERT(query.numRowsAffected() == 1);

    return RemoveResult::Ok;
}

std::pair<DirectoryDAO::RelocateResult, QList<RelocatedTrack>> DirectoryDAO::relocateDirectory(
        const QString& oldDirectory,
        const QString& newDirectory) const {
    // Don't verify the old directory with
    // DEBUG_ASSERT(oldDirectory == mixxx::FileInfo(oldDirectory).location());
    // The path may have been set on another OS and therefore it will not have a
    //  valid location.
    // Just work with the QString; in case of an invalid path track relocation
    // will simply fail if the database query yields no results.
    const mixxx::FileInfo newFileInfo(newDirectory);
    DEBUG_ASSERT(newDirectory == newFileInfo.location());

    if (!newFileInfo.exists() || !newFileInfo.isDir()) {
        kLogger.warning()
                << "Aborting to relocate"
                << oldDirectory
                << ": "
                << newDirectory
                << "does not exist or is inaccessible";
        return {RelocateResult::InvalidOrMissingDirectory, {}};
    }
    if (!newFileInfo.isReadable()) {
        kLogger.warning()
                << "Aborting to relocate"
                << oldDirectory
                << ": "
                << newDirectory
                << "can not be read";
        return {RelocateResult::UnreadableDirectory, {}};
    }

    // Check if the new dir is a child of an existing dir.
    bool newIsChildOfExistingDir = false;
    const auto rootDirs = loadAllDirectories(true /* skipInvalidOrMissing */);
    for (const auto& rootDir : rootDirs) {
        if (rootDir.location() == oldDirectory) {
            continue;
        }
        const auto rootDirLocation = rootDir.canonicalLocation();
        DEBUG_ASSERT(!rootDirLocation.isEmpty());
        if (mixxx::FileInfo::isRootSubCanonicalLocation(
                    rootDirLocation,
                    newFileInfo.canonicalLocation())) {
            const mixxx::FileInfo oldFileInfo(oldDirectory);
            const auto result = removeDirectory(oldFileInfo);
            if (result != DirectoryDAO::RemoveResult::Ok) {
                kLogger.warning() << "could not relocate directory"
                                  << oldDirectory << "to" << newDirectory;
                return {RelocateResult::SqlError, {}};
            }
            newIsChildOfExistingDir = true;
            break;
        }
    }

    if (!newIsChildOfExistingDir) {
        // Replace old with new dir
        // TODO(rryan): This method could use error reporting. It can fail in
        // mysterious ways for example if a track in the oldDirectory also has a zombie
        // track location in newDirectory then the replace query will fail because the
        // location column becomes non-unique.
        const auto swapStatement =
                QStringLiteral(
                        "UPDATE %1 SET %2=:newDirectory "
                        "WHERE %2=:oldDirectory")
                        .arg(
                                kTable,
                                kLocationColumn);
        FwdSqlQuery swapQuery(m_database, swapStatement);
        swapQuery.bindValue(":newDirectory", newDirectory);
        swapQuery.bindValue(":oldDirectory", oldDirectory);
        if (!swapQuery.execPrepared()) {
            LOG_FAILED_QUERY(swapQuery) << "could not relocate directory"
                                        << oldDirectory << "to" << newDirectory;
            return {RelocateResult::SqlError, {}};
        }
    }

    // Appending '/' is required to disambiguate files from parent
    // directories, e.g. "a/b.mp3" and "a/b/c.mp3" where "a/b" would
    // match both instead of only files in the parent directory "a/b/".
    DEBUG_ASSERT(!oldDirectory.endsWith('/'));
    const QString oldDirectoryPrefix = oldDirectory + '/';
    const auto collectTracksStatement = QStringLiteral(
            "SELECT library.id,track_locations.id,track_locations.location "
            "FROM library INNER JOIN track_locations ON "
            "track_locations.id=library.location WHERE "
            "INSTR(track_locations.location,:oldDirectoryPrefix)=1");
    FwdSqlQuery collectTracksQuery(m_database, collectTracksStatement);
    collectTracksQuery.bindValue(":oldDirectoryPrefix", oldDirectoryPrefix);
    if (!collectTracksQuery.execPrepared()) {
        LOG_FAILED_QUERY(collectTracksQuery) << "could not relocate path of tracks";
        return {RelocateResult::SqlError, {}};
    }

    QList<DbId> loc_ids;
    QList<RelocatedTrack> relocatedTracks;
    while (collectTracksQuery.next()) {
        const auto oldLocation = collectTracksQuery.fieldValue(2).toString();
        const int oldSuffixLen = oldLocation.size() - oldDirectory.size();
        QString newLocation = newDirectory + oldLocation.right(oldSuffixLen);
        DEBUG_ASSERT(oldLocation.startsWith(oldDirectoryPrefix));
        loc_ids.append(DbId(collectTracksQuery.fieldValue(1)));
        const auto trackId = TrackId(collectTracksQuery.fieldValue(0));
        auto missingTrackRef = TrackRef::fromFilePath(
                oldLocation,
                std::move(trackId));
        auto addedTrackRef = TrackRef::fromFilePath(
                newLocation); // without TrackId, because no new track will be added!
        relocatedTracks.append(RelocatedTrack(
                std::move(missingTrackRef),
                std::move(addedTrackRef)));
    }

    // Also update information in the track_locations table. This is where mixxx
    // gets the location information for a track.
    const auto relocateTracksStatement = QStringLiteral(
            "UPDATE track_locations SET location=:newloc, directory=:newdir WHERE id=:id");
    FwdSqlQuery relocateTracksQuery(m_database, relocateTracksStatement);
    for (int i = 0; i < loc_ids.size(); ++i) {
        const QString newLoc = relocatedTracks.at(i).updatedTrackRef().getLocation();
        relocateTracksQuery.bindValue(QStringLiteral(":newloc"), newLoc);
        const QString newDir = newLoc.left(newLoc.lastIndexOf('/'));
        relocateTracksQuery.bindValue(QStringLiteral(":newdir"), newDir);
        relocateTracksQuery.bindValue(QStringLiteral(":id"), loc_ids.at(i).toVariant());
        if (!relocateTracksQuery.execPrepared()) {
            LOG_FAILED_QUERY(relocateTracksQuery) << "could not relocate path of track";
            return {RelocateResult::SqlError, relocatedTracks};
        }
    }

    qDebug() << "Relocated tracks:" << relocatedTracks.size();
    return {RelocateResult::Ok, relocatedTracks};
}
