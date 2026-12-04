#include "preferences/dialog/dlgprefrestapi.h"

#include <QAbstractSocket>
#include <QDesktopServices>
#include <QHostAddress>
#include <QUrl>
#include <QtGlobal>

#include "moc_dlgprefrestapi.cpp"
#include "network/rest/restapiserver.h"

namespace {
const QString kDefaultHost = QStringLiteral("127.0.0.1");
constexpr int kDefaultPort = 8080;
constexpr bool kDefaultEnabled = false;
constexpr bool kDefaultAutoStart = false;
} // namespace

DlgPrefRestApi::DlgPrefRestApi(
        QWidget* pParent,
        UserSettingsPointer pConfig,
        std::shared_ptr<muxxx::network::rest::RestApiServer> pRestApiServer)
        : DlgPreferencePage(pParent),
          m_pConfig(pConfig),
          m_pRestApiServer(std::move(pRestApiServer)) {
    setupUi(this);

    spinBoxPort->setRange(1, 65535);
    lineEditHost->setPlaceholderText(tr("127.0.0.1 or ::1 (hostnames not supported yet)"));
    lineEditHost->setToolTip(tr(
            "Only direct IP addresses and localhost are supported. "
            "Hostnames are not supported yet."));

    connect(checkBoxEnabled,
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
            &QCheckBox::checkStateChanged,
#else
            &QCheckBox::stateChanged,
#endif
            this,
            &DlgPrefRestApi::slotEnabledChanged);

    connect(pushButtonStartStop,
            &QPushButton::clicked,
            this,
            &DlgPrefRestApi::slotStartStopClicked);

    connect(pushButtonOpenBrowser,
            &QPushButton::clicked,
            this,
            &DlgPrefRestApi::slotOpenInBrowserClicked);

    if (m_pRestApiServer) {
        connect(m_pRestApiServer.get(),
                &muxxx::network::rest::RestApiServer::statusChanged,
                this,
                &DlgPrefRestApi::refreshStatus);
    }

    setScrollSafeGuardForAllInputWidgets(this);
    slotUpdate();
}

void DlgPrefRestApi::slotUpdate() {
    const auto settings = muxxx::network::rest::RestApiServer::settingsFromConfig(m_pConfig);
    checkBoxEnabled->setChecked(settings.enabled);
    lineEditHost->setText(settings.host);
    spinBoxPort->setValue(settings.port);
    checkBoxAutoStart->setChecked(settings.autoStart);
    updateControlsEnabled();
    refreshStatus();
}

bool DlgPrefRestApi::applySettingsFromUi(bool startAfterApply) {
    muxxx::network::rest::RestApiSettings settings;
    settings.enabled = checkBoxEnabled->isChecked();
    settings.host = lineEditHost->text().trimmed();
    settings.port = spinBoxPort->value();
    settings.autoStart = checkBoxAutoStart->isChecked();

    QString error;
    QHostAddress address;
    if (!muxxx::network::rest::RestApiServer::validateHost(settings.host, &address, &error) ||
            !muxxx::network::rest::RestApiServer::validatePort(settings.port, &error)) {
        statusLabel->setText(tr("Status: Invalid settings - %1").arg(error));
        return false;
    }

    muxxx::network::rest::RestApiServer::saveSettingsToConfig(m_pConfig, settings);
    if (m_pRestApiServer) {
        m_pRestApiServer->applySettings(settings);
        if (startAfterApply && settings.enabled) {
            m_pRestApiServer->start();
        } else if (!settings.enabled) {
            m_pRestApiServer->stop();
        }
    }
    return true;
}

void DlgPrefRestApi::slotApply() {
    const bool wasRunning = m_pRestApiServer && m_pRestApiServer->isRunning();
    applySettingsFromUi(wasRunning);
    updateControlsEnabled();
    refreshStatus();
}

void DlgPrefRestApi::slotResetToDefaults() {
    checkBoxEnabled->setChecked(kDefaultEnabled);
    lineEditHost->setText(kDefaultHost);
    spinBoxPort->setValue(kDefaultPort);
    checkBoxAutoStart->setChecked(kDefaultAutoStart);
    if (m_pRestApiServer) {
        m_pRestApiServer->stop();
        muxxx::network::rest::RestApiSettings settings;
        settings.enabled = kDefaultEnabled;
        settings.host = kDefaultHost;
        settings.port = kDefaultPort;
        settings.autoStart = kDefaultAutoStart;
        muxxx::network::rest::RestApiServer::saveSettingsToConfig(m_pConfig, settings);
        m_pRestApiServer->applySettings(settings);
    }
    updateControlsEnabled();
    refreshStatus();
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void DlgPrefRestApi::slotEnabledChanged(Qt::CheckState state) {
    Q_UNUSED(state);
#else
void DlgPrefRestApi::slotEnabledChanged(int state) {
    Q_UNUSED(state);
#endif
    updateControlsEnabled();
    refreshStatus();
}

QUrl DlgPrefRestApi::apiBaseUrl() const {
    QString host = lineEditHost->text().trimmed();
    if (host.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0) {
        host = QStringLiteral("127.0.0.1");
    }

    QHostAddress address;
    QString error;
    if (!muxxx::network::rest::RestApiServer::validateHost(host, &address, &error)) {
        return {};
    }

    // 0.0.0.0 / :: are valid bind addresses but not useful as browser destinations.
    if (address == QHostAddress::AnyIPv4 || address == QHostAddress::AnyIPv6) {
        host = QStringLiteral("127.0.0.1");
        address = QHostAddress(QHostAddress::LocalHost);
    }

    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(address.toString());
    url.setPort(spinBoxPort->value());
    url.setPath(QStringLiteral("/"));
    return url;
}

void DlgPrefRestApi::slotOpenInBrowserClicked() {
    // Apply/save current settings so the opened URL matches the configured endpoint.
    const bool wasRunning = m_pRestApiServer && m_pRestApiServer->isRunning();
    if (!applySettingsFromUi(wasRunning)) {
        return;
    }

    const QUrl url = apiBaseUrl();
    if (!url.isValid()) {
        statusLabel->setText(tr("Status: Invalid settings - cannot build API URL"));
        return;
    }

    if (!QDesktopServices::openUrl(url)) {
        statusLabel->setText(tr("Status: Could not open browser for %1").arg(url.toString()));
        return;
    }

    refreshStatus();
}

void DlgPrefRestApi::slotStartStopClicked() {
    if (!m_pRestApiServer) {
        statusLabel->setText(tr("Status: REST API service unavailable"));
        return;
    }

    // Apply current UI values before toggling runtime state.
    muxxx::network::rest::RestApiSettings settings;
    settings.enabled = checkBoxEnabled->isChecked();
    settings.host = lineEditHost->text().trimmed();
    settings.port = spinBoxPort->value();
    settings.autoStart = checkBoxAutoStart->isChecked();

    QString error;
    QHostAddress address;
    if (!muxxx::network::rest::RestApiServer::validateHost(settings.host, &address, &error) ||
            !muxxx::network::rest::RestApiServer::validatePort(settings.port, &error)) {
        statusLabel->setText(tr("Status: Invalid settings - %1").arg(error));
        return;
    }

    muxxx::network::rest::RestApiServer::saveSettingsToConfig(m_pConfig, settings);
    m_pRestApiServer->applySettings(settings);

    if (!settings.enabled) {
        m_pRestApiServer->stop();
        refreshStatus();
        return;
    }

    if (m_pRestApiServer->isRunning()) {
        m_pRestApiServer->stop();
    } else {
        m_pRestApiServer->start();
    }
    refreshStatus();
}

void DlgPrefRestApi::refreshStatus() {
    if (!m_pRestApiServer) {
        pushButtonStartStop->setText(tr("Start"));
        statusLabel->setText(tr("Status: unavailable"));
        return;
    }

    const bool running = m_pRestApiServer->isRunning();
    pushButtonStartStop->setText(running ? tr("Stop") : tr("Start"));

    const QString status = m_pRestApiServer->statusText();
    statusLabel->setText(tr("Status: %1").arg(status));
}

void DlgPrefRestApi::updateControlsEnabled() {
    const bool enabled = checkBoxEnabled->isChecked();
    lineEditHost->setEnabled(enabled);
    spinBoxPort->setEnabled(enabled);
    checkBoxAutoStart->setEnabled(enabled);
    pushButtonStartStop->setEnabled(enabled);
    pushButtonOpenBrowser->setEnabled(enabled);
}
