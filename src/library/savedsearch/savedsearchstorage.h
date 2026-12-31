#pragma once

#include <QList>
#include <QObject>
#include <QSqlDatabase>

#include "library/savedsearch/savedsearch.h"

/// Storage and data access object for saved searches in SQLite database.
class SavedSearchStorage : public QObject {
    Q_OBJECT
  public:
    explicit SavedSearchStorage(const QSqlDatabase& database, QObject* parent = nullptr);

    /// Inserts a new saved search and returns its database ID.
    SavedSearchId createSavedSearch(const QString& name, const QString& query);

    /// Updates the name and query of an existing saved search.
    bool updateSavedSearch(SavedSearchId id, const QString& name, const QString& query);

    /// Deletes a saved search by ID.
    bool deleteSavedSearch(SavedSearchId id);

    /// Reads a single saved search by ID into *pSavedSearch.
    bool readSavedSearch(SavedSearchId id, SavedSearch* pSavedSearch) const;

    /// Returns all saved searches sorted by name.
    QList<SavedSearch> readAllSavedSearches() const;

  signals:
    void savedSearchInserted(SavedSearchId id);
    void savedSearchUpdated(SavedSearchId id);
    void savedSearchDeleted(SavedSearchId id);

  private:
    QSqlDatabase m_database;
};
