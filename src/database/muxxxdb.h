#pragma once

#include "preferences/usersettings.h"
#include "util/db/dbconnectionpool.h"

class QSqlDatabase;

class MuxxxDb : public QObject {
    Q_OBJECT

  public:
    static const QString kDefaultSchemaFile;

    static const int kRequiredSchemaVersion;

    static bool initDatabaseSchema(
            const QSqlDatabase& database,
            int schemaVersion = kRequiredSchemaVersion,
            const QString& schemaFile = kDefaultSchemaFile);

    explicit MuxxxDb(
            const UserSettingsPointer& pConfig,
            bool inMemoryConnection = false);

    muxxx::DbConnectionPoolPtr connectionPool() const {
        return m_pDbConnectionPool;
    }

  private:
    muxxx::DbConnectionPoolPtr m_pDbConnectionPool;
};
