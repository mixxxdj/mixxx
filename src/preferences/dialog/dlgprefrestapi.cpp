#include "preferences/dialog/dlgprefrestapi.h"

#include <QtGlobal>

#include "moc_dlgprefrestapi.cpp"

namespace {
constexpr const char* kRestApiGroup = "[REST API]";
constexpr const char* kEnabledKey = "Enabled";
constexpr const char* kHostKey = "Host";
constexpr const char* kPortKey = "Port";
constexpr const char* kAutoStartKey = "AutoStart";
constexpr int kDefaultPort = 8080;
constexpr bool kDefaultEnabled = false;
constexpr bool kDefaultAutoStart = false;
const QString kDefaultHost = QStringLiteral("127.0.0.1");
} // namespace

DlgPrefRestApi::DlgPrefRestApi(
        QWidget* pParent,
        UserSettingsPointer pConfig)
        : DlgPreferencePage(pParent),
          m_pConfig(pConfig),
          m_running(false) {
    setupUi(this);

    spinBoxPort->setRange(1, 65535);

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

    setScrollSafeGuardForAllInputWidgets(this);
    slotUpdate();
}

void DlgPrefRestApi::slotUpdate() {
    checkBoxEnabled->setChecked(m_pConfig->getValue<bool>(
            ConfigKey(kRestApiGroup, kEnabledKey), kDefaultEnabled));
    lineEditHost->setText(m_pConfig->getValue<QString>(
            ConfigKey(kRestApiGroup, kHostKey), kDefaultHost));
    spinBoxPort->setValue(m_pConfig->getValue(
            ConfigKey(kRestApiGroup, kPortKey), kDefaultPort));
    checkBoxAutoStart->setChecked(m_pConfig->getValue<bool>(
            ConfigKey(kRestApiGroup, kAutoStartKey), kDefaultAutoStart));

    setRunning(false);
    updateControlsEnabled();
}

void DlgPrefRestApi::slotApply() {
    m_pConfig->setValue(
            ConfigKey(kRestApiGroup, kEnabledKey),
            checkBoxEnabled->isChecked());
    m_pConfig->setValue(
            ConfigKey(kRestApiGroup, kHostKey),
            lineEditHost->text().trimmed());
    m_pConfig->setValue(
            ConfigKey(kRestApiGroup, kPortKey),
            spinBoxPort->value());
    m_pConfig->setValue(
            ConfigKey(kRestApiGroup, kAutoStartKey),
            checkBoxAutoStart->isChecked());
}

void DlgPrefRestApi::slotResetToDefaults() {
    checkBoxEnabled->setChecked(kDefaultEnabled);
    lineEditHost->setText(kDefaultHost);
    spinBoxPort->setValue(kDefaultPort);
    checkBoxAutoStart->setChecked(kDefaultAutoStart);
    setRunning(false);
    updateControlsEnabled();
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void DlgPrefRestApi::slotEnabledChanged(Qt::CheckState state) {
    Q_UNUSED(state);
#else
void DlgPrefRestApi::slotEnabledChanged(int state) {
    Q_UNUSED(state);
#endif
    if (!checkBoxEnabled->isChecked()) {
        setRunning(false);
    }
    updateControlsEnabled();
}

void DlgPrefRestApi::slotStartStopClicked() {
    setRunning(!m_running);
}

void DlgPrefRestApi::setRunning(bool running) {
    m_running = running && checkBoxEnabled->isChecked();
    pushButtonStartStop->setText(m_running ? tr("Stop") : tr("Start"));
    statusLabel->setText(m_running
            ? tr("Status: Running")
            : tr("Status: Stopped"));
}

void DlgPrefRestApi::updateControlsEnabled() {
    const bool enabled = checkBoxEnabled->isChecked();
    lineEditHost->setEnabled(enabled);
    spinBoxPort->setEnabled(enabled);
    checkBoxAutoStart->setEnabled(enabled);
    pushButtonStartStop->setEnabled(enabled);
}
