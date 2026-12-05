#include "library/subsonic/subsonicclient.h"

#include <QCryptographicHash>
#include <QEventLoop>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <chrono>

#ifdef __QTKEYCHAIN__
#include <qt6keychain/keychain.h>
#endif

#include "moc_subsonicclient.cpp"
#include "util/logger.h"

namespace {

const mixxx::Logger kLogger("SubsonicClient");

const QString kConfigGroup = QStringLiteral("[Subsonic]");
const ConfigKey kServerUrlKey(kConfigGroup, QStringLiteral("ServerUrl"));
const ConfigKey kUsernameKey(kConfigGroup, QStringLiteral("Username"));
const ConfigKey kUseApiKeyKey(kConfigGroup, QStringLiteral("UseApiKey"));

const QString kKeychainService = QStringLiteral("Mixxx Subsonic");

const QString kApiVersion = QStringLiteral("1.16.1");
const QString kClientName = QStringLiteral("Mixxx");

constexpr std::chrono::seconds kRequestTimeout(30);

// Subsonic error code: "Token authentication not supported for LDAP users."
constexpr int kErrorTokenAuthNotSupported = 41;

QString normalizeServerUrl(QString url) {
    url = url.trimmed();
    while (url.endsWith(QChar('/'))) {
        url.chop(1);
    }
    if (url.endsWith(QStringLiteral("/rest"))) {
        url.chop(5);
    }
    if (!url.isEmpty() && !url.contains(QStringLiteral("://"))) {
        url.prepend(QStringLiteral("https://"));
    }
    return url;
}

#ifdef __QTKEYCHAIN__
QString keychainKey(const QString& serverUrl, const QString& username) {
    return username + QChar('@') + serverUrl;
}

QString keychainRead(const QString& key) {
    QKeychain::ReadPasswordJob job(kKeychainService);
    job.setAutoDelete(false);
    job.setKey(key);
    QEventLoop loop;
    QObject::connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
    if (job.error() == QKeychain::NoError) {
        return job.textData();
    }
    if (job.error() != QKeychain::EntryNotFound) {
        kLogger.warning() << "Keychain read failed:" << job.errorString();
    }
    return QString();
}

void keychainWrite(const QString& key, const QString& value) {
    auto* pJob = new QKeychain::WritePasswordJob(kKeychainService);
    pJob->setAutoDelete(true);
    pJob->setKey(key);
    pJob->setTextData(value);
    QObject::connect(pJob, &QKeychain::Job::finished, [](QKeychain::Job* pFinished) {
        if (pFinished->error() != QKeychain::NoError) {
            kLogger.warning() << "Keychain write failed:" << pFinished->errorString();
        }
    });
    pJob->start();
}
#endif

} // anonymous namespace

SubsonicClient::SubsonicClient(UserSettingsPointer pConfig, QObject* parent)
        : QObject(parent),
          m_pConfig(pConfig),
          m_pNetwork(new QNetworkAccessManager(this)),
          m_state(State::NotConfigured),
          m_credentialsRestored(false) {
    m_pNetwork->setTransferTimeout(kRequestTimeout);
}

QString SubsonicClient::serverUrl() const {
    return m_pConfig->getValueString(kServerUrlKey);
}

QString SubsonicClient::username() const {
    return m_pConfig->getValueString(kUsernameKey);
}

bool SubsonicClient::usesApiKey() const {
    return m_pConfig->getValue(kUseApiKeyKey, false);
}

bool SubsonicClient::isConfigured() const {
    return !serverUrl().isEmpty() && !m_secret.isEmpty() &&
            (usesApiKey() || !username().isEmpty());
}

void SubsonicClient::setCredentials(const QString& serverUrl,
        const QString& username,
        const QString& secret,
        bool useApiKey) {
    const QString url = normalizeServerUrl(serverUrl);
    const QString user = username.trimmed();
    const bool accountChanged = url != this->serverUrl() || user != this->username() ||
            useApiKey != usesApiKey();
    m_pConfig->setValue(kServerUrlKey, url);
    m_pConfig->setValue(kUsernameKey, user);
    m_pConfig->setValue(kUseApiKeyKey, useApiKey);
    if (!secret.isEmpty()) {
        m_secret = secret;
    } else if (accountChanged) {
        // The stored secret belongs to another account
        m_secret.clear();
    }
#ifdef __QTKEYCHAIN__
    if (!m_secret.isEmpty()) {
        keychainWrite(keychainKey(url, user), m_secret);
    }
#endif
    m_credentialsRestored = true;
    setState(isConfigured() ? State::Connecting : State::NotConfigured);
}

void SubsonicClient::restoreCredentials() {
    if (m_credentialsRestored) {
        return;
    }
    m_credentialsRestored = true;
#ifdef __QTKEYCHAIN__
    if (!serverUrl().isEmpty()) {
        m_secret = keychainRead(keychainKey(serverUrl(), username()));
    }
#endif
}

void SubsonicClient::setState(State state, const QString& error) {
    m_lastError = error;
    m_state = state;
    // Always notify: the error or server description may have changed
    emit stateChanged(state);
}

QUrl SubsonicClient::buildUrl(const QString& method, const QUrlQuery& params) const {
    QUrl url(serverUrl() + QStringLiteral("/rest/") + method);
    QUrlQuery query = params;
    query.addQueryItem(QStringLiteral("v"), kApiVersion);
    query.addQueryItem(QStringLiteral("c"), kClientName);
    query.addQueryItem(QStringLiteral("f"), QStringLiteral("json"));
    if (usesApiKey()) {
        query.addQueryItem(QStringLiteral("apiKey"), m_secret);
    } else {
        // Salted token: t = md5(password + salt)
        const QString salt = QString::number(QRandomGenerator::system()->generate64(), 36);
        const QByteArray token = QCryptographicHash::hash(
                (m_secret + salt).toUtf8(), QCryptographicHash::Md5)
                                         .toHex();
        query.addQueryItem(QStringLiteral("u"), username());
        query.addQueryItem(QStringLiteral("t"), QString::fromLatin1(token));
        query.addQueryItem(QStringLiteral("s"), salt);
    }
    // QUrlQuery leaves '+' unencoded, which servers decode as a space
    url.setQuery(query.toString(QUrl::FullyEncoded).replace(QChar('+'), QStringLiteral("%2B")),
            QUrl::StrictMode);
    return url;
}

QUrl SubsonicClient::streamUrl(const QString& songId) const {
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("id"), songId);
    // Original file without transcoding
    params.addQueryItem(QStringLiteral("format"), QStringLiteral("raw"));
    return buildUrl(QStringLiteral("stream"), params);
}

QUrl SubsonicClient::coverArtUrl(const QString& coverArtId, int size) const {
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("id"), coverArtId);
    params.addQueryItem(QStringLiteral("size"), QString::number(size));
    return buildUrl(QStringLiteral("getCoverArt"), params);
}

void SubsonicClient::call(const QString& method,
        const QUrlQuery& params,
        QObject* context,
        Callback callback) {
    if (!isConfigured()) {
        callback(QJsonObject(), tr("Server is not configured."));
        return;
    }
    QNetworkRequest request(buildUrl(method, params));
    request.setRawHeader("Accept", "application/json");
    QNetworkReply* pReply = m_pNetwork->get(request);
    QPointer<QObject> pContext(context);
    connect(pReply,
            &QNetworkReply::finished,
            this,
            [pReply, pContext, method, callback = std::move(callback)]() {
                pReply->deleteLater();
                if (!pContext) {
                    return;
                }
                const QByteArray body = pReply->readAll();
                const QJsonObject response = QJsonDocument::fromJson(body)
                                                     .object()
                                                     .value(QStringLiteral("subsonic-response"))
                                                     .toObject();
                if (response.isEmpty()) {
                    // Never log the URL: it contains the credentials
                    const QString error = pReply->error() != QNetworkReply::NoError
                            ? pReply->errorString()
                            : tr("Invalid response from server.");
                    kLogger.warning() << method << "failed:" << error;
                    callback(QJsonObject(), error);
                    return;
                }
                if (response.value(QStringLiteral("status")).toString() != QStringLiteral("ok")) {
                    const QJsonObject error = response.value(QStringLiteral("error")).toObject();
                    const QString message = tr("Error %1: %2")
                                                    .arg(error.value(QStringLiteral("code"))
                                                                    .toInt())
                                                    .arg(error.value(QStringLiteral("message"))
                                                                    .toString());
                    kLogger.warning() << method << "failed:" << message;
                    callback(response, message);
                    return;
                }
                callback(response, QString());
            });
}

void SubsonicClient::connectToServer() {
    restoreCredentials();
    if (!isConfigured()) {
        setState(State::NotConfigured);
        return;
    }
    setState(State::Connecting);
    call(QStringLiteral("ping"),
            QUrlQuery(),
            this,
            [this](const QJsonObject& response, const QString& error) {
                if (!error.isEmpty()) {
                    QString message = error;
                    const int code = response.value(QStringLiteral("error"))
                                             .toObject()
                                             .value(QStringLiteral("code"))
                                             .toInt();
                    if (code == kErrorTokenAuthNotSupported) {
                        message += QChar('\n') +
                                tr("This server does not support password "
                                   "tokens. Please use an API key.");
                    }
                    setState(State::Error, message);
                    return;
                }
                QString type = response.value(QStringLiteral("type")).toString();
                if (type.isEmpty()) {
                    type = tr("Subsonic server");
                }
                const QString version = response.value(QStringLiteral("serverVersion")).toString();
                m_serverDescription = version.isEmpty() ? type : type + QChar(' ') + version;
                if (response.value(QStringLiteral("openSubsonic")).toBool()) {
                    m_serverDescription += QStringLiteral(" (OpenSubsonic)");
                }
                kLogger.info() << "Connected to" << m_serverDescription;
                setState(State::Connected);
            });
}
