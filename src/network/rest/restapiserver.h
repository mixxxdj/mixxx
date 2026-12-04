#pragma once

#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QTcpServer>

#include "preferences/usersettings.h"
#include "track/track_decl.h"

class QTcpSocket;

class PlayerManager;

namespace muxxx {
namespace network {
namespace rest {

struct RestApiSettings {
    bool enabled = false;
    QString host = QStringLiteral("127.0.0.1");
    int port = 8080;
    bool autoStart = false;
};

class RestApiServer : public QObject {
    Q_OBJECT
  public:
    RestApiServer(UserSettingsPointer pConfig,
            PlayerManager* pPlayerManager,
            QObject* parent = nullptr);
    ~RestApiServer() override;

    void applySettings();
    void applySettings(const RestApiSettings& settings);

    bool start();
    void stop();

    bool isEnabled() const {
        return m_settings.enabled;
    }
    bool isListening() const;
    bool isRunning() const {
        return m_running;
    }
    QString host() const {
        return m_settings.host;
    }
    int port() const {
        return m_settings.port;
    }
    QString errorString() const {
        return m_errorString;
    }
    QString statusText() const;

    static RestApiSettings settingsFromConfig(const UserSettingsPointer& pConfig);
    static void saveSettingsToConfig(
            const UserSettingsPointer& pConfig, const RestApiSettings& settings);
    static bool validateHost(const QString& host, QHostAddress* pAddress, QString* pError);
    static bool validatePort(int port, QString* pError);

  signals:
    void statusChanged();

  private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();

  private:
    struct HttpRequest {
        QString method;
        QString path;
    };

    bool ensureListening();
    void closeListener();
    void handleSocket(QTcpSocket* socket);
    void sendResponse(QTcpSocket* socket,
            int statusCode,
            const QByteArray& reason,
            const QByteArray& contentType,
            const QByteArray& body);
    void sendJson(QTcpSocket* socket, int statusCode, const QJsonObject& body);
    void sendHtml(QTcpSocket* socket, int statusCode, const QByteArray& body);
    void sendNotFound(QTcpSocket* socket, const QString& path);
    void sendMethodNotAllowed(QTcpSocket* socket);

    QJsonObject statusPayload() const;
    QJsonObject decksPayload() const;
    QJsonObject deckPayload(int deckNumber) const;
    QJsonObject trackPayload(const TrackPointer& pTrack,
            bool includeCollections = false) const;
    QJsonObject songPayload(int songId) const;

    static bool parseRequest(const QByteArray& data, HttpRequest* pRequest);
    static QString statusReason(int statusCode);
    static QJsonValue jsonStringOrNull(const QString& value);

    UserSettingsPointer m_pConfig;
    PlayerManager* m_pPlayerManager;
    QTcpServer m_server;
    RestApiSettings m_settings;
    bool m_running;
    QString m_errorString;
};

} // namespace rest
} // namespace network
} // namespace muxxx
