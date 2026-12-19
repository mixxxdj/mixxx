#pragma once
// subsonicfeature.h
//
// Library feature for Subsonic / OpenSubsonic servers (Navidrome, Gonic,
// Airsonic-Advanced, DroppedNeedle, ...).
//
// Sidebar:
//   Subsonic
//   ├── Search           (uses the search box; queries the server)
//   ├── Starred
//   ├── Random
//   ├── Recently Added   (albums, loaded on demand)
//   ├── Artists          (artists → albums, loaded on demand)
//   └── Playlists        (loaded on demand)
//
// Structure follows SeratoFeature: songs are stored in temporary SQL tables
// (subsonic_library, subsonic_playlists, subsonic_playlist_tracks) that are
// dropped on shutdown. Every sidebar entry that shows songs is one row in
// subsonic_playlists, named after its sidebar key (e.g. "album:<id>").
//
// Songs are downloaded into a local cache (SubsonicCache) before they can be
// loaded into a deck; see subsoniccache.h. Cover images are downloaded into
// the same cache and stored in the coverart_* columns as FILE covers.

#include <QHash>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include "library/baseexternallibraryfeature.h"
#include "library/subsonic/subsoniccache.h"
#include "library/subsonic/subsonicclient.h"
#include "util/parented_ptr.h"

class BaseTrackCache;
class SubsonicPlaylistModel;
class WLibraryTextBrowser;

class SubsonicFeature : public BaseExternalLibraryFeature {
    Q_OBJECT
  public:
    SubsonicFeature(Library* pLibrary, UserSettingsPointer pConfig);
    ~SubsonicFeature() override;

    QVariant title() override;
    static bool isSupported();
    void bindLibraryWidget(WLibrary* libraryWidget,
            KeyboardEventFilter* keyboard) override;

    TreeItemModel* sidebarModel() const override;

  public slots:
    void activate() override;
    void activateChild(const QModelIndex& index) override;

  private slots:
    void htmlLinkClicked(const QUrl& link);
    void updateHomeView();
    void slotSongNotReady(const QString& location);
    void slotServerSearchRequested(const QString& query);
    void slotCoverCached(const QString& coverArtId, const QString& location);

  private:
    QString formatRootViewHtml() const;
    void buildSidebarTree();
    bool editSettings();
    void ensureConnected();

    /// Fetches the children of a folder entry (artists, albums, playlists).
    void loadChildren(const QString& key, const QPersistentModelIndex& index);
    void setChildren(const QPersistentModelIndex& index,
            std::vector<std::unique_ptr<TreeItem>>&& children);

    /// Fetches the songs of an entry and shows them in the track table.
    void loadSongs(const QString& key);
    void showSongs(const QString& key, const QJsonArray& songs);
    /// Writes the songs of an entry to the database, starts prefetching
    /// and fetches missing covers.
    void storeSongs(const QString& key, const QJsonArray& songs);
    void showSearch();

    struct CoverData {
        QString location;
        QByteArray digest;
        QVariant color;
    };
    /// Cover data for a cached cover image, or nullptr if not cached.
    const CoverData* coverData(const QString& coverArtId);

    std::unique_ptr<BaseSqlTableModel> createPlaylistModelForPlaylist(
            const QVariant& data) override;

    parented_ptr<TreeItemModel> m_pSidebarModel;
    parented_ptr<SubsonicClient> m_pClient;
    parented_ptr<SubsonicCache> m_pCache;
    QSharedPointer<BaseTrackCache> m_trackSource;
    SubsonicPlaylistModel* m_pPlaylistModel;
    SubsonicPlaylistModel* m_pSearchModel;
    QPointer<WLibraryTextBrowser> m_pHomeView;

    // Folder entries whose children have been fetched
    QSet<QString> m_loadedFolders;
    // Key of the songs list that should be shown when its request finishes;
    // older requests are ignored.
    QString m_pendingSongsKey;
    int m_prefetchCount;
    // Only the response to the latest search query is shown
    int m_searchSequence;
    QHash<QString, CoverData> m_coverData;
    // Refreshes the visible track list after covers arrived
    QTimer m_coverRefreshTimer;
};
