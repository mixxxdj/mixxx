#include "library/subsonic/subsoniccache.h"

#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

#include "library/subsonic/subsonicclient.h"
#include "moc_subsoniccache.cpp"
#include "util/logger.h"

namespace {

const mixxx::Logger kLogger("SubsonicCache");

constexpr int kMaxParallelDownloads = 2;
// Large enough for the cover art widget, small enough to load quickly
constexpr int kCoverSize = 600;

// Song ids are opaque strings; keep them file name safe.
QString safeFileName(const QString& id) {
    static const QRegularExpression kUnsafe(QStringLiteral("[^A-Za-z0-9._-]"));
    QString name = id;
    name.replace(kUnsafe, QStringLiteral("_"));
    return name;
}

QString safeSuffix(const QString& suffix) {
    static const QRegularExpression kUnsafe(QStringLiteral("[^A-Za-z0-9]"));
    QString result = suffix.toLower();
    result.remove(kUnsafe);
    return result.isEmpty() ? QStringLiteral("mp3") : result;
}

} // anonymous namespace

SubsonicCache::SubsonicCache(
        SubsonicClient* pClient, const QString& cacheDir, QObject* parent)
        : QObject(parent),
          m_pClient(pClient),
          m_cacheDir(cacheDir) {
    if (!m_cacheDir.mkpath(QStringLiteral("."))) {
        kLogger.warning() << "Could not create cache directory" << cacheDir;
    }
}

SubsonicCache::~SubsonicCache() {
    for (auto it = m_running.begin(); it != m_running.end(); ++it) {
        it.key()->abort();
        it.value().pFile->remove();
        delete it.value().pFile;
    }
}

QString SubsonicCache::locationFor(const Song& song) const {
    return m_cacheDir.absoluteFilePath(
            safeFileName(song.id) + QChar('.') + safeSuffix(song.suffix));
}

QString SubsonicCache::coverLocationFor(const QString& coverArtId) const {
    return m_cacheDir.absoluteFilePath(
            QStringLiteral("covers/") + safeFileName(coverArtId) + QStringLiteral(".img"));
}

void SubsonicCache::fetchCovers(const QSet<QString>& coverArtIds) {
    for (const auto& coverArtId : coverArtIds) {
        if (coverArtId.isEmpty() || m_pendingCovers.contains(coverArtId)) {
            continue;
        }
        const QString location = coverLocationFor(coverArtId);
        if (QFileInfo::exists(location)) {
            continue;
        }
        m_cacheDir.mkpath(QStringLiteral("covers"));
        m_pendingCovers.insert(coverArtId);
        QNetworkReply* pReply = m_pClient->network()->get(
                QNetworkRequest(m_pClient->coverArtUrl(coverArtId, kCoverSize)));
        connect(pReply, &QNetworkReply::finished, this, [this, pReply, coverArtId, location]() {
            pReply->deleteLater();
            m_pendingCovers.remove(coverArtId);
            const QByteArray data = pReply->readAll();
            const QString contentType =
                    pReply->header(QNetworkRequest::ContentTypeHeader).toString();
            if (pReply->error() != QNetworkReply::NoError || data.isEmpty() ||
                    !contentType.startsWith(QStringLiteral("image/"))) {
                // Many songs have no cover; not worth a warning
                kLogger.debug() << "No cover for" << coverArtId;
                return;
            }
            QFile file(location);
            if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) {
                kLogger.warning() << "Could not write cover" << location;
                file.remove();
                return;
            }
            file.close();
            emit coverCached(coverArtId, location);
        });
    }
}

bool SubsonicCache::isCached(const QString& location) const {
    return QFileInfo::exists(location);
}

void SubsonicCache::remember(const QList<Song>& songs) {
    for (const auto& song : songs) {
        m_knownSongs.insert(locationFor(song), song);
    }
}

void SubsonicCache::enqueue(const QList<Song>& songs) {
    remember(songs);
    for (const auto& song : songs) {
        const QString location = locationFor(song);
        if (isCached(location) || m_queuedLocations.contains(location)) {
            continue;
        }
        m_queuedLocations.insert(location);
        m_queue.append(song);
    }
    emit queueChanged(queuedCount());
    startNext();
}

bool SubsonicCache::prioritize(const QString& location) {
    const auto it = m_knownSongs.constFind(location);
    if (it == m_knownSongs.constEnd()) {
        return false;
    }
    if (isCached(location)) {
        return true;
    }
    for (const auto& download : std::as_const(m_running)) {
        if (download.location == location) {
            return true; // already downloading
        }
    }
    const Song song = it.value();
    for (int i = 0; i < m_queue.size(); ++i) {
        if (m_queue[i].id == song.id) {
            m_queue.removeAt(i);
            break;
        }
    }
    m_queuedLocations.insert(location);
    m_queue.prepend(song);
    emit queueChanged(queuedCount());
    startNext();
    return true;
}

void SubsonicCache::clearQueue() {
    for (const auto& song : std::as_const(m_queue)) {
        m_queuedLocations.remove(locationFor(song));
    }
    m_queue.clear();
    emit queueChanged(queuedCount());
}

void SubsonicCache::startNext() {
    while (m_running.size() < kMaxParallelDownloads && !m_queue.isEmpty()) {
        const Song song = m_queue.takeFirst();
        const QString location = locationFor(song);
        if (isCached(location)) {
            m_queuedLocations.remove(location);
            continue;
        }
        // Write to a temporary file, so that a half finished download is
        // never mistaken for a cached song.
        auto* pFile = new QFile(location + QStringLiteral(".part"));
        if (!pFile->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            kLogger.warning() << "Could not write" << pFile->fileName()
                              << pFile->errorString();
            delete pFile;
            m_queuedLocations.remove(location);
            continue;
        }

        QNetworkRequest request(m_pClient->streamUrl(song.id));
        // The transfer timeout of the client's QNetworkAccessManager only
        // fires when no data arrives, so large files are fine.
        QNetworkReply* pReply = m_pClient->network()->get(request);
        m_running.insert(pReply, Download{song, location, pFile});
        connect(pReply, &QNetworkReply::readyRead, this, [this, pReply]() {
            const auto it = m_running.constFind(pReply);
            if (it != m_running.constEnd()) {
                it.value().pFile->write(pReply->readAll());
            }
        });
        connect(pReply, &QNetworkReply::finished, this, [this, pReply]() {
            finishDownload(pReply);
        });
    }
}

void SubsonicCache::finishDownload(QNetworkReply* pReply) {
    pReply->deleteLater();
    const auto it = m_running.find(pReply);
    if (it == m_running.end()) {
        return;
    }
    const Download download = it.value();
    m_running.erase(it);
    m_queuedLocations.remove(download.location);

    download.pFile->write(pReply->readAll());
    download.pFile->close();

    const QString contentType =
            pReply->header(QNetworkRequest::ContentTypeHeader).toString();
    // Subsonic servers report errors as JSON/XML with HTTP status 200
    const bool isErrorDocument = contentType.contains(QStringLiteral("json")) ||
            contentType.contains(QStringLiteral("xml"));
    if (pReply->error() != QNetworkReply::NoError || isErrorDocument ||
            download.pFile->size() == 0) {
        kLogger.warning() << "Download failed for song" << download.song.id
                          << (isErrorDocument ? QStringLiteral("server returned an error")
                                              : pReply->errorString());
        download.pFile->remove();
    } else {
        QFile::remove(download.location);
        if (download.pFile->rename(download.location)) {
            kLogger.debug() << "Cached" << download.location;
            emit songCached(download.location);
        } else {
            kLogger.warning() << "Could not rename" << download.pFile->fileName();
            download.pFile->remove();
        }
    }
    delete download.pFile;

    emit queueChanged(queuedCount());
    startNext();
}
