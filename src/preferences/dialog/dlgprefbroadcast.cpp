#include "preferences/dialog/dlgprefbroadcast.h"

#include <QAction>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSet>
#include <memory>

#include "broadcast/defs_broadcast.h"
#include "control/controlproxy.h"
#include "defs_urls.h"
#include "encoder/encodersettings.h"
#include "moc_dlgprefbroadcast.cpp"
#include "preferences/broadcastsettingsmodel.h"
#include "recording/defs_recording.h"
#include "util/color/color.h"
#include "util/logger.h"
#include "util/parented_ptr.h"

namespace {
constexpr int kColumnEnabled = 0;
constexpr int kColumnName = 1;
const mixxx::Logger kLogger("DlgPrefBroadcast");

const QString kCustomMetadataKeyEditName = QStringLiteral("customMetadataKey");
const QString kCustomMetadataValueEditName = QStringLiteral("customMetadataValue");
const QString kCustomMetadataAddButtonName = QStringLiteral("btnCustomMetadataAdd");
const QString kCustomMetadataRemoveButtonName = QStringLiteral("btnCustomMetadataRemove");
const QString kCustomMetadataKeyWarningName = QStringLiteral("customMetadataKeyWarning");
// Uppercase letters are accepted while typing and converted to lowercase,
// see BroadcastProfile::validStreamExtraMetadataKey()
const QRegularExpression kCustomMetadataKeyInputRegex =
        QRegularExpression(QStringLiteral("[A-Za-z0-9]*"));
} // namespace

DlgPrefBroadcast::DlgPrefBroadcast(QWidget* parent,
        BroadcastSettingsPointer pBroadcastSettings)
        : DlgPreferencePage(parent),
          m_pBroadcastSettings(pBroadcastSettings),
          m_pSettingsModel(new BroadcastSettingsModel()),
          m_pProfileListSelection(nullptr),
          m_allProfilesValid(true) {
    setupUi(this);

#ifndef __QTKEYCHAIN__
    // If secure storage is disabled, hide the radio buttons
    // and force the value to false.
    rbPasswordKeychain->setChecked(false);
    rbPasswordCleartext->setChecked(true);

    rbPasswordKeychain->setEnabled(false);
    groupPasswordStorage->setVisible(false);
#endif

    updateCustomMetadataIcons();
    appendNewCustomMetadataRow();
    updateCustomMetadataTabOrder();
    updateCustomMetadataValidity();

    connect(connectionList->horizontalHeader(),
            &QHeaderView::sectionResized,
            this,
            &DlgPrefBroadcast::onSectionResized);

    updateModel();
    connectionList->setModel(m_pSettingsModel);
    connectionList->setTabKeyNavigation(false);

    connect(connectionList->selectionModel(),
            &QItemSelectionModel::currentRowChanged,
            this,
            &DlgPrefBroadcast::connectionListItemSelected);
    connect(btnRemoveConnection,
            &QPushButton::clicked,
            this,
            &DlgPrefBroadcast::btnRemoveConnectionClicked);
    connect(btnRenameConnection,
            &QPushButton::clicked,
            this,
            &DlgPrefBroadcast::btnRenameConnectionClicked);
    connect(btnCreateConnection,
            &QPushButton::clicked,
            this,
            &DlgPrefBroadcast::btnCreateConnectionClicked);
    connect(btnDisconnectAll,
            &QPushButton::clicked,
            this,
            &DlgPrefBroadcast::btnDisconnectAllClicked);

    // Highlight first row
    connectionList->selectRow(0);

    m_pBroadcastEnabled = new ControlProxy(
            BROADCAST_PREF_KEY, "enabled", this);
    m_pBroadcastEnabled->connectValueChanged(this,
            &DlgPrefBroadcast::broadcastEnabledChanged);

    //Server type combobox
    comboBoxServerType->addItem(tr("Icecast 2"), BROADCAST_SERVER_ICECAST2);
    comboBoxServerType->addItem(tr("Shoutcast 1"), BROADCAST_SERVER_SHOUTCAST);
    comboBoxServerType->addItem(tr("Icecast 1"), BROADCAST_SERVER_ICECAST1);

    // Encoding bitrate combobox
    QString kbps_pattern = QString("%1 kbps");
    QList<int> valid_kpbs;
    valid_kpbs << BROADCAST_BITRATE_320KBPS
               << BROADCAST_BITRATE_256KBPS
               << BROADCAST_BITRATE_224KBPS
               << BROADCAST_BITRATE_192KBPS
               << BROADCAST_BITRATE_160KBPS
               << BROADCAST_BITRATE_128KBPS
               << BROADCAST_BITRATE_112KBPS
               << BROADCAST_BITRATE_96KBPS
               << BROADCAST_BITRATE_80KBPS
               << BROADCAST_BITRATE_64KBPS
               << BROADCAST_BITRATE_48KBPS
               << BROADCAST_BITRATE_32KBPS;
     foreach (int kbps, valid_kpbs) {
         comboBoxEncodingBitrate->addItem(
                 kbps_pattern.arg(QString::number(kbps)), kbps);
     }

     // Encoding format combobox
     connect(comboBoxEncodingFormat,
             QOverload<int>::of(&QComboBox::currentIndexChanged),
             this,
             [this]() {
                 ogg_dynamicupdate->setEnabled(
                         comboBoxEncodingFormat->currentData() == ENCODING_OGG);
             });
     comboBoxEncodingFormat->addItem(tr("MP3"), ENCODING_MP3);
     comboBoxEncodingFormat->addItem(tr("Ogg Vorbis"), ENCODING_OGG);
#ifdef __OPUS__
     comboBoxEncodingFormat->addItem(tr("Opus"), ENCODING_OPUS);
#endif
     comboBoxEncodingFormat->addItem(tr("AAC"), ENCODING_AAC);
     comboBoxEncodingFormat->addItem(tr("HE-AAC"), ENCODING_HEAAC);
     comboBoxEncodingFormat->addItem(tr("HE-AACv2"), ENCODING_HEAACV2);

     // Encoding channels combobox
     comboBoxEncodingChannels->addItem(tr("Automatic"),
             static_cast<int>(EncoderSettings::ChannelMode::AUTOMATIC));
     comboBoxEncodingChannels->addItem(tr("Mono"),
             static_cast<int>(EncoderSettings::ChannelMode::MONO));
     comboBoxEncodingChannels->addItem(tr("Stereo"),
             static_cast<int>(EncoderSettings::ChannelMode::STEREO));

     connect(checkBoxEnableReconnect,
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
             &QCheckBox::checkStateChanged,
#else
             &QCheckBox::stateChanged,
#endif
             this,
             &DlgPrefBroadcast::checkBoxEnableReconnectChanged);
     connect(checkBoxLimitReconnects,
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
             &QCheckBox::checkStateChanged,
#else
             &QCheckBox::stateChanged,
#endif
             this,
             &DlgPrefBroadcast::checkBoxLimitReconnectsChanged);
     connect(enableCustomMetadata,
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
             &QCheckBox::checkStateChanged,
#else
             &QCheckBox::stateChanged,
#endif
             this,
             &DlgPrefBroadcast::enableCustomMetadataChanged);

     setScrollSafeGuardForAllInputWidgets(this);
}

DlgPrefBroadcast::~DlgPrefBroadcast() {
    delete m_pSettingsModel;
}

void DlgPrefBroadcast::slotResetToDefaults() {
}

void DlgPrefBroadcast::slotUpdate() {
    updateModel();
    connectOnApply->setChecked(false);

    // Force select an item to have the current selection
    // set to a profile pointer belonging to the model
    selectConnectionRow(0);

    // Don't let user modify information if
    // sending is enabled.
    bool enabled = m_pBroadcastEnabled->toBool();
    groupBoxProfileSettings->setEnabled(!enabled);
    btnCreateConnection->setEnabled(!enabled);
    btnRemoveConnection->setEnabled(!enabled);
    btnRenameConnection->setEnabled(!enabled);
    connectOnApply->setEnabled(!enabled);

    btnDisconnectAll->setEnabled(enabled);
}

QUrl DlgPrefBroadcast::helpUrl() const {
    return QUrl(MIXXX_MANUAL_BROADCAST_URL);
}

void DlgPrefBroadcast::applyModel() {
    m_pBroadcastSettings->applyModel(m_pSettingsModel);
    updateModel();
}

void DlgPrefBroadcast::slotApply() {
    if (!validateCustomMetadataRows()) {
        m_allProfilesValid = false;
        return;
    }

    // Save pending changes to profile
    if (m_pProfileListSelection) {
        setValuesToProfile(m_pProfileListSelection);
    }

    // Make sure the currently selected connection gets saved as expected.
    // Reject if the password contains invalid characters.
    // Reject Icecast connections with identical mountpoints on the same host
    const QString failedStr = tr("Saving settings failed");
    QMap<QString, QString> mountpoints;
    const QList<BroadcastProfilePtr> broadcastProfiles = m_pSettingsModel->profiles();
    for (const auto& profile : broadcastProfiles) {
        const QString profileName = profile->getProfileName();
        kLogger.debug() << "saving settings for profile" << profileName;
        if (!profile->validPassword()) {
            m_allProfilesValid = false;
            QMessageBox::warning(this,
                    failedStr,
                    tr("The password for '%1' contains invalid characters. "
                       "Please enter it again.\n\n"
                       "Note: This can for example be invisible linebreaks "
                       "when using copy/paste.")
                            .arg(profileName));
            return;
        }

        if (profile->getServertype() != BROADCAST_SERVER_ICECAST2) {
            continue;
        }

        const QString profileMountpoint = profile->getMountpoint();
        bool profileEnabled = profile->getEnabled();
        for (auto it = mountpoints.constBegin(); it != mountpoints.constEnd(); ++it) {
            if (it.value() == profileMountpoint) {
                QString profileNameWithSameMountpoint = it.key();
                BroadcastProfilePtr profileWithSameMountpoint =
                        m_pSettingsModel->getProfileByName(profileNameWithSameMountpoint);

                if (!profileWithSameMountpoint.isNull() &&
                        profileWithSameMountpoint->getHost().toLower() ==
                                profile->getHost().toLower() &&
                        profileWithSameMountpoint->getPort() ==
                                profile->getPort()
                        // allow same mountpoint if not both connections are enabled
                        && (profileEnabled && profileWithSameMountpoint->getEnabled())) {
                    m_allProfilesValid = false;
                    QMessageBox::warning(this,
                            failedStr,
                            tr("'%1' has the same Icecast mountpoint as '%2'.\n"
                               "Two source connections to the same server "
                               "that have the same mountpoint can not be enabled "
                               "simultaneously.")
                                    .arg(profileName,
                                            profileNameWithSameMountpoint));
                    return;
                }
            }
        }

        mountpoints.insert(profileName, profileMountpoint);
    }
    m_allProfilesValid = true;

    applyModel();

    bool broadcastingEnabled = m_pBroadcastEnabled->toBool();
    if (!broadcastingEnabled && connectOnApply->isChecked()) {
        m_pBroadcastEnabled->set(true);

        // Reset state of "Connect on Apply" checkbox
        connectOnApply->setChecked(false);
    }

    // Don't let user modify information if
    // sending is enabled.
    bool enabled = m_pBroadcastEnabled->toBool();
    groupBoxProfileSettings->setEnabled(!enabled);
    btnCreateConnection->setEnabled(!enabled);
    btnRemoveConnection->setEnabled(!enabled);
    btnRenameConnection->setEnabled(!enabled);
    connectOnApply->setEnabled(!enabled);

    btnDisconnectAll->setEnabled(enabled);
}

void DlgPrefBroadcast::broadcastEnabledChanged(double value) {
    kLogger.debug() << "broadcastEnabledChanged()" << value;
    bool enabled = (value == 1.0); // 0 and 2 are disabled

    groupBoxProfileSettings->setEnabled(!enabled);
    btnCreateConnection->setEnabled(!enabled);
    btnRemoveConnection->setEnabled(!enabled);
    btnRenameConnection->setEnabled(!enabled);
    connectOnApply->setEnabled(!enabled);

    btnDisconnectAll->setEnabled(enabled);
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void DlgPrefBroadcast::checkBoxEnableReconnectChanged(Qt::CheckState state) {
    widgetReconnectControls->setEnabled(state == Qt::Checked);
#else
void DlgPrefBroadcast::checkBoxEnableReconnectChanged(int value) {
    widgetReconnectControls->setEnabled(value);
#endif
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void DlgPrefBroadcast::checkBoxLimitReconnectsChanged(Qt::CheckState state) {
    spinBoxMaximumRetries->setEnabled(state == Qt::Checked);
#else
void DlgPrefBroadcast::checkBoxLimitReconnectsChanged(int value) {
    spinBoxMaximumRetries->setEnabled(value);
#endif
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void DlgPrefBroadcast::enableCustomMetadataChanged(Qt::CheckState state) {
    const bool value = (state == Qt::Checked);
#else
void DlgPrefBroadcast::enableCustomMetadataChanged(int value) {
#endif
    custom_artist->setEnabled(value);
    custom_title->setEnabled(value);
}

void DlgPrefBroadcast::btnCreateConnectionClicked() {
    if (m_pSettingsModel->rowCount() >= BROADCAST_MAX_CONNECTIONS) {
        QMessageBox::warning(this, tr("Action failed"),
                tr("You can't create more than %1 source connections.")
                .arg(BROADCAST_MAX_CONNECTIONS));
        return;
    }

    int profileNumber = m_pSettingsModel->rowCount();

    // Generate a new profile name based on the current profile count.
    // Try the number above if the generated name is already taken.
    BroadcastProfilePtr existingProfile(nullptr);
    QString newName;
    do {
        profileNumber++;
        newName = tr("Source connection %1").arg(profileNumber);
        existingProfile = m_pSettingsModel->getProfileByName(newName);
    } while(!existingProfile.isNull());

    BroadcastProfilePtr newProfile(new BroadcastProfile(newName));
    if (m_pProfileListSelection) {
        m_pProfileListSelection->copyValuesTo(newProfile);
    }
    m_pSettingsModel->addProfileToModel(newProfile);
    selectConnectionRowByName(newProfile->getProfileName());
}

void DlgPrefBroadcast::connectionListItemSelected(const QModelIndex& selected) {
    setValuesToProfile(m_pProfileListSelection);

    QString selectedName = m_pSettingsModel->data(selected,
            Qt::DisplayRole).toString();
    BroadcastProfilePtr profile =
            m_pSettingsModel->getProfileByName(selectedName);
    if (profile) {
        getValuesFromProfile(profile);
        m_pProfileListSelection = profile;
    }
}

void DlgPrefBroadcast::updateModel() {
    // Resetting the model will clear the current list selection
    // so store the name of the current selection before resetting
    QString selected("");
    if (m_pProfileListSelection) {
        selected = m_pProfileListSelection->getProfileName();
    }

    m_pSettingsModel->resetFromSettings(m_pBroadcastSettings);
    if (!selected.isEmpty()) {
        // Restore previous selection with the name fetched before
        selectConnectionRowByName(selected);
    }
}

void DlgPrefBroadcast::selectConnectionRow(int row) {
    if (row < 0) {
        row = 0;
    }

    const int maxRow = m_pSettingsModel->rowCount() - 1;
    if (row > maxRow) {
        row = maxRow;
    }

    connectionList->selectRow(row);

    // QTableView::selectRow updates the UI but doesn't trigger
    // currentRowChanged in the selection model object, so
    // we must do it manually
    QModelIndex newSelection = m_pSettingsModel->index(row, kColumnName);
    connectionListItemSelected(newSelection);
}

void DlgPrefBroadcast::selectConnectionRowByName(const QString& rowName) {
    int row = -1;
    for (int i = 0; i < m_pSettingsModel->rowCount(); i++) {
        QModelIndex index = m_pSettingsModel->index(i, kColumnName);
        QVariant value = m_pSettingsModel->data(index, Qt::DisplayRole);
        if (value.toString() == rowName) {
            row = i;
            break;
        }
    }

    if (row > -1) {
        selectConnectionRow(row);
    }
}

void DlgPrefBroadcast::getValuesFromProfile(BroadcastProfilePtr profile) {
    if (!profile) {
        return;
    }

    // Set groupbox header
    //: Settings for broadcast profile, %1 is the profile name placeholder
    const QString headerText = tr("Settings for %1").arg(profile->getProfileName());
    groupBoxProfileSettings->setTitle(headerText);

    rbPasswordCleartext->setChecked(!profile->secureCredentialStorage());
    rbPasswordKeychain->setChecked(profile->secureCredentialStorage());

    // Server type combo list
    int tmp_index = comboBoxServerType->findData(profile->getServertype());
    if (tmp_index < 0) { // Set default if invalid.
        tmp_index = 0;
    }
    comboBoxServerType->setCurrentIndex(tmp_index);

    // Mountpoint
    mountpoint->setText(profile->getMountpoint());

    // Host
    host->setText(profile->getHost());

    // Port
    QString portString = QString::number(profile->getPort());
    port->setText(portString);

    // Login
    login->setText(profile->getLogin());

    // Password
    password->setText(profile->getPassword());

    // Enable automatic reconnect
    bool enableReconnect = profile->getEnableReconnect();
    checkBoxEnableReconnect->setChecked(enableReconnect);
    widgetReconnectControls->setEnabled(enableReconnect);

    // Wait until first attempt
    spinBoxFirstDelay->setValue(profile->getReconnectFirstDelay());

    // Retry Delay
    spinBoxReconnectPeriod->setValue(profile->getReconnectPeriod());

    // Use Maximum Retries
    bool limitConnects = profile->getLimitReconnects();
    checkBoxLimitReconnects->setChecked(
            limitConnects);
    spinBoxMaximumRetries->setEnabled(limitConnects);

    // Maximum Retries
    spinBoxMaximumRetries->setValue(profile->getMaximumRetries());

    // Stream "public" checkbox
    stream_public->setChecked(profile->getStreamPublic());

    // Stream name
    stream_name->setText(profile->getStreamName());

    // Stream website
    stream_website->setText(profile->getStreamWebsite());

    // Custom metadata
    clearCustomMetadataRows();
    const QMap<QString, QString> extraMetadata = profile->getStreamExtraMetadata();
    for (auto it = extraMetadata.constBegin(); it != extraMetadata.constEnd(); ++it) {
        appendCustomMetadataRow(it.key(), it.value());
    }
    appendNewCustomMetadataRow();
    updateCustomMetadataTabOrder();
    updateCustomMetadataValidity();

    // Stream description
    stream_desc->setText(profile->getStreamDesc());

    // Stream genre
    stream_genre->setText(profile->getStreamGenre());

    // Encoding bitrate combobox
    tmp_index = comboBoxEncodingBitrate->findData(profile->getBitrate());
    if (tmp_index < 0) {
        tmp_index = comboBoxEncodingBitrate->findData(BROADCAST_BITRATE_128KBPS);
    }
    comboBoxEncodingBitrate->setCurrentIndex(tmp_index < 0 ? 0 : tmp_index);

    // Encoding format combobox
    tmp_index = comboBoxEncodingFormat->findData(profile->getFormat());
    if (tmp_index < 0) {
        // Set default of MP3 if invalid.
        tmp_index = 0;
    }
    comboBoxEncodingFormat->setCurrentIndex(tmp_index);

    // Encoding channels combobox
    tmp_index = comboBoxEncodingChannels->findData(profile->getChannels());
    if (tmp_index < 0) { // Set default to automatic if invalid.
        tmp_index = 0;
    }
    comboBoxEncodingChannels->setCurrentIndex(tmp_index);

    // Metadata format
    metadata_format->setText(profile->getMetadataFormat());

    // Static artist
    custom_artist->setText(profile->getCustomArtist());

    // Static title
    custom_title->setText(profile->getCustomTitle());

    // "Enable static artist and title" checkbox
    bool enableMetadata = profile->getEnableMetadata();
    enableCustomMetadata->setChecked(enableMetadata);
    custom_artist->setEnabled(enableMetadata);
    custom_title->setEnabled(enableMetadata);

    // "Enable UTF-8 metadata" checkbox
    // TODO(rryan): allow arbitrary codecs in the future?
    QString charset = profile->getMetadataCharset();
    enableUtf8Metadata->setChecked(charset == "UTF-8");

    // OGG "dynamicupdate" checkbox
    ogg_dynamicupdate->setEnabled(profile->getFormat() == ENCODING_OGG);
    ogg_dynamicupdate->setChecked(profile->getOggDynamicUpdate());
}

void DlgPrefBroadcast::setValuesToProfile(BroadcastProfilePtr profile) {
    if (!profile) {
        return;
    }

    profile->setSecureCredentialStorage(rbPasswordKeychain->isChecked());

    // Combo boxes, make sure to load their data not their display strings.
    profile->setServertype(comboBoxServerType->itemData(
            comboBoxServerType->currentIndex()).toString());
    profile->setBitrate(comboBoxEncodingBitrate->itemData(
            comboBoxEncodingBitrate->currentIndex()).toInt());
    profile->setFormat(comboBoxEncodingFormat->itemData(
            comboBoxEncodingFormat->currentIndex()).toString());
    profile->setChannels(comboBoxEncodingChannels->itemData(
            comboBoxEncodingChannels->currentIndex()).toInt());

    mountpoint->setText(mountpoint->text().trimmed());
    profile->setMountPoint(mountpoint->text());
    profile->setHost(host->text());
    profile->setPort(port->text().toInt());
    profile->setLogin(login->text());
    profile->setPassword(password->text());
    profile->setEnableReconnect(checkBoxEnableReconnect->isChecked());
    profile->setReconnectFirstDelay(spinBoxFirstDelay->value());
    profile->setReconnectPeriod(spinBoxReconnectPeriod->value());
    profile->setLimitReconnects(checkBoxLimitReconnects->isChecked());
    profile->setMaximumRetries(spinBoxMaximumRetries->value());
    profile->setStreamName(stream_name->text());
    profile->setStreamWebsite(stream_website->text());

    profile->setStreamExtraMetadata(customMetadataFromRows());
    profile->setStreamDesc(stream_desc->toPlainText());
    profile->setStreamGenre(stream_genre->text());
    profile->setStreamPublic(stream_public->isChecked());
    profile->setOggDynamicUpdate(ogg_dynamicupdate->isChecked());

    QString charset = "";
    if (enableUtf8Metadata->isChecked()) {
        charset = "UTF-8";
    }
    QString current_charset = profile->getMetadataCharset();

    // Only allow setting the config value if the current value is either empty
    // or "UTF-8". This way users can customize the charset to something else by
    // setting the value in their mixxx.cfg. Not sure if this will be useful but
    // it's good to leave the option open.
    if (current_charset.length() == 0 || current_charset == "UTF-8") {
        profile->setMetadataCharset(charset);
    }

    profile->setEnableMetadata(enableCustomMetadata->isChecked());
    profile->setCustomArtist(custom_artist->text());
    profile->setCustomTitle(custom_title->text());
    profile->setMetadataFormat(metadata_format->text());
}

void DlgPrefBroadcast::btnRemoveConnectionClicked() {
    if (m_pSettingsModel->rowCount() < 2) {
        QMessageBox::information(this, tr("Action failed"),
                tr("At least one source connection is required."));
        return;
    }

    if (m_pProfileListSelection) {
        QString profileName = m_pProfileListSelection->getProfileName();
        auto response = QMessageBox::question(this, tr("Confirmation required"),
                    tr("Are you sure you want to delete '%1'?")
                    .arg(profileName), QMessageBox::Yes, QMessageBox::No);

        if (response == QMessageBox::Yes) {
            m_pSettingsModel->deleteProfileFromModel(m_pProfileListSelection);
        }
    }
}

void DlgPrefBroadcast::btnRenameConnectionClicked() {
    if (m_pProfileListSelection) {
        QString profileName = m_pProfileListSelection->getProfileName();

        bool ok = false;
        QString newName =
                QInputDialog::getText(this, tr("Renaming '%1'").arg(profileName),
                        tr("New name for '%1':").arg(profileName),
                        QLineEdit::Normal, profileName, &ok);
        if (ok && newName != profileName) {
            BroadcastProfilePtr existingProfile = m_pSettingsModel->getProfileByName(newName);
            if (!existingProfile) {
                // Requested name not used already
                m_pProfileListSelection->setProfileName(newName);
                getValuesFromProfile(m_pProfileListSelection);
            } else {
                // Requested name different from current name but already used
                QMessageBox::warning(this,
                        tr("Action failed"),
                        tr("Can't rename '%1' to '%2': name already in use")
                                .arg(profileName, newName));
            }
        }
    }
}

void DlgPrefBroadcast::btnDisconnectAllClicked() {
    auto response = QMessageBox::question(this,
            tr("Confirmation required"),
            tr("Are you sure you want to disconnect every active source connection?"),
            QMessageBox::Yes, QMessageBox::No);

    if (response == QMessageBox::Yes) {
        m_pBroadcastEnabled->set(false);
        broadcastEnabledChanged(0.0);
    }
}

void DlgPrefBroadcast::onSectionResized() {
    float width = (float)connectionList->width();

    sender()->blockSignals(true);
    connectionList->setColumnWidth(kColumnEnabled, 100);
    connectionList->setColumnWidth(kColumnName, static_cast<int>(width * 0.65));
    // The last column is automatically resized to fill
    // the remaining width, thanks to stretchLastSection set to true.
    sender()->blockSignals(false);
}

bool DlgPrefBroadcast::okayToClose() const {
    return m_allProfilesValid;
}

void DlgPrefBroadcast::appendCustomMetadataRow(const QString& key, const QString& value) {
    QWidget* pRow = createCustomMetadataRow(key, value);
    pRow->findChild<QPushButton*>(kCustomMetadataAddButtonName)->hide();
}

void DlgPrefBroadcast::appendNewCustomMetadataRow() {
    QWidget* pRow = createCustomMetadataRow(QString(), QString());
    pRow->findChild<QPushButton*>(kCustomMetadataRemoveButtonName)->hide();
}

QWidget* DlgPrefBroadcast::createCustomMetadataRow(
        const QString& key, const QString& value) {
    auto pRow = make_parented<QWidget>(this);
    auto pRowLayout = make_parented<QHBoxLayout>(pRow.get());
    pRowLayout->setContentsMargins(0, 0, 0, 0);

    auto pKeyEdit = make_parented<QLineEdit>(key, pRow.get());
    pKeyEdit->setObjectName(kCustomMetadataKeyEditName);
    pKeyEdit->setPlaceholderText(tr("Key"));
    QAction* pWarningAction = pKeyEdit->addAction(
            QIcon(QStringLiteral(":/images/preferences/ic_preferences_warning.svg")),
            QLineEdit::TrailingPosition);
    pWarningAction->setObjectName(kCustomMetadataKeyWarningName);
    pWarningAction->setVisible(false);
    pKeyEdit->setValidator(make_parented<QRegularExpressionValidator>(
            kCustomMetadataKeyInputRegex, pKeyEdit.get()));
    // libshout only accepts lowercase keys
    connect(pKeyEdit,
            &QLineEdit::textEdited,
            pKeyEdit,
            [pKeyEdit = pKeyEdit.get()](const QString& text) {
                const QString lowerText = text.toLower();
                if (lowerText != text) {
                    const int cursorPosition = pKeyEdit->cursorPosition();
                    pKeyEdit->setText(lowerText);
                    pKeyEdit->setCursorPosition(cursorPosition);
                }
            });

    auto pValueEdit = make_parented<QLineEdit>(value, pRow.get());
    pValueEdit->setObjectName(kCustomMetadataValueEditName);
    pValueEdit->setPlaceholderText(tr("Value"));

    // Both buttons are created and only the relevant one is shown,
    // so the row doesn't change its layout when adding it.
    auto pAddButton = make_parented<QPushButton>(pRow.get());
    pAddButton->setObjectName(kCustomMetadataAddButtonName);
    pAddButton->setIcon(QIcon(m_iconsPath + QStringLiteral("ic_add.svg")));
    // Enabled by updateCustomMetadataValidity() for complete, valid entries
    pAddButton->setToolTip(tr("Add"));
    pAddButton->setAccessibleName(tr("Add custom metadata"));
    pAddButton->setEnabled(false);
    connect(pAddButton,
            &QPushButton::clicked,
            this,
            [this, pRow = pRow.get()]() {
                commitNewCustomMetadataRow(pRow);
            });
    connect(pKeyEdit,
            &QLineEdit::textChanged,
            this,
            &DlgPrefBroadcast::updateCustomMetadataValidity);
    connect(pValueEdit,
            &QLineEdit::textChanged,
            this,
            &DlgPrefBroadcast::updateCustomMetadataValidity);

    auto pRemoveButton = make_parented<QPushButton>(pRow.get());
    pRemoveButton->setObjectName(kCustomMetadataRemoveButtonName);
    pRemoveButton->setIcon(QIcon(m_iconsPath + QStringLiteral("ic_remove.svg")));
    pRemoveButton->setToolTip(tr("Remove"));
    pRemoveButton->setAccessibleName(tr("Remove custom metadata"));
    connect(pRemoveButton,
            &QPushButton::clicked,
            this,
            [this, pRow = pRow.get()]() {
                removeCustomMetadataRow(pRow);
            });

    pRowLayout->addWidget(pKeyEdit, 1);
    pRowLayout->addWidget(pValueEdit, 2);
    pRowLayout->addWidget(pAddButton);
    pRowLayout->addWidget(pRemoveButton);

    layoutCustomMetadata->addWidget(pRow);
    return pRow;
}

void DlgPrefBroadcast::commitNewCustomMetadataRow(QWidget* pRow) {
    pRow->findChild<QPushButton*>(kCustomMetadataAddButtonName)->hide();
    pRow->findChild<QPushButton*>(kCustomMetadataRemoveButtonName)->show();
    appendNewCustomMetadataRow();
    updateCustomMetadataTabOrder();
    updateCustomMetadataValidity();
    customMetadataRows().constLast()->findChild<QLineEdit*>(kCustomMetadataKeyEditName)->setFocus();
}

void DlgPrefBroadcast::removeCustomMetadataRow(QWidget* pRow) {
    const int index = layoutCustomMetadata->indexOf(pRow);
    layoutCustomMetadata->removeWidget(pRow);
    pRow->hide();
    // We're called by a button of this row, so we can't delete it immediately
    pRow->deleteLater();
    updateCustomMetadataTabOrder();
    updateCustomMetadataValidity();
    // Move the focus to the next row. There is always one, the new row.
    const QList<QWidget*> rows = customMetadataRows();
    if (index >= 0 && index < rows.size()) {
        rows.at(index)->findChild<QLineEdit*>(kCustomMetadataKeyEditName)->setFocus();
    }
}

void DlgPrefBroadcast::clearCustomMetadataRows() {
    while (auto pItem = std::unique_ptr<QLayoutItem>(layoutCustomMetadata->takeAt(0))) {
        if (QWidget* pRow = pItem->widget()) {
            pRow->hide();
            pRow->deleteLater();
        }
    }
}

QList<QWidget*> DlgPrefBroadcast::customMetadataRows() const {
    QList<QWidget*> rows;
    for (int i = 0; i < layoutCustomMetadata->count(); ++i) {
        if (QWidget* pRow = layoutCustomMetadata->itemAt(i)->widget()) {
            rows.append(pRow);
        }
    }
    return rows;
}

QMap<QString, QString> DlgPrefBroadcast::customMetadataFromRows() const {
    QMap<QString, QString> metadata;
    const QList<QWidget*> rows = customMetadataRows();
    for (const auto* pRow : rows) {
        // This includes the new row so that its entry isn't lost if users
        // apply without pressing 'Add' first.
        const QString key =
                pRow->findChild<QLineEdit*>(kCustomMetadataKeyEditName)->text().trimmed();
        const QString value =
                pRow->findChild<QLineEdit*>(kCustomMetadataValueEditName)->text().trimmed();
        if (!key.isEmpty() && !value.isEmpty()) {
            metadata.insert(key.toLower(), value);
        }
    }
    return metadata;
}

QString DlgPrefBroadcast::customMetadataKeyError(
        const QString& key, const QSet<QString>& previousKeys) const {
    if (BroadcastProfile::reservedStreamExtraMetadataKey(key)) {
        return tr("'%1' is already set by the fields above.").arg(key);
    }
    if (previousKeys.contains(key)) {
        return tr("'%1' is used more than once.").arg(key);
    }
    return QString();
}

void DlgPrefBroadcast::updateCustomMetadataValidity() {
    QSet<QString> keys;
    const QList<QWidget*> rows = customMetadataRows();
    for (const auto* pRow : rows) {
        auto* pKeyEdit = pRow->findChild<QLineEdit*>(kCustomMetadataKeyEditName);
        const QString key = pKeyEdit->text().trimmed().toLower();
        const QString value =
                pRow->findChild<QLineEdit*>(kCustomMetadataValueEditName)->text().trimmed();
        const QString error = customMetadataKeyError(key, keys);
        pKeyEdit->findChild<QAction*>(kCustomMetadataKeyWarningName)
                ->setVisible(!error.isEmpty());
        pKeyEdit->setToolTip(error.isEmpty()
                        ? tr("Lowercase letters a-z and digits 0-9, for example 'irc'")
                        : error);
        const bool complete = !key.isEmpty() && !value.isEmpty();
        pRow->findChild<QPushButton*>(kCustomMetadataAddButtonName)
                ->setEnabled(complete && error.isEmpty());
        // Incomplete entries are ignored when applying
        if (complete) {
            keys.insert(key);
        }
    }
}

bool DlgPrefBroadcast::validateCustomMetadataRows() {
    QSet<QString> keys;
    const QList<QWidget*> rows = customMetadataRows();
    for (const auto* pRow : rows) {
        const QString key = pRow->findChild<QLineEdit*>(kCustomMetadataKeyEditName)
                                    ->text()
                                    .trimmed()
                                    .toLower();
        const QString value =
                pRow->findChild<QLineEdit*>(kCustomMetadataValueEditName)->text().trimmed();
        if (key.isEmpty() || value.isEmpty()) {
            continue;
        }
        const QString error = customMetadataKeyError(key, keys);
        if (!error.isEmpty()) {
            QMessageBox::warning(this,
                    tr("Saving settings failed"),
                    tr("Invalid custom metadata: %1").arg(error));
            return false;
        }
        keys.insert(key);
    }
    return true;
}

void DlgPrefBroadcast::updateCustomMetadataTabOrder() {
    QWidget* pPrevious = stream_genre;
    const QList<QWidget*> rows = customMetadataRows();
    for (const auto* pRow : rows) {
        // Hidden buttons are skipped automatically
        const auto widgets = {
                static_cast<QWidget*>(pRow->findChild<QLineEdit*>(kCustomMetadataKeyEditName)),
                static_cast<QWidget*>(pRow->findChild<QLineEdit*>(kCustomMetadataValueEditName)),
                static_cast<QWidget*>(pRow->findChild<QPushButton*>(kCustomMetadataAddButtonName)),
                static_cast<QWidget*>(pRow->findChild<QPushButton*>(
                        kCustomMetadataRemoveButtonName))};
        for (QWidget* pWidget : widgets) {
            setTabOrder(pPrevious, pWidget);
            pPrevious = pWidget;
        }
    }
    setTabOrder(pPrevious, metadata_format);

    if (!rows.isEmpty()) {
        labelCustomMetadata->setBuddy(
                rows.constFirst()->findChild<QLineEdit*>(kCustomMetadataKeyEditName));
    }
}

void DlgPrefBroadcast::updateCustomMetadataIcons() {
    if (!Color::isDimColor(palette().text().color())) {
        m_iconsPath = QStringLiteral(":/images/preferences/light/");
    } else {
        m_iconsPath = QStringLiteral(":/images/preferences/dark/");
    }
    const QIcon addIcon(m_iconsPath + QStringLiteral("ic_add.svg"));
    const QIcon removeIcon(m_iconsPath + QStringLiteral("ic_remove.svg"));
    const QList<QWidget*> rows = customMetadataRows();
    for (const auto* pRow : rows) {
        pRow->findChild<QPushButton*>(kCustomMetadataAddButtonName)->setIcon(addIcon);
        pRow->findChild<QPushButton*>(kCustomMetadataRemoveButtonName)->setIcon(removeIcon);
    }
}

void DlgPrefBroadcast::changeEvent(QEvent* pEvent) {
    // m_iconsPath is empty until the UI has been set up
    if (!m_iconsPath.isEmpty() &&
            (pEvent->type() == QEvent::PaletteChange ||
                    pEvent->type() == QEvent::ApplicationPaletteChange)) {
        updateCustomMetadataIcons();
    }
    DlgPreferencePage::changeEvent(pEvent);
}
