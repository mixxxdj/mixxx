#pragma once
// subsonicclient.h
//
// Minimal client for the Subsonic / OpenSubsonic REST API
// (https://opensubsonic.netlify.app/docs/), e.g. Navidrome, Gonic,
// Airsonic-Advanced or DroppedNeedle.
//
// Authentication, in this order of preference:
//   - OpenSubsonic API key (extension "apiKeyAuthentication"): apiKey=...
//   - Username + password as salted token: u=..&t=md5(password+salt)&s=salt
//
// The server URL, the user name and the auth mode are stored in mixxx.cfg
// ([Subsonic] group). The password or API key is stored in the system keychain
// via QtKeychain; without QtKeychain it is kept in memory only.

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QUrlQuery>
#include <functional>

#include "preferences/usersettings.h"

class QNetworkAccessManager;

class SubsonicClient : public QObject {
    Q_OBJECT
  public:
    /// response is the content of "subsonic-response" on success.
    /// error is empty on success.
    using Callback = std::function<void(const QJsonObject& response, const QString& error)>;

    enum class State {
        NotConfigured,
        Connecting,
        Connected,
        Error,
    };
    Q_ENUM(State)

    SubsonicClient(UserSettingsPointer pConfig, QObject* parent = nullptr);

    State state() const {
        return m_state;
    }
    QString lastError() const {
        return m_lastError;
    }
    /// e.g. "DroppedNeedle 3.3.0 (OpenSubsonic)"
    QString serverDescription() const {
        return m_serverDescription;
    }

    QString serverUrl() const;
    QString username() const;
    bool usesApiKey() const;
    bool isConfigured() const;

    /// An empty secret keeps the stored one.
    void setCredentials(const QString& serverUrl,
            const QString& username,
            const QString& secret,
            bool useApiKey);

    /// Loads the secret from the keychain. Cheap after the first call.
    void restoreCredentials();

    /// Pings the server and detects OpenSubsonic extensions.
    void connectToServer();

    /// Calls /rest/<method>. The callback is not invoked if context is
    /// destroyed before the reply arrives.
    void call(const QString& method,
            const QUrlQuery& params,
            QObject* context,
            Callback callback);

    /// Original file of a song, as stored on the server.
    QUrl streamUrl(const QString& songId) const;
    /// Cover image, scaled by the server to at most `size` pixels.
    QUrl coverArtUrl(const QString& coverArtId, int size) const;

    QNetworkAccessManager* network() const {
        return m_pNetwork;
    }

  signals:
    void stateChanged(SubsonicClient::State state);

  private:
    QUrl buildUrl(const QString& method, const QUrlQuery& params) const;
    void setState(State state, const QString& error = QString());

    UserSettingsPointer m_pConfig;
    QNetworkAccessManager* m_pNetwork;
    State m_state;
    QString m_lastError;
    QString m_serverDescription;
    bool m_credentialsRestored;
    QString m_secret;
};
