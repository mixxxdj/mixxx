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
    bool isColumnHiddenByDefault(int column) override;

  signals:
    /// A track was requested that is still being downloaded.
    void songNotReady(const QString& location);

  protected:
    void initSortColumnMapping() override;

  private:
    SubsonicCache* const m_pCache;
};
