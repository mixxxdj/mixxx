#pragma once

#include "library/baseexternalplaylistmodel.h"

class SubsonicCache;
class TrackCollectionManager;

class SubsonicPlaylistModel : public BaseExternalPlaylistModel {
    Q_OBJECT
  public:
    SubsonicPlaylistModel(QObject* parent,
            TrackCollectionManager* pTrackCollectionManager,
            QSharedPointer<BaseTrackCache> trackSource,
            SubsonicCache* pCache);

    /// Returns a track only once its file is in the local cache.
    TrackPointer getTrack(const QModelIndex& index) const override;

    /// In server search mode the search box text is not used to filter the
    /// rows locally but sent to the server (see serverSearchRequested()).
    void setServerSearchEnabled(bool enabled) {
        m_serverSearch = enabled;
    }
    void search(const QString& searchText) override;
    const QString currentSearch() const override;
    /// Re-reads the rows after the server returned new search results.
    void showServerSearchResults();
    bool isColumnHiddenByDefault(int column) override;

  signals:
    /// A track was requested that is still being downloaded.
    void songNotReady(const QString& location);
    void serverSearchRequested(const QString& query);

  protected:
    void initSortColumnMapping() override;

  private:
    SubsonicCache* const m_pCache;
    bool m_serverSearch;
    QString m_serverQuery;
};
