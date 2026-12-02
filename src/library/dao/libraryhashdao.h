#pragma once

#include <QObject>
#include <QHash>
#include <QString>

#include "library/dao/dao.h"
#include "util/cache.h"

class LibraryHashDAO : public DAO {
  public:
    ~LibraryHashDAO() override = default;

    QHash<QString, muxxx::cache_key_t> getDirectoryHashes();
    muxxx::cache_key_t getDirectoryHash(const QString& dirPath);
    void saveDirectoryHash(const QString& dirPath, muxxx::cache_key_t hash);
    void updateDirectoryHash(const QString& dirPath, muxxx::cache_key_t newHash,
                             int dir_deleted);
    void clearDirectoryHash(const QString& dirPath);
    void markAsExisting(const QString& dirPath);
    void invalidateAllDirectories();
    void markUnverifiedDirectoriesAsDeleted();
    void removeDeletedDirectoryHashes();
    void updateDirectoryStatuses(const QStringList& dirPaths,
                                 const bool deleted, const bool verified);
    QStringList getDeletedDirectories();
};
