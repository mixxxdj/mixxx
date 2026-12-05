#pragma once
// subsoniccache.h
//
// Downloads songs from the Subsonic server into a local cache directory, so
// that Mixxx can load them like any other file.
//
// Mixxx decks need a local file, so a song can only be loaded once it has
// been downloaded. The cache path of a song is known in advance
// (<cache dir>/<song id>.<suffix>) and stored as the track location in the
// library table; SubsonicPlaylistModel::getTrack() returns nothing until the
// file exists and moves the song to the front of the queue instead.

#include <QDir>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

class QFile;
class QNetworkReply;
class SubsonicClient;

class SubsonicCache : public QObject {
    Q_OBJECT
  public:
    struct Song {
        QString id;
        QString suffix;
    };

    SubsonicCache(SubsonicClient* pClient, const QString& cacheDir, QObject* parent = nullptr);
    ~SubsonicCache() override;

    /// Where the song will be stored. Does not check whether it exists.
    QString locationFor(const Song& song) const;
    bool isCached(const QString& location) const;

    /// Makes songs known, so that prioritize() can find them by location.
    void remember(const QList<Song>& songs);
    /// Appends songs to the download queue (skipping cached ones).
    void enqueue(const QList<Song>& songs);
    /// Downloads the song with this location next. Returns false if the
    /// location is unknown.
    bool prioritize(const QString& location);
    /// Drops all queued downloads. Running downloads are finished.
    void clearQueue();

    /// Where the cover image with this id is stored.
    QString coverLocationFor(const QString& coverArtId) const;
    /// Downloads cover images that are not cached yet; emits coverCached()
    /// for each one that arrives.
    void fetchCovers(const QSet<QString>& coverArtIds);

    int queuedCount() const {
        return m_queue.size() + static_cast<int>(m_running.size());
    }
    QString cacheDir() const {
        return m_cacheDir.absolutePath();
    }

  signals:
    void songCached(const QString& location);
    void coverCached(const QString& coverArtId, const QString& location);
    void queueChanged(int remaining);

  private:
    struct Download {
        Song song;
        QString location;
        QFile* pFile;
    };

    void startNext();
    void finishDownload(QNetworkReply* pReply);

    SubsonicClient* m_pClient;
    QDir m_cacheDir;
    QList<Song> m_queue;
    // All songs seen so far, by cache location
    QHash<QString, Song> m_knownSongs;
    // Locations of queued songs, to avoid duplicates
    QSet<QString> m_queuedLocations;
    QHash<QNetworkReply*, Download> m_running;
    // Cover ids being downloaded
    QSet<QString> m_pendingCovers;
};
