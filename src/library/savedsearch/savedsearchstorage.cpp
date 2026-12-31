#include "library/savedsearch/savedsearchstorage.h"

#include <QSqlQuery>
#include <QSqlRecord>
#include <QVariant>

#include "moc_savedsearchstorage.cpp"
#include "util/assert.h"
#include "util/logger.h"

namespace {
const mixxx::Logger kLogger("SavedSearchStorage");

const QString kTable = QStringLiteral("saved_searches");
const QString kColumnId = QStringLiteral("id");
const QString kColumnName = QStringLiteral("name");
const QString kColumnQuery = QStringLiteral("query");
} // anonymous namespace

SavedSearchStorage::SavedSearchStorage(const QSqlDatabase& database, QObject* parent)
        : QObject(parent),
          m_database(database) {
    // Ensure table exists in case schema migration has not run yet
    QSqlQuery query(m_database);
    const QString createTableSql = QStringLiteral(
            "CREATE TABLE IF NOT EXISTS %1 ("
            "%2 INTEGER PRIMARY KEY AUTOINCREMENT, "
            "%3 TEXT NOT NULL, "
            "%4 TEXT NOT NULL);")
                                           .arg(kTable, kColumnId, kColumnName, kColumnQuery);
    if (!query.exec(createTableSql)) {
        kLogger.warning() << "Failed to create table" << kTable;
    }
}

SavedSearchId SavedSearchStorage::createSavedSearch(const QString& name, const QString& query) {
    const QString statement = QStringLiteral(
            "INSERT INTO %1 (%2, %3) VALUES (:name, :query);")
                                      .arg(kTable, kColumnName, kColumnQuery);

    QSqlQuery sqlQuery(m_database);
    if (!sqlQuery.prepare(statement)) {
        kLogger.warning() << "Failed to prepare insert query for" << kTable;
        return SavedSearchId();
    }
    sqlQuery.bindValue(QStringLiteral(":name"), name);
    sqlQuery.bindValue(QStringLiteral(":query"), query);

    if (!sqlQuery.exec()) {
        kLogger.warning() << "Failed to insert into" << kTable;
        return SavedSearchId();
    }

    const auto id = SavedSearchId(sqlQuery.lastInsertId());
    emit savedSearchInserted(id);
    return id;
}

bool SavedSearchStorage::updateSavedSearch(
        SavedSearchId id, const QString& name, const QString& query) {
    VERIFY_OR_DEBUG_ASSERT(id.isValid()) {
        return false;
    }

    const QString statement = QStringLiteral(
            "UPDATE %1 SET %2=:name, %3=:query WHERE %4=:id;")
                                      .arg(kTable, kColumnName, kColumnQuery, kColumnId);

    QSqlQuery sqlQuery(m_database);
    if (!sqlQuery.prepare(statement)) {
        kLogger.warning() << "Failed to prepare update query for" << kTable;
        return false;
    }
    sqlQuery.bindValue(QStringLiteral(":name"), name);
    sqlQuery.bindValue(QStringLiteral(":query"), query);
    sqlQuery.bindValue(QStringLiteral(":id"), id.toVariant());

    if (!sqlQuery.exec()) {
        kLogger.warning() << "Failed to update" << kTable << "id" << id;
        return false;
    }

    emit savedSearchUpdated(id);
    return true;
}

bool SavedSearchStorage::deleteSavedSearch(SavedSearchId id) {
    VERIFY_OR_DEBUG_ASSERT(id.isValid()) {
        return false;
    }

    const QString statement = QStringLiteral(
            "DELETE FROM %1 WHERE %2=:id;")
                                      .arg(kTable, kColumnId);

    QSqlQuery sqlQuery(m_database);
    if (!sqlQuery.prepare(statement)) {
        kLogger.warning() << "Failed to prepare delete query for" << kTable;
        return false;
    }
    sqlQuery.bindValue(QStringLiteral(":id"), id.toVariant());

    if (!sqlQuery.exec()) {
        kLogger.warning() << "Failed to delete from" << kTable << "id" << id;
        return false;
    }

    emit savedSearchDeleted(id);
    return true;
}

bool SavedSearchStorage::readSavedSearch(SavedSearchId id, SavedSearch* pSavedSearch) const {
    VERIFY_OR_DEBUG_ASSERT(id.isValid() && pSavedSearch != nullptr) {
        return false;
    }

    const QString statement = QStringLiteral(
            "SELECT %1, %2, %3 FROM %4 WHERE %1=:id;")
                                      .arg(kColumnId, kColumnName, kColumnQuery, kTable);

    QSqlQuery sqlQuery(m_database);
    if (!sqlQuery.prepare(statement)) {
        kLogger.warning() << "Failed to prepare select query for" << kTable;
        return false;
    }
    sqlQuery.bindValue(QStringLiteral(":id"), id.toVariant());

    if (!sqlQuery.exec() || !sqlQuery.first()) {
        return false;
    }

    pSavedSearch->id = SavedSearchId(sqlQuery.value(0));
    pSavedSearch->name = sqlQuery.value(1).toString();
    pSavedSearch->query = sqlQuery.value(2).toString();
    return true;
}

QList<SavedSearch> SavedSearchStorage::readAllSavedSearches() const {
    QList<SavedSearch> result;

    const QString statement = QStringLiteral(
            "SELECT %1, %2, %3 FROM %4 ORDER BY %2 COLLATE NOCASE ASC;")
                                      .arg(kColumnId, kColumnName, kColumnQuery, kTable);

    QSqlQuery sqlQuery(m_database);
    if (!sqlQuery.exec(statement)) {
        kLogger.warning() << "Failed to select all from" << kTable;
        return result;
    }

    while (sqlQuery.next()) {
        SavedSearch item;
        item.id = SavedSearchId(sqlQuery.value(0));
        item.name = sqlQuery.value(1).toString();
        item.query = sqlQuery.value(2).toString();
        result.append(item);
    }

    return result;
}
