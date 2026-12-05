#include "network/rest/restapiserver.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QIODevice>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QUrl>
#include <QJsonValue>
#include <QtGlobal>

#include "control/controlobject.h"
#include "preferences/configobject.h"
#include "mixer/basetrackplayer.h"
#include "mixer/deck.h"
#include "mixer/playerinfo.h"
#include "mixer/playermanager.h"
#include "moc_restapiserver.cpp"
#include "track/track.h"
#include "track/trackid.h"
#include "util/logger.h"

namespace {

const muxxx::Logger kLogger("RestApiServer");

constexpr const char* kRestApiGroup = "[REST API]";
constexpr const char* kEnabledKey = "Enabled";
constexpr const char* kHostKey = "Host";
constexpr const char* kPortKey = "Port";
constexpr const char* kAutoStartKey = "AutoStart";

constexpr bool kDefaultEnabled = false;
constexpr bool kDefaultAutoStart = false;
constexpr int kDefaultPort = 8080;
const QString kDefaultHost = QStringLiteral("127.0.0.1");

const QString kIndexResourcePath = QStringLiteral(":/rest/index.html");
const QString kShowoffResourcePath = QStringLiteral(":/rest/showoff.html");

QString configString(const UserSettingsPointer& pConfig, const char* key, const QString& dflt) {
    if (!pConfig) {
        return dflt;
    }
    return pConfig->getValue<QString>(ConfigKey(kRestApiGroup, key), dflt);
}

template<typename T>
T configValue(const UserSettingsPointer& pConfig, const char* key, const T& dflt) {
    if (!pConfig) {
        return dflt;
    }
    return pConfig->getValue<T>(ConfigKey(kRestApiGroup, key), dflt);
}

QString controlGroupForDeck(int deckNumber) {
    // PlayerManager uses 0-indexed decks internally.
    return PlayerManager::groupForDeck(deckNumber - 1);
}

double readControl(const QString& group, const QString& key, double dflt = 0.0) {
    ControlObject* pControl = ControlObject::getControl(ConfigKey(group, key));
    if (!pControl) {
        return dflt;
    }
    return pControl->get();
}

QString deckName(int deckNumber) {
    return QStringLiteral("Deck %1").arg(deckNumber);
}

QJsonValue jsonBool(bool value) {
    return QJsonValue(value);
}

QJsonValue jsonNumber(double value) {
    return QJsonValue(value);
}

QJsonValue jsonInt(int value) {
    return QJsonValue(value);
}

} // namespace

namespace muxxx {
namespace network {
namespace rest {

RestApiServer::RestApiServer(UserSettingsPointer pConfig,
        PlayerManager* pPlayerManager,
        QObject* parent)
        : QObject(parent),
          m_pConfig(std::move(pConfig)),
          m_pPlayerManager(pPlayerManager),
          m_server(this),
          m_settings(settingsFromConfig(m_pConfig)),
          m_running(false) {
    connect(&m_server,
            &QTcpServer::newConnection,
            this,
            &RestApiServer::onNewConnection);
}

RestApiServer::~RestApiServer() {
    stop();
    closeListener();
}

RestApiSettings RestApiServer::settingsFromConfig(const UserSettingsPointer& pConfig) {
    RestApiSettings settings;
    settings.enabled = configValue<bool>(pConfig, kEnabledKey, kDefaultEnabled);
    settings.host = configString(pConfig, kHostKey, kDefaultHost).trimmed();
    settings.port = configValue<int>(pConfig, kPortKey, kDefaultPort);
    settings.autoStart = configValue<bool>(pConfig, kAutoStartKey, kDefaultAutoStart);
    return settings;
}

void RestApiServer::saveSettingsToConfig(
        const UserSettingsPointer& pConfig, const RestApiSettings& settings) {
    if (!pConfig) {
        return;
    }
    pConfig->setValue(ConfigKey(kRestApiGroup, kEnabledKey), settings.enabled);
    pConfig->setValue(ConfigKey(kRestApiGroup, kHostKey), settings.host.trimmed());
    pConfig->setValue(ConfigKey(kRestApiGroup, kPortKey), settings.port);
    pConfig->setValue(ConfigKey(kRestApiGroup, kAutoStartKey), settings.autoStart);
}

bool RestApiServer::validateHost(const QString& host, QHostAddress* pAddress, QString* pError) {
    const QString trimmed = host.trimmed();
    if (trimmed.isEmpty()) {
        if (pError) {
            *pError = tr("Host address must not be empty.");
        }
        return false;
    }

    if (trimmed.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0) {
        if (pAddress) {
            *pAddress = QHostAddress(QHostAddress::LocalHost);
        }
        return true;
    }

    QHostAddress address;
    if (!address.setAddress(trimmed)) {
        if (pError) {
            *pError = tr("Unsupported host address '%1'. Only IP addresses and localhost are supported.")
                              .arg(trimmed);
        }
        return false;
    }

    if (pAddress) {
        *pAddress = address;
    }
    return true;
}

bool RestApiServer::validatePort(int port, QString* pError) {
    if (port < 1 || port > 65535) {
        if (pError) {
            *pError = tr("Port must be between 1 and 65535.");
        }
        return false;
    }
    return true;
}

void RestApiServer::applySettings() {
    applySettings(settingsFromConfig(m_pConfig));
}

void RestApiServer::applySettings(const RestApiSettings& settings) {
    const RestApiSettings old = m_settings;
    m_settings = settings;

    if (!m_settings.enabled) {
        m_running = false;
        closeListener();
        m_errorString.clear();
        emit statusChanged();
        return;
    }

    // Enabled means the port should be reserved. We stop serving requests unless running.
    if (!m_running) {
        ensureListening();
        emit statusChanged();
        return;
    }

    const bool needsRestart = old.host != m_settings.host || old.port != m_settings.port;
    if (needsRestart || !isListening()) {
        closeListener();
        if (!ensureListening()) {
            m_running = false;
        }
    }
    emit statusChanged();
}

bool RestApiServer::ensureListening() {
    if (isListening()) {
        return true;
    }

    QHostAddress address;
    QString error;
    if (!validateHost(m_settings.host, &address, &error) || !validatePort(m_settings.port, &error)) {
        m_errorString = error;
        kLogger.warning() << "REST API configuration invalid:" << m_errorString;
        return false;
    }

    if (!m_server.listen(address, static_cast<quint16>(m_settings.port))) {
        m_errorString = tr("Could not bind %1:%2: %3")
                                .arg(m_settings.host.trimmed())
                                .arg(m_settings.port)
                                .arg(m_server.errorString());
        kLogger.warning() << m_errorString;
        return false;
    }

    m_errorString.clear();
    kLogger.info() << "REST API listening on" << m_server.serverAddress().toString() << m_server.serverPort();
    return true;
}

void RestApiServer::closeListener() {
    if (m_server.isListening()) {
        kLogger.info() << "REST API closing listener";
        m_server.close();
    }
}

bool RestApiServer::start() {
    m_errorString.clear();
    if (!m_settings.enabled) {
        m_errorString = tr("REST API is disabled.");
        m_running = false;
        closeListener();
        emit statusChanged();
        return false;
    }

    if (!ensureListening()) {
        m_running = false;
        emit statusChanged();
        return false;
    }

    m_running = true;
    emit statusChanged();
    return true;
}

void RestApiServer::stop() {
    if (!m_running) {
        return;
    }
    m_running = false;
    emit statusChanged();
}

bool RestApiServer::isListening() const {
    return m_server.isListening();
}

QString RestApiServer::statusText() const {
    if (!m_settings.enabled) {
        return tr("Disabled");
    }
    if (!isListening()) {
        if (!m_errorString.isEmpty()) {
            return tr("Error: %1").arg(m_errorString);
        }
        return tr("Not listening");
    }
    if (m_running) {
        return tr("Running on %1:%2")
                .arg(m_settings.host.trimmed())
                .arg(m_server.serverPort());
    }
    if (!m_errorString.isEmpty()) {
        return tr("Port reserved, not serving (%1:%2): %3")
                .arg(m_settings.host.trimmed())
                .arg(m_server.serverPort())
                .arg(m_errorString);
    }
    return tr("Port reserved on %1:%2 (server stopped)")
            .arg(m_settings.host.trimmed())
            .arg(m_server.serverPort());
}

void RestApiServer::onNewConnection() {
    while (m_server.hasPendingConnections()) {
        QTcpSocket* socket = m_server.nextPendingConnection();
        if (!socket) {
            continue;
        }
        socket->setParent(this);
        socket->setProperty("requestBuffer", QByteArray());
        connect(socket, &QTcpSocket::readyRead, this, &RestApiServer::onReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &RestApiServer::onDisconnected);
    }
}

void RestApiServer::onReadyRead() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) {
        return;
    }

    QByteArray buffer = socket->property("requestBuffer").toByteArray();
    buffer.append(socket->readAll());
    constexpr int kMaxRequestSize = 16 * 1024;
    if (buffer.size() > kMaxRequestSize) {
        sendJson(socket, 413, QJsonObject{{QStringLiteral("error"), QStringLiteral("Request too large")}});
        socket->disconnectFromHost();
        return;
    }
    socket->setProperty("requestBuffer", buffer);

    if (!buffer.contains("\r\n\r\n")) {
        return;
    }

    handleSocket(socket);
}

void RestApiServer::onDisconnected() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (socket) {
        socket->deleteLater();
    }
}

bool RestApiServer::parseRequest(const QByteArray& data, HttpRequest* pRequest) {
    const int headerEnd = data.indexOf("\r\n");
    if (headerEnd < 0) {
        return false;
    }
    const QString requestLine = QString::fromLatin1(data.left(headerEnd));
    const QStringList parts = requestLine.split(' ');
    if (parts.size() < 3) {
        return false;
    }
    pRequest->method = parts.at(0).trimmed().toUpper();
    const QUrl url(parts.at(1));
    pRequest->path = url.path().isEmpty() ? QStringLiteral("/") : url.path();
    return true;
}

QString RestApiServer::statusReason(int statusCode) {
    switch (statusCode) {
    case 200:
        return QStringLiteral("OK");
    case 400:
        return QStringLiteral("Bad Request");
    case 404:
        return QStringLiteral("Not Found");
    case 405:
        return QStringLiteral("Method Not Allowed");
    case 413:
        return QStringLiteral("Payload Too Large");
    case 500:
        return QStringLiteral("Internal Server Error");
    case 503:
        return QStringLiteral("Service Unavailable");
    default:
        return QStringLiteral("OK");
    }
}

void RestApiServer::sendResponse(QTcpSocket* socket,
        int statusCode,
        const QByteArray& reason,
        const QByteArray& contentType,
        const QByteArray& body) {
    if (!socket) {
        return;
    }
    QByteArray response;
    response.append("HTTP/1.1 ");
    response.append(QByteArray::number(statusCode));
    response.append(' ');
    response.append(reason);
    response.append("\r\n");
    response.append("Content-Type: ");
    response.append(contentType);
    response.append("\r\n");
    response.append("Content-Length: ");
    response.append(QByteArray::number(body.size()));
    response.append("\r\n");
    response.append("Cache-Control: no-store\r\n");
    response.append("Access-Control-Allow-Origin: *\r\n");
    response.append("Connection: close\r\n");
    response.append("\r\n");
    response.append(body);
    socket->write(response);
    socket->disconnectFromHost();
}

void RestApiServer::sendJson(QTcpSocket* socket, int statusCode, const QJsonObject& body) {
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    sendResponse(socket,
            statusCode,
            statusReason(statusCode).toLatin1(),
            "application/json; charset=utf-8",
            payload);
}

void RestApiServer::sendHtml(QTcpSocket* socket, int statusCode, const QByteArray& body) {
    sendResponse(socket,
            statusCode,
            statusReason(statusCode).toLatin1(),
            "text/html; charset=utf-8",
            body);
}

void RestApiServer::sendNotFound(QTcpSocket* socket, const QString& path) {
    sendJson(socket,
            404,
            QJsonObject{
                    {QStringLiteral("error"), QStringLiteral("Not found")},
                    {QStringLiteral("path"), path},
            });
}

void RestApiServer::sendMethodNotAllowed(QTcpSocket* socket) {
    sendJson(socket,
            405,
            QJsonObject{{QStringLiteral("error"), QStringLiteral("Method not allowed")}} );
}

QJsonValue RestApiServer::jsonStringOrNull(const QString& value) {
    if (value.isNull() || value.isEmpty()) {
        return QJsonValue(QJsonValue::Null);
    }
    return QJsonValue(value);
}

QJsonObject RestApiServer::trackPayload(const TrackPointer& pTrack, bool includeCollections) const {
    QJsonObject track;
    if (!pTrack) {
        return track;
    }

    track.insert(QStringLiteral("id"), jsonInt(pTrack->getId().toVariant().toInt()));
    track.insert(QStringLiteral("title"), pTrack->getTitle());
    track.insert(QStringLiteral("artist"), pTrack->getArtist());
    track.insert(QStringLiteral("album"), pTrack->getAlbum());
    track.insert(QStringLiteral("duration"), jsonNumber(pTrack->getDuration()));
    track.insert(QStringLiteral("duration_text"), pTrack->getDurationText(muxxx::Duration::Precision::SECONDS));
    track.insert(QStringLiteral("bpm"), jsonNumber(pTrack->getBpm()));
    track.insert(QStringLiteral("key"), pTrack->getKeyText());
    track.insert(QStringLiteral("comment"), pTrack->getComment());
    track.insert(QStringLiteral("genre"), pTrack->getGenre());
    track.insert(QStringLiteral("composer"), pTrack->getComposer());
    track.insert(QStringLiteral("year"), pTrack->getYear());
    track.insert(QStringLiteral("track_number"), pTrack->getTrackNumber());
    track.insert(QStringLiteral("times_played"), pTrack->getTimesPlayed());
    track.insert(QStringLiteral("rating"), pTrack->getRating());

    const auto fileInfo = pTrack->getFileInfo();
    track.insert(QStringLiteral("file_path"), fileInfo.location());
    track.insert(QStringLiteral("file_name"), fileInfo.fileName());
    track.insert(QStringLiteral("file_extension"), fileInfo.suffix());
    track.insert(QStringLiteral("file_exists"), jsonBool(fileInfo.exists()));
    track.insert(QStringLiteral("file_size_bytes"), static_cast<qint64>(fileInfo.sizeInBytes()));

    track.insert(QStringLiteral("sample_rate"), jsonInt(static_cast<int>(pTrack->getSampleRate())));
    track.insert(QStringLiteral("bitrate"), jsonInt(pTrack->getBitrate()));
    track.insert(QStringLiteral("bitrate_text"), pTrack->getBitrateText());
    track.insert(QStringLiteral("channels"), jsonInt(static_cast<int>(pTrack->getChannels())));

    const auto coverInfo = pTrack->getCoverInfo();
    QString coverLocation;
    if (coverInfo.hasImage()) {
        coverLocation = coverInfo.coverLocation;
    }
    track.insert(QStringLiteral("cover_art"), jsonStringOrNull(coverLocation));

    track.insert(QStringLiteral("type"), pTrack->getType());

    // Source / provider information is not fully exposed in a generic way here.
    // We provide stable fields from the schema direction.
    track.insert(QStringLiteral("provided_by_remote"), jsonBool(false));
    track.insert(QStringLiteral("remote_provider"), QJsonValue(QJsonValue::Null));

    if (includeCollections) {
        QJsonObject collections;
        collections.insert(QStringLiteral("member_in_playlists"), QJsonArray());
        collections.insert(QStringLiteral("member_in_crates"), QJsonArray());
        track.insert(QStringLiteral("collections"), collections);
        track.insert(QStringLiteral("in-file_comment"), pTrack->getComment());
    }

    return track;
}

QJsonObject RestApiServer::deckPayload(int deckNumber) const {
    QJsonObject deck;
    deck.insert(QStringLiteral("id"), jsonInt(deckNumber));
    deck.insert(QStringLiteral("name"), deckName(deckNumber));

    if (!m_pPlayerManager) {
        deck.insert(QStringLiteral("active"), jsonBool(false));
        deck.insert(QStringLiteral("error"), QStringLiteral("Player manager unavailable"));
        return deck;
    }

    BaseTrackPlayer* pPlayer = m_pPlayerManager->getDeckBase(deckNumber - 1);
    TrackPointer pTrack;
    QString group;
    if (pPlayer) {
        pTrack = pPlayer->getLoadedTrack();
        group = pPlayer->getGroup();
    } else {
        group = controlGroupForDeck(deckNumber);
    }

    const bool playing = readControl(group, QStringLiteral("play"), 0.0) > 0.0;
    const double rateRatio = readControl(group, QStringLiteral("rate_ratio"), 1.0);
    const double volume = readControl(group, QStringLiteral("volume"), 0.0);
    const double playposition = readControl(group, QStringLiteral("playposition"), 0.0);
    const double duration = pTrack ? pTrack->getDuration() : 0.0;
    const double positionSeconds = duration * playposition;

    QJsonObject currentTrack = trackPayload(pTrack, false);
    if (!pTrack) {
        currentTrack.insert(QStringLiteral("id"), QJsonValue(QJsonValue::Null));
        currentTrack.insert(QStringLiteral("title"), QJsonValue(QJsonValue::Null));
        currentTrack.insert(QStringLiteral("artist"), QJsonValue(QJsonValue::Null));
    }
    currentTrack.insert(QStringLiteral("state"), playing ? QStringLiteral("playing") : QStringLiteral("stopped"));
    currentTrack.insert(QStringLiteral("position"), jsonNumber(positionSeconds));
    currentTrack.insert(QStringLiteral("playposition"), jsonNumber(playposition));

    QJsonObject properties;
    properties.insert(QStringLiteral("volume"), jsonNumber(volume));
    properties.insert(QStringLiteral("rate_ratio"), jsonNumber(rateRatio));
    properties.insert(QStringLiteral("bpm"), jsonNumber(pTrack ? pTrack->getBpm() * rateRatio : 0.0));
    properties.insert(QStringLiteral("current_track"), currentTrack);

    QJsonObject options;
    options.insert(QStringLiteral("repeat"), jsonBool(readControl(group, QStringLiteral("repeat"), 0.0) > 0.0));
    options.insert(QStringLiteral("keylock"), jsonBool(readControl(group, QStringLiteral("keylock"), 0.0) > 0.0));
    options.insert(QStringLiteral("slip_enabled"), jsonBool(readControl(group, QStringLiteral("slip_enabled"), 0.0) > 0.0));
    options.insert(QStringLiteral("quantize"), jsonBool(readControl(group, QStringLiteral("quantize"), 0.0) > 0.0));
    properties.insert(QStringLiteral("options"), options);

    // Effects are exposed as a placeholder structure for now; full effect-chain mapping
    // can be added once the REST schema stabilizes.
    QJsonObject effects;
    effects.insert(QStringLiteral("available"), jsonBool(false));
    effects.insert(QStringLiteral("note"), QStringLiteral("Detailed effect state is not exposed yet."));
    properties.insert(QStringLiteral("effects"), effects);

    deck.insert(QStringLiteral("active"), jsonBool(pTrack != nullptr));
    deck.insert(QStringLiteral("group"), group);
    deck.insert(QStringLiteral("playing"), jsonBool(playing));
    deck.insert(QStringLiteral("properties"), properties);

    return deck;
}

QJsonObject RestApiServer::decksPayload() const {
    QJsonArray decks;
    int deckCount = 0;
    if (m_pPlayerManager) {
        deckCount = m_pPlayerManager->numberOfDecks();
    }

    for (int i = 1; i <= deckCount; ++i) {
        decks.append(deckPayload(i));
    }

    QJsonObject crossfader;
    crossfader.insert(QStringLiteral("position"), jsonNumber(readControl(QStringLiteral("[Master]"), QStringLiteral("crossfader"), 0.0)));
    crossfader.insert(QStringLiteral("enabled"), jsonBool(readControl(QStringLiteral("[Master]"), QStringLiteral("crossfader_enabled"), 1.0) > 0.0));

    QJsonObject payload;
    payload.insert(QStringLiteral("decks"), decks);
    payload.insert(QStringLiteral("deck_count"), jsonInt(deckCount));
    payload.insert(QStringLiteral("crossfader"), crossfader);
    return payload;
}

QJsonObject RestApiServer::statusPayload() const {
    QJsonObject payload;
    payload.insert(QStringLiteral("status"), QStringLiteral("ok"));
    payload.insert(QStringLiteral("application"), QCoreApplication::applicationName());
    payload.insert(QStringLiteral("application_version"), QCoreApplication::applicationVersion());
    payload.insert(QStringLiteral("api"), QStringLiteral("rest"));
    payload.insert(QStringLiteral("enabled"), jsonBool(m_settings.enabled));
    payload.insert(QStringLiteral("running"), jsonBool(m_running));
    payload.insert(QStringLiteral("listening"), jsonBool(isListening()));
    payload.insert(QStringLiteral("host"), m_settings.host.trimmed());
    payload.insert(QStringLiteral("port"), jsonInt(isListening() ? m_server.serverPort() : m_settings.port));
    payload.insert(QStringLiteral("timestamp"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    if (!m_errorString.isEmpty()) {
        payload.insert(QStringLiteral("error"), m_errorString);
    }
    return payload;
}

QJsonObject RestApiServer::songPayload(int songId) const {
    QJsonObject payload;
    if (songId <= 0) {
        payload.insert(QStringLiteral("error"), QStringLiteral("Invalid song id"));
        return payload;
    }

    const TrackId trackId = TrackId(QVariant(songId));
    TrackPointer pTrack;

    // Resolve by currently loaded decks first (safe, no DB dependency).
    if (m_pPlayerManager) {
        const int deckCount = m_pPlayerManager->numberOfDecks();
        for (int i = 0; i < deckCount; ++i) {
            BaseTrackPlayer* pDeck = m_pPlayerManager->getDeckBase(i);
            if (!pDeck) {
                continue;
            }
            TrackPointer pLoaded = pDeck->getLoadedTrack();
            if (pLoaded && (pLoaded->getId() == trackId)) {
                pTrack = pLoaded;
                break;
            }
        }
    }

    if (!pTrack) {
        const auto loaded = PlayerInfo::instance().getLoadedTracks();
        for (auto it = loaded.constBegin(); it != loaded.constEnd(); ++it) {
            if (it.value() && it.value()->getId() == trackId) {
                pTrack = it.value();
                break;
            }
        }
    }

    if (!pTrack) {
        payload.insert(QStringLiteral("error"), QStringLiteral("Song not found"));
        payload.insert(QStringLiteral("id"), jsonInt(songId));
        payload.insert(QStringLiteral("hint"), QStringLiteral("Currently only loaded tracks can be resolved by id."));
        return payload;
    }

    payload = trackPayload(pTrack, true);
    // Add runtime position/state when this track is currently loaded.
    bool playing = false;
    double positionSeconds = 0.0;
    bool foundOnDeck = false;
    if (m_pPlayerManager) {
        const int deckCount = m_pPlayerManager->numberOfDecks();
        for (int i = 0; i < deckCount; ++i) {
            BaseTrackPlayer* pDeck = m_pPlayerManager->getDeckBase(i);
            if (!pDeck) {
                continue;
            }
            TrackPointer pLoaded = pDeck->getLoadedTrack();
            if (pLoaded && (pLoaded->getId() == trackId)) {
                const QString group = pDeck->getGroup();
                playing = readControl(group, QStringLiteral("play"), 0.0) > 0.0;
                positionSeconds = pTrack->getDuration() * readControl(group, QStringLiteral("playposition"), 0.0);
                payload.insert(QStringLiteral("deck"), deckName(i + 1));
                payload.insert(QStringLiteral("group"), group);
                foundOnDeck = true;
                break;
            }
        }
    }
    payload.insert(QStringLiteral("state"), playing ? QStringLiteral("playing") : (foundOnDeck ? QStringLiteral("loaded") : QStringLiteral("stopped")));
    payload.insert(QStringLiteral("position"), jsonNumber(positionSeconds));
    return payload;
}

void RestApiServer::handleSocket(QTcpSocket* socket) {
    const QByteArray buffer = socket->property("requestBuffer").toByteArray();
    HttpRequest request;
    if (!parseRequest(buffer, &request)) {
        sendJson(socket, 400, QJsonObject{{QStringLiteral("error"), QStringLiteral("Bad request")}});
        return;
    }

    if (request.method != QStringLiteral("GET")) {
        sendMethodNotAllowed(socket);
        return;
    }

    if (!m_running) {
        sendJson(socket,
                503,
                QJsonObject{
                        {QStringLiteral("error"), QStringLiteral("REST API server is not running")},
                        {QStringLiteral("enabled"), jsonBool(m_settings.enabled)},
                        {QStringLiteral("listening"), jsonBool(isListening())},
                });
        return;
    }

    if (request.path == QStringLiteral("/") || request.path == QStringLiteral("/index.html")) {
        QFile file(kIndexResourcePath);
        if (file.open(QIODevice::ReadOnly)) {
            sendHtml(socket, 200, file.readAll());
        } else {
            // Fallback to a minimal response if the resource is missing.
            const QByteArray html = "<!doctype html><html><head><meta charset=\"utf-8\"><title>Muxxx REST API</title></head><body><h1>Muxxx REST API</h1><p>Index resource missing.</p></body></html>";
            sendHtml(socket, 200, html);
        }
        return;
    }

    if (request.path == QStringLiteral("/showoff") || request.path == QStringLiteral("/showoff.html")) {
        QFile file(kShowoffResourcePath);
        if (file.open(QIODevice::ReadOnly)) {
            sendHtml(socket, 200, file.readAll());
        } else {
            const QByteArray html = "<!doctype html><html><head><meta charset=\"utf-8\"><title>Muxxx Showoff Display</title></head><body><h1>Muxxx Showoff Display</h1><p>Showoff resource missing.</p></body></html>";
            sendHtml(socket, 200, html);
        }
        return;
    }

    if (request.path == QStringLiteral("/api/status")) {
        sendJson(socket, 200, statusPayload());
        return;
    }

    if (request.path == QStringLiteral("/api/decks")) {
        sendJson(socket, 200, decksPayload());
        return;
    }

    const QString deckPrefix = QStringLiteral("/api/deck/");
    if (request.path.startsWith(deckPrefix)) {
        bool ok = false;
        const int deckNumber = request.path.mid(deckPrefix.size()).toInt(&ok);
        const int deckCount = m_pPlayerManager ? m_pPlayerManager->numberOfDecks() : 0;
        if (!ok || deckNumber < 1 || (deckCount > 0 && deckNumber > deckCount)) {
            sendJson(socket,
                    404,
                    QJsonObject{
                            {QStringLiteral("error"), QStringLiteral("Deck not found")},
                            {QStringLiteral("deck"), deckNumber},
                    });
            return;
        }
        sendJson(socket, 200, deckPayload(deckNumber));
        return;
    }

    const QString songPrefix = QStringLiteral("/api/song/");
    if (request.path.startsWith(songPrefix)) {
        bool ok = false;
        const int songId = request.path.mid(songPrefix.size()).toInt(&ok);
        QJsonObject payload = songPayload(ok ? songId : -1);
        const int status = payload.contains(QStringLiteral("error")) ? 404 : 200;
        sendJson(socket, status, payload);
        return;
    }

    sendNotFound(socket, request.path);
}

} // namespace rest
} // namespace network
} // namespace muxxx
