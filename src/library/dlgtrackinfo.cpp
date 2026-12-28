#include "library/dlgtrackinfo.h"

#include <QColorDialog>
#include <QCompleter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyleFactory>
#include <QtDebug>
#include <algorithm>
#include <cmath>

#include "defs_urls.h"
#include "library/coverartcache.h"
#include "library/coverartutils.h"
#include "library/dlgtagfetcher.h"
#include "library/library_prefs.h"
#include "library/trackmodel.h"
#include "moc_dlgtrackinfo.cpp"
#include "preferences/colorpalettesettings.h"
#include "sources/soundsourceproxy.h"
#include "track/beatutils.h"
#include "track/keyfactory.h"
#ifdef __STEM__
#include "track/steminfoimporter.h"
#endif
#include "track/track.h"
#include "util/assert.h"
#include "util/color/color.h"
#include "util/datetime.h"
#include "util/desktophelper.h"
#include "util/duration.h"
#include "util/parented_ptr.h"
#include "util/widgethelper.h"
#include "widget/wcoverartlabel.h"
#include "widget/wcoverartmenu.h"
#include "widget/wstarrating.h"

namespace {

constexpr double kBpmTabRounding = 1 / 12.0;
constexpr int kFilterLength = 80;
constexpr int kMinBpm = 30;
// Maximum allowed interval between beats (calculated from kMinBpm).
const mixxx::Duration kMaxInterval = mixxx::Duration::fromMillis(
        static_cast<qint64>(1000.0 * (60.0 / kMinBpm)));
const QString kBpmPropertyName = QStringLiteral("bpm");
#ifdef __STEM__
// The following labels are recommended for use as part of the NI stem specification.
const QStringList kNIRecommendedStemLabels = {
        QStringLiteral("Acid"),
        QStringLiteral("Atmos"),
        QStringLiteral("Bass"),
        QStringLiteral("Bassline"),
        QStringLiteral("Chords"),
        QStringLiteral("Clap"),
        QStringLiteral("Comp"),
        QStringLiteral("Donk"),
        QStringLiteral("Drone"),
        QStringLiteral("Drums"),
        QStringLiteral("FX"),
        QStringLiteral("Guitar"),
        QStringLiteral("HiHat"),
        QStringLiteral("Hits"),
        QStringLiteral("Hook"),
        QStringLiteral("Kick"),
        QStringLiteral("Lead"),
        QStringLiteral("Loop"),
        QStringLiteral("Melody"),
        QStringLiteral("Noise"),
        QStringLiteral("Pads"),
        // Not recommend the string "Reece" to the user, as it's a typo in the NI documentation.
        // The correct term is "Reese": https://www.native-instruments.com/blogs/blog/reese-bass
        QStringLiteral("Reese"),
        QStringLiteral("SFX"),
        QStringLiteral("Snare"),
        QStringLiteral("Stabs"),
        QStringLiteral("SubBass"),
        QStringLiteral("Synths"),
        QStringLiteral("Toms"),
        QStringLiteral("Tops"),
        QStringLiteral("Vocals"),
        QStringLiteral("Voices"),
};
#endif

constexpr double kStandardTuningHz = 440.0;
constexpr double kCentsPerOctave = 1200.0;

} // namespace

DlgTrackInfo::DlgTrackInfo(
        UserSettingsPointer pUserSettings,
        const TrackModel* trackModel)
        // No parent because otherwise it inherits the style parent's
        // style which can make it unreadable. Bug #673411
        : QDialog(nullptr),
          m_pUserSettings(std::move(pUserSettings)),
          m_pTrackModel(trackModel),
          m_tapFilter(this, kFilterLength, kMaxInterval),
          m_pWCoverArtMenu(make_parented<WCoverArtMenu>(this)),
          m_pWCoverArtLabel(make_parented<WCoverArtLabel>(this, m_pWCoverArtMenu)),
          m_pWStarRating(make_parented<WStarRating>(this)),
          m_pColorPicker(make_parented<WColorPickerAction>(
                  WColorPicker::Option::AllowNoColor |
                          // TODO(xxx) remove this once the preferences are themed via QSS
                          WColorPicker::Option::NoExtStyleSheet,
                  ColorPaletteSettings(m_pUserSettings).getTrackColorPalette(),
                  this)),
#ifdef __STEM__
          m_stemLabelCompleter(make_parented<QCompleter>(kNIRecommendedStemLabels, this)),
          m_stemTabIndex(-1),
#endif
          m_widgetSizesFixed(false) {
    init();
}

void DlgTrackInfo::init() {
    setupUi(this);
    setWindowIcon(QIcon(MIXXX_ICON_PATH));

#ifdef __STEM__
    m_stemTabIndex = tabWidget->indexOf(tabStem);
#else
    tabWidget->setTabVisible(tabWidget->indexOf(tabStem), false);
#endif

    // Store tag edit widget pointers to allow focusing a specific widgets when
    // this is opened by double-clicking a WTrackProperty label.
    // Associate with property strings taken from library/dao/trackdao.h
    m_propertyWidgets.insert("artist", txtArtist);
    m_propertyWidgets.insert("title", txtTitle);
    m_propertyWidgets.insert("titleInfo", txtTitle);
    m_propertyWidgets.insert("album", txtAlbum);
    m_propertyWidgets.insert("album_artist", txtAlbumArtist);
    m_propertyWidgets.insert("composer", txtComposer);
    m_propertyWidgets.insert("genre", txtGenre);
    m_propertyWidgets.insert("year", txtYear);
    m_propertyWidgets.insert(kBpmPropertyName, spinBpm);
    m_propertyWidgets.insert("tracknumber", txtTrackNumber);
    m_propertyWidgets.insert("key", txtKey);
    m_propertyWidgets.insert("grouping", txtGrouping);
    m_propertyWidgets.insert("comment", txtComment);
    m_propertyWidgets.insert("color", btnColorPicker);

    coverLayout->insertWidget(0, m_pWCoverArtLabel.get());

    starsLayout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    starsLayout->setSpacing(0);
    starsLayout->setContentsMargins(0, 0, 0, 0);
    starsLayout->insertWidget(0, m_pWStarRating.get());
    // This is necessary to pass on mouseMove events to WStarRating
    m_pWStarRating->setMouseTracking(true);

    if (m_pTrackModel) {
        connect(btnNext,
                &QPushButton::clicked,
                this,
                &DlgTrackInfo::slotNextButton);
        connect(btnPrev,
                &QPushButton::clicked,
                this,
                &DlgTrackInfo::slotPrevButton);
    } else {
        btnNext->hide();
        btnPrev->hide();
    }

    // QDialog buttons
    connect(btnApply,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotApply);

    connect(btnOK,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotOk);

    connect(btnCancel,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotCancel);

    // BPM edit buttons
    connect(bpmHalve, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::Halve);
    });
    connect(bpmTwoThirds, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::TwoThirds);
    });
    connect(bpmThreeFourths, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::ThreeFourths);
    });
    connect(bpmFourFifths, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::FourFifths);
    });
    connect(bpmFiveFourths, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::FiveFourths);
    });
    connect(bpmFourThirds, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::FourThirds);
    });
    connect(bpmThreeHalves, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::ThreeHalves);
    });
    connect(bpmDouble, &QPushButton::clicked, this, [this] {
        slotBpmScale(mixxx::Beats::BpmScale::Double);
    });
    connect(bpmClear,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotBpmClear);

    connect(bpmLock,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotBpmLockClicked);

    connect(bpmConst,
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
            &QCheckBox::checkStateChanged,
#else
            &QCheckBox::stateChanged,
#endif
            this,
            &DlgTrackInfo::slotBpmConstChanged);

    connect(spinBpm,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this,
            &DlgTrackInfo::slotSpinBpmValueChanged);

    connect(txtKey,
            &QLineEdit::editingFinished,
            this,
            &DlgTrackInfo::slotKeyTextChanged);

    connect(spinTuning,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this,
            &DlgTrackInfo::slotTuningValueChanged);

    connect(bpmTap,
            &QPushButton::pressed,
            &m_tapFilter,
            &TapFilter::tap);
    connect(&m_tapFilter,
            &TapFilter::tapped,
            this,
            &DlgTrackInfo::slotBpmTap);

    // Metadata fields
    connect(txtTitle,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtTitle->setText(txtTitle->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setTitle(
                        txtTitle->text());
            });
    connect(txtArtist,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtArtist->setText(txtArtist->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setArtist(
                        txtArtist->text());
            });
    connect(txtAlbum,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtAlbum->setText(txtAlbum->text().trimmed());
                m_trackRecord.refMetadata().refAlbumInfo().setTitle(
                        txtAlbum->text());
            });
    connect(txtAlbumArtist,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtAlbumArtist->setText(txtAlbumArtist->text().trimmed());
                m_trackRecord.refMetadata().refAlbumInfo().setArtist(
                        txtAlbumArtist->text());
            });
    connect(txtGenre,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtGenre->setText(txtGenre->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setGenre(
                        txtGenre->text());
            });
    connect(txtComposer,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtComposer->setText(txtComposer->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setComposer(
                        txtComposer->text());
            });
    connect(txtGrouping,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtGrouping->setText(txtGrouping->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setGrouping(
                        txtGrouping->text());
            });
    connect(txtYear,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtYear->setText(txtYear->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setYear(
                        txtYear->text());
            });
    connect(txtTrackNumber,
            &QLineEdit::editingFinished,
            this,
            [this]() {
                txtTrackNumber->setText(txtTrackNumber->text().trimmed());
                m_trackRecord.refMetadata().refTrackInfo().setTrackNumber(
                        txtTrackNumber->text());
            });

    // Import and file browser buttons
    connect(btnImportMetadataFromFile,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotImportMetadataFromFile);

    connect(btnImportMetadataFromMusicBrainz,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotImportMetadataFromMusicBrainz);

    connect(btnOpenFileBrowser,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotOpenInFileBrowser);

    // Cover art
    CoverArtCache* pCache = CoverArtCache::instance();
    if (pCache) {
        connect(pCache,
                &CoverArtCache::coverFound,
                this,
                &DlgTrackInfo::slotCoverFound);
    }

    connect(m_pWCoverArtMenu,
            &WCoverArtMenu::coverInfoSelected,
            this,
            &DlgTrackInfo::slotCoverInfoSelected);

    connect(m_pWCoverArtMenu,
            &WCoverArtMenu::reloadCoverArt,
            this,
            &DlgTrackInfo::slotReloadCoverArt);

    connect(m_pWStarRating,
            &WStarRating::ratingChangeRequest,
            this,
            &DlgTrackInfo::slotRatingChanged);

    btnColorPicker->setStyle(QStyleFactory::create(QStringLiteral("fusion")));
    QMenu* pColorPickerMenu = new QMenu(this);
    pColorPickerMenu->addAction(m_pColorPicker);
    btnColorPicker->setMenu(pColorPickerMenu);

    connect(btnColorPicker,
            &QPushButton::clicked,
            this,
            &DlgTrackInfo::slotColorButtonClicked);

#ifdef __STEM__
    QPushButton* btnStemColorPickers[] = {btnFirstStemColorPicker,
            btnSecondStemColorPicker,
            btnThirdStemColorPicker,
            btnFourthStemColorPicker};
    QLineEdit* txtStemTitles[] = {txtFirstStemTitle,
            txtSecondStemTitle,
            txtThirdStemTitle,
            txtFourthStemTitle};

    m_stemLabelCompleter->setCaseSensitivity(Qt::CaseInsensitive);

    for (qsizetype stemIdx = 0; stemIdx < mixxx::kMaxSupportedStems; stemIdx++) {
        static_assert(mixxx::kMaxSupportedStems == std::size(btnStemColorPickers));
        static_assert(mixxx::kMaxSupportedStems == std::size(txtStemTitles));
        QPushButton* btnStemColorPicker = btnStemColorPickers[stemIdx];
        QLineEdit* txtStemTitle = txtStemTitles[stemIdx];
        const int stemWidgetHeight = std::max(
                btnStemColorPicker->sizeHint().height(),
                txtStemTitle->sizeHint().height());
        btnStemColorPicker->setFixedHeight(stemWidgetHeight);
        txtStemTitle->setFixedHeight(stemWidgetHeight);
        connect(btnStemColorPicker,
                &QPushButton::clicked,
                this,
                [this, btnStemColorPicker, stemIdx]() {
                    auto stemInfo = m_trackRecord.refMetadata().getStemInfo();
                    VERIFY_OR_DEBUG_ASSERT(stemInfo.has_value()) {
                        return;
                    }
                    auto color = QColorDialog::getColor(
                            (*stemInfo)[stemIdx].getColor(),
                            btnStemColorPicker,
                            tr("Choose a new color"));
                    if (color.isValid()) {
                        (*stemInfo)[stemIdx].setColor(color);
                        m_trackRecord.refMetadata().setStemInfo(std::move(stemInfo));
                        stemColorDialogSetColor(btnStemColorPicker,
                                mixxx::RgbColor::fromQColor(color));
                    }
                });

        txtStemTitle->setCompleter(m_stemLabelCompleter);
        connect(txtStemTitle,
                &QLineEdit::editingFinished,
                this,
                [this, txtStemTitle, stemIdx]() {
                    auto stemInfo = m_trackRecord.refMetadata().getStemInfo();
                    VERIFY_OR_DEBUG_ASSERT(stemInfo.has_value()) {
                        return;
                    }
                    if (txtStemTitle->text().isEmpty()) {
                        txtStemTitle->setText(QStringLiteral("InvalidStem_%1").arg(stemIdx + 1));
                    }
                    (*stemInfo)[stemIdx].setLabel(txtStemTitle->text());
                    m_trackRecord.refMetadata().setStemInfo(std::move(stemInfo));
                });
        m_propertyWidgets.insert(QStringLiteral("stem_%1").arg(stemIdx), txtStemTitle);
    }
#endif

    connect(m_pColorPicker.get(),
            &WColorPickerAction::colorPicked,
            this,
            [this](const mixxx::RgbColor::optional_t& newColor) {
                trackColorDialogSetColor(newColor);
                m_trackRecord.setColor(newColor);
            });
}

void DlgTrackInfo::slotApply() {
    saveTrack();
}

void DlgTrackInfo::slotOk() {
    saveTrack();
    accept();
}

void DlgTrackInfo::slotCancel() {
    reject();
}

void DlgTrackInfo::slotNextButton() {
    loadNextTrack();
}

void DlgTrackInfo::slotPrevButton() {
    loadPrevTrack();
}

void DlgTrackInfo::slotNextDlgTagFetcher() {
    loadNextTrack();
    // Do not load track back into DlgTagFetcher since
    // it will cause a reload of the same track.
}

void DlgTrackInfo::slotPrevDlgTagFetcher() {
    loadPrevTrack();
}

void DlgTrackInfo::loadNextTrack() {
    auto nextRow = m_currentTrackIndex.sibling(
            m_currentTrackIndex.row() + 1, m_currentTrackIndex.column());
    if (nextRow.isValid()) {
        loadTrack(nextRow);
        emit next();
    }
}

void DlgTrackInfo::loadPrevTrack() {
    QModelIndex prevRow = m_currentTrackIndex.sibling(
            m_currentTrackIndex.row() - 1, m_currentTrackIndex.column());
    if (prevRow.isValid()) {
        loadTrack(prevRow);
        emit previous();
    }
}

void DlgTrackInfo::updateFromTrack(const Track& track) {
    const QSignalBlocker signalBlocker(this);

    setWindowTitle(track.getInfo());

    // Cover art, file type and 'date added'
    replaceTrackRecord(
            track.getRecord(),
            track.getLocation());

    // paint the color selector and check the respective color picker button
    trackColorDialogSetColor(track.getColor());

    txtLocation->setText(QDir::toNativeSeparators(track.getLocation()));

    reloadTrackBeats(track);

    m_pWStarRating->slotSetRating(m_pLoadedTrack->getRating());

#ifdef __STEM__
    auto stemInfo = m_trackRecord.refMetadata().getStemInfo();
    if (!stemInfo) {
        if (mixxx::StemInfoImporter::hasStemAtom(track.getLocation()) ||
                !mixxx::StemInfoImporter::maybeStemFile(
                        track.getLocation(), true)) {
            tabWidget->setTabVisible(m_stemTabIndex, false);
            tabWidget->setTabEnabled(m_stemTabIndex, false);
            return;
        }
        // In case we have a a file that could be a STEM file (correct
        // extension, and stream topology) but is only missing tags, we create a
        // new empty tags, so Mixxx can be used to "finalise" NI stem creation
        stemInfo.emplace();
        m_trackRecord.refMetadata().setStemInfo(stemInfo);
    }
    tabWidget->setTabVisible(m_stemTabIndex, true);
    tabWidget->setTabEnabled(m_stemTabIndex, true);

    QPushButton* btnStemColorPickers[] = {btnFirstStemColorPicker,
            btnSecondStemColorPicker,
            btnThirdStemColorPicker,
            btnFourthStemColorPicker};
    QLineEdit* txtStemTitles[] = {txtFirstStemTitle,
            txtSecondStemTitle,
            txtThirdStemTitle,
            txtFourthStemTitle};

    for (qsizetype stemIdx = 0; stemIdx < mixxx::kMaxSupportedStems; stemIdx++) {
        static_assert(mixxx::kMaxSupportedStems == std::size(btnStemColorPickers));
        static_assert(mixxx::kMaxSupportedStems == std::size(txtStemTitles));
        QPushButton* btnStemColorPicker = btnStemColorPickers[stemIdx];
        QLineEdit* txtStemTitle = txtStemTitles[stemIdx];

        stemColorDialogSetColor(btnStemColorPicker,
                mixxx::RgbColor::fromQColor((*stemInfo)[stemIdx].getColor()));
        txtStemTitle->setText((*stemInfo)[stemIdx].getLabel());
    }
#endif
}

void DlgTrackInfo::replaceTrackRecord(
        mixxx::TrackRecord trackRecord,
        const QString& trackLocation) {
    // Signals are already blocked
    m_trackRecord = std::move(trackRecord);

    const auto coverInfo = CoverInfo(
            m_trackRecord.getCoverInfo(),
            trackLocation);
    m_pWCoverArtLabel->setCoverInfoAndPixmap(coverInfo, QPixmap());
    // Executed concurrently
    CoverArtCache::requestCover(this, coverInfo);

    // Non-editable fields
    txtType->setText(
            m_trackRecord.getFileType());
    txtDateAdded->setText(
            mixxx::displayLocalDateTime(
                    mixxx::localDateTimeFromUtc(
                            m_trackRecord.getDateAdded())));

    QFileInfo info(trackLocation);
    if (info.exists() && info.isFile()) {
        int size = info.size();
        QString sizeStr = QLocale().formattedDataSize(size, 1, QLocale::DataSizeSIFormat);
        txtFileSize->setText(sizeStr);
    }

    updateTrackMetadataFields();
}

void DlgTrackInfo::updateTrackMetadataFields() {
    const auto metadata = m_trackRecord.getMetadata();
    const auto trackInfo = metadata.getTrackInfo();
    const auto albumInfo = metadata.getAlbumInfo();
    const auto signalInfo = metadata.getStreamInfo().getSignalInfo();

    // Editable fields
    txtTitle->setText(trackInfo.getTitle());
    txtArtist->setText(trackInfo.getArtist());
    txtAlbum->setText(albumInfo.getTitle());
    txtAlbumArtist->setText(albumInfo.getArtist());
    txtGenre->setText(trackInfo.getGenre());
    txtComposer->setText(trackInfo.getComposer());
    txtGrouping->setText(trackInfo.getGrouping());
    txtYear->setText(trackInfo.getYear());
    txtTrackNumber->setText(trackInfo.getTrackNumber());
    txtComment->setPlainText(trackInfo.getComment());
    txtBpm->setText(trackInfo.getBpmText());
    displayKeyText();
    displayTuningFields();

    // Non-editable fields
    txtDuration->setText(
            metadata.getDurationText(mixxx::Duration::Precision::SECONDS));
    QString bitrate = metadata.getBitrateText();
    if (bitrate.isEmpty()) {
        txtBitrate->clear();
    } else {
        txtBitrate->setText(bitrate + QChar(' ') + mixxx::audio::Bitrate::unit());
    }
    txtReplayGain->setText(
            mixxx::ReplayGain::ratioToString(
                    trackInfo.getReplayGain().getRatio()));

    auto samplerate = signalInfo.getSampleRate();
    if (samplerate.isValid()) {
        txtSamplerate->setText(QString::number(samplerate.value()) + " Hz");
    } else {
        txtSamplerate->clear();
    }
}

void DlgTrackInfo::updateSpinBpmFromBeats() {
    auto bpmValue = mixxx::Bpm::kValueUndefined;
    if (m_pLoadedTrack && m_pBeatsClone) {
        const auto trackEndPosition = mixxx::audio::FramePos{
                m_pLoadedTrack->getDuration() * m_pBeatsClone->getSampleRate()};
        bpmValue = m_pBeatsClone
                           ->getBpmInRange(mixxx::audio::kStartFramePos,
                                   trackEndPosition)
                           .valueOr(mixxx::Bpm::kValueUndefined);
    }
    spinBpm->setValue(bpmValue);
}

/// Updates Lock button text and enables/disables all BPM editing controls based on m_bpmLocked.
void DlgTrackInfo::updateBpmEditControls() {
    bpmLock->setText(m_bpmLocked ? tr("Unlock BPM") : tr("Lock BPM"));

    bpmConst->setEnabled(!m_bpmLocked && m_trackHasBeatMap);
    spinBpm->setEnabled(!m_bpmLocked && !m_trackHasBeatMap);
    bpmTap->setEnabled(!m_bpmLocked && !m_trackHasBeatMap);
    bpmHalve->setEnabled(!m_bpmLocked);
    bpmTwoThirds->setEnabled(!m_bpmLocked);
    bpmThreeFourths->setEnabled(!m_bpmLocked);
    bpmFourFifths->setEnabled(!m_bpmLocked);
    bpmFiveFourths->setEnabled(!m_bpmLocked);
    bpmFourThirds->setEnabled(!m_bpmLocked);
    bpmThreeHalves->setEnabled(!m_bpmLocked);
    bpmDouble->setEnabled(!m_bpmLocked);
    bpmClear->setEnabled(!m_bpmLocked);
}

void DlgTrackInfo::reloadTrackBeats(const Track& track) {
    m_pBeatsClone = track.getBeats();
    updateSpinBpmFromBeats();
    updateBpmScaleButtonLabels();
    m_trackHasBeatMap = m_pBeatsClone && !m_pBeatsClone->hasConstantTempo();
    bpmConst->setChecked(!m_trackHasBeatMap);

    // Store the lock state from the track into the local staging variable.
    // This will only be written back to the track on Apply/OK.
    m_bpmLocked = track.isBpmLocked();

    updateBpmEditControls();
}

void DlgTrackInfo::loadTrackInternal(const TrackPointer& pTrack) {
    clear();

    if (!pTrack) {
        return;
    }

    m_pLoadedTrack = pTrack;

    updateFromTrack(*m_pLoadedTrack);
    m_pWCoverArtLabel->loadTrack(m_pLoadedTrack);

    // Listen to changed() so we don't need to listen to individual
    // signals such as cuesUpdates, coverArtUpdated(), etc.
    connect(pTrack.get(),
            &Track::changed,
            this,
            &DlgTrackInfo::slotTrackChanged);
}

void DlgTrackInfo::loadTrack(TrackPointer pTrack) {
    VERIFY_OR_DEBUG_ASSERT(!m_pTrackModel) {
        return;
    }
    loadTrackInternal(pTrack);
    if (m_pDlgTagFetcher && m_pDlgTagFetcher->isVisible()) {
        m_pDlgTagFetcher->loadTrack(m_pLoadedTrack);
    }
}

void DlgTrackInfo::loadTrack(const QModelIndex& index) {
    VERIFY_OR_DEBUG_ASSERT(m_pTrackModel) {
        return;
    }
    TrackPointer pTrack = m_pTrackModel->getTrack(index);
    VERIFY_OR_DEBUG_ASSERT(pTrack) {
        return;
    }
    m_currentTrackIndex = index;
    loadTrackInternal(pTrack);
    if (m_pDlgTagFetcher && m_pDlgTagFetcher->isVisible()) {
        m_pDlgTagFetcher->loadTrack(m_currentTrackIndex);
    }
}

void DlgTrackInfo::focusField(const QString& property) {
    if (property.isEmpty()) {
        return;
    }
    auto it = m_propertyWidgets.constFind(property);
    if (it != m_propertyWidgets.constEnd()) {
        if (property == kBpmPropertyName) {
            // If we shall focus the BPM spinbox, switch to BPM tab
            tabWidget->setCurrentIndex(tabWidget->indexOf(tabBPM));
#ifdef __STEM__
        } else if (property.startsWith("stem_")) {
            // If we shall focus a stem textbox, switch to stem tab
            tabWidget->setCurrentIndex(tabWidget->indexOf(tabStem));
#endif
        }
        it.value()->setFocus();
    }
}

void DlgTrackInfo::slotCoverFound(
        const QObject* pRequester,
        const CoverInfo& coverInfo,
        const QPixmap& pixmap) {
    if (pRequester == this &&
            m_pLoadedTrack &&
            m_pLoadedTrack->getLocation() == coverInfo.trackLocation) {
        m_trackRecord.setCoverInfo(coverInfo);
        m_pWCoverArtLabel->setCoverInfoAndPixmap(coverInfo, pixmap);
    }
}

void DlgTrackInfo::slotReloadCoverArt() {
    VERIFY_OR_DEBUG_ASSERT(m_pLoadedTrack) {
        return;
    }
    slotCoverInfoSelected(
            CoverInfoGuesser().guessCoverInfoForTrack(
                    m_pLoadedTrack));
}

void DlgTrackInfo::slotCoverInfoSelected(const CoverInfoRelative& coverInfo) {
    qDebug() << "DlgTrackInfo::slotCoverInfoSelected" << coverInfo;
    VERIFY_OR_DEBUG_ASSERT(m_pLoadedTrack) {
        return;
    }
    m_trackRecord.setCoverInfo(coverInfo);
    CoverArtCache::requestCover(this, CoverInfo(coverInfo, m_pLoadedTrack->getLocation()));
}

void DlgTrackInfo::slotOpenInFileBrowser() {
    if (!m_pLoadedTrack) {
        return;
    }
    mixxx::DesktopHelper::openInFileBrowser(QStringList(m_pLoadedTrack->getLocation()));
}

void DlgTrackInfo::slotColorButtonClicked() {
    if (!m_pLoadedTrack) {
        return;
    }
    btnColorPicker->showMenu();
}

void DlgTrackInfo::trackColorDialogSetColor(const mixxx::RgbColor::optional_t& newColor) {
    m_pColorPicker->setSelectedColor(newColor);
    btnColorPicker->menu()->close();

    if (newColor) {
        btnColorPicker->setText("");
        const QColor ccolor = mixxx::RgbColor::toQColor(newColor);
        const QString styleSheet =
                QStringLiteral(
                        "QPushButton { background-color: %1; color: %2; }")
                        .arg(ccolor.name(QColor::HexRgb),
                                Color::isDimColor(ccolor)
                                        ? "white"
                                        : "black");
        btnColorPicker->setStyleSheet(styleSheet);
    } else { // no color
        btnColorPicker->setText(tr("(no color)"));
        // clear custom stylesheet, i.e. restore Fusion style,
        btnColorPicker->setStyleSheet("");
    }
}

#ifdef __STEM__
void DlgTrackInfo::stemColorDialogSetColor(QPushButton* btnStemColorPicker,
        const mixxx::RgbColor::optional_t& newColor) {
    if (newColor) {
        btnStemColorPicker->setObjectName("StemColorPicker");
        btnStemColorPicker->setText("");
        const QColor ccolor = mixxx::RgbColor::toQColor(newColor);
        const QString styleSheet =
                QStringLiteral(
                        "QPushButton#StemColorPicker { background-color: %1; color: %2; }")
                        .arg(ccolor.name(QColor::HexRgb),
                                Color::isDimColor(ccolor)
                                        ? "white"
                                        : "black");
        btnStemColorPicker->setStyleSheet(styleSheet);
    } else { // no color
        btnStemColorPicker->setText(tr("(no color)"));
        // clear custom stylesheet, i.e. restore Fusion style,
        btnStemColorPicker->setStyleSheet("");
    }
}
#endif

void DlgTrackInfo::saveTrack() {
    if (!m_pLoadedTrack) {
        return;
    }

    // In case Apply is triggered by hotkey AND a QLineEdit with pending changes
    // is focused AND the user did not hit Enter to finish editing,
    // the content of that focused line edit would be reset to the last confirmed state.
    // This hack makes a focused QLineEdit emit editingFinished() (clearFocus()
    // implicitly emits a focusOutEvent()
    if (this == QApplication::activeWindow()) {
        auto* pFocusWidget = QApplication::focusWidget();
        if (pFocusWidget) {
            pFocusWidget->clearFocus();
            pFocusWidget->setFocus();
        }
    }

    // Special case handling for the comment field that is not
    // updated by the editingFinished signal.
    m_trackRecord.refMetadata().refTrackInfo().setComment(txtComment->toPlainText());

    // First, disconnect the track changed signal. Otherwise we signal ourselves
    // and repopulate all these fields.
    const QSignalBlocker signalBlocker(this);
    // If the user is editing the bpm or key and hits enter to close DlgTrackInfo,
    // the editingFinished signal will not fire in time. Invoke the connected
    // handlers manually to capture any changes. If the bpm or key was unchanged
    // or invalid then the change will be ignored/rejected.
    slotSpinBpmValueChanged(spinBpm->value());
    updateKeyText();

    slotTuningValueChanged(spinTuning->value());
    m_trackRecord.setBpmLocked(m_bpmLocked);

    // Update the cached track
    //
    // If replaceRecord() returns true then both m_trackRecord and m_pBeatsClone
    // will be updated by the subsequent Track::changed() signal to keep them
    // synchronized with the track. Otherwise the track has not been modified and
    // both members must remain valid. Do not use std::move() for passing arguments!
    // Else triggering apply twice in quick succession might clear the metadata.
    m_pLoadedTrack->replaceRecord(m_trackRecord, m_pBeatsClone);
}

void DlgTrackInfo::clear() {
    const QSignalBlocker signalBlocker(this);

    setWindowTitle(QString());

    if (m_pLoadedTrack) {
        disconnect(m_pLoadedTrack.get(),
                &Track::changed,
                this,
                &DlgTrackInfo::slotTrackChanged);
        m_pLoadedTrack.reset();
    }

    resetTrackRecord();

    m_pBeatsClone.reset();
    m_bpmLocked = false;
    updateSpinBpmFromBeats();

    txtLocation->setText("");

    m_pWStarRating->slotSetRating(0);
}

void DlgTrackInfo::slotBpmScale(mixxx::Beats::BpmScale bpmScale) {
    if (!m_pBeatsClone) {
        return;
    }
    const auto scaledBeats = m_pBeatsClone->tryScale(bpmScale);
    if (scaledBeats) {
        m_pBeatsClone = *scaledBeats;
        updateSpinBpmFromBeats();
        updateBpmScaleButtonLabels();
    }
}

void DlgTrackInfo::updateBpmScaleButtonLabels() {
    // Get current BPM from the spinbox
    const double bpm = spinBpm->value();

    auto formatLabel = [bpm](const QString& baseLabel, double scale) -> QString {
        if (bpm <= 0) {
            return baseLabel;
        }
        const double scaledBpm = bpm * scale;
        QLocale loc;
        QString scaledBpmStr = loc.toString(scaledBpm, 'f', 2);
        while (scaledBpmStr.endsWith('0')) {
            scaledBpmStr.chop(1);
        }
        if (scaledBpmStr.endsWith(loc.decimalPoint())) {
            scaledBpmStr.chop(1);
        }
        return QStringLiteral("%1 | %2 BPM").arg(baseLabel, scaledBpmStr);
    };

    bpmHalve->setText(formatLabel(tr("1/2 BPM"), 0.5));
    bpmTwoThirds->setText(formatLabel(tr("2/3 BPM"), 2.0 / 3.0));
    bpmThreeFourths->setText(formatLabel(tr("3/4 BPM"), 3.0 / 4.0));
    bpmFourFifths->setText(formatLabel(tr("4/5 BPM"), 4.0 / 5.0));
    bpmFiveFourths->setText(formatLabel(tr("5/4 BPM"), 5.0 / 4.0));
    bpmFourThirds->setText(formatLabel(tr("4/3 BPM"), 4.0 / 3.0));
    bpmThreeHalves->setText(formatLabel(tr("3/2 BPM"), 3.0 / 2.0));
    bpmDouble->setText(formatLabel(tr("2x BPM"), 2.0));
}

void DlgTrackInfo::slotBpmClear() {
    m_pBeatsClone.reset();
    updateSpinBpmFromBeats();
    updateBpmScaleButtonLabels();

    bpmConst->setChecked(true);
    bpmConst->setEnabled(m_trackHasBeatMap);
    spinBpm->setEnabled(true);
    bpmTap->setEnabled(true);
}

void DlgTrackInfo::slotBpmLockClicked() {
    if (!m_pLoadedTrack) {
        return;
    }
    m_bpmLocked = !m_bpmLocked;
    updateBpmEditControls();
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
void DlgTrackInfo::slotBpmConstChanged(Qt::CheckState state) {
#else
void DlgTrackInfo::slotBpmConstChanged(int state) {
#endif
    if (state == Qt::Unchecked) {
        // try to reload BeatMap from the Track
        reloadTrackBeats(*m_pLoadedTrack);
        return;
    }
    spinBpm->setEnabled(true);
    bpmTap->setEnabled(true);
    slotSpinBpmValueChanged(spinBpm->value());
}

void DlgTrackInfo::slotBpmTap(double averageLength, int) {
    if (averageLength == 0) {
        return;
    }
    auto averageBpm = mixxx::Bpm(60.0 * 1000.0 / averageLength);
    averageBpm = BeatUtils::roundBpmWithinRange(averageBpm - kBpmTabRounding,
            averageBpm,
            averageBpm + kBpmTabRounding);
    if (averageBpm != m_lastTapedBpm) {
        m_lastTapedBpm = averageBpm;
        spinBpm->setValue(averageBpm.valueOr(mixxx::Bpm::kValueUndefined));
    }
}

void DlgTrackInfo::slotSpinBpmValueChanged(double value) {
    const auto bpm = mixxx::Bpm(value);
    if (!bpm.isValid()) {
        m_pBeatsClone.reset();
        return;
    }

    if (m_pLoadedTrack) {
        if (m_pBeatsClone) {
            const auto trackEndPosition = mixxx::audio::FramePos{
                    m_pLoadedTrack->getDuration() * m_pBeatsClone->getSampleRate()};
            const mixxx::Bpm oldBpm = m_pBeatsClone->getBpmInRange(
                    mixxx::audio::kStartFramePos, trackEndPosition);
            if (oldBpm == bpm) {
                return;
            }
            m_pBeatsClone = m_pBeatsClone->trySetBpm(bpm).value_or(m_pBeatsClone);
        } else {
            mixxx::audio::FramePos cuePosition = m_pLoadedTrack->getMainCuePosition();
            // This should never happen, but we cannot be sure
            VERIFY_OR_DEBUG_ASSERT(cuePosition.isValid()) {
                cuePosition = mixxx::audio::kStartFramePos;
            }
            m_pBeatsClone = mixxx::Beats::fromConstTempo(
                    m_pLoadedTrack->getSampleRate(),
                    // Cue positions might be fractional, i.e. not on frame boundaries!
                    cuePosition.toNearestFrameBoundary(),
                    bpm);
        }
    }

    updateSpinBpmFromBeats();
    updateBpmScaleButtonLabels();
}

void DlgTrackInfo::updateKeyText() {
    const auto keyText = txtKey->text();
    m_trackRecord.updateGlobalKeyNormalizeText(
            keyText,
            mixxx::track::io::key::USER);
    displayKeyText();
}

void DlgTrackInfo::displayKeyText() {
    const QString keyText = KeyUtils::keyToString(m_trackRecord.getKeys().getGlobalKey());
    txtKey->setText(keyText);
}

void DlgTrackInfo::displayTuningFields() {
    const double tuningHz =
            m_trackRecord.getKeys().getGlobalTuningFrequencyHz();
    const QSignalBlocker blocker(spinTuning);
    if (tuningHz > 0.0) {
        // Block signals to avoid triggering slotTuningValueChanged
        // while we are just loading data into the widget.
        spinTuning->setValue(tuningHz);

        const double cents = kCentsPerOctave *
                std::log2(tuningHz / kStandardTuningHz);
        const int centsRounded = static_cast<int>(std::lround(cents));
        const QString offsetText = centsRounded >= 0
                ? QStringLiteral("+%1 ct").arg(centsRounded)
                : QStringLiteral("%1 ct").arg(centsRounded);
        txtTuningCents->setText(offsetText);
    } else {
        // No tuning data: set to minimum (triggers specialValueText = blank)
        spinTuning->setValue(spinTuning->minimum());
        txtTuningCents->clear();
    }
}

void DlgTrackInfo::slotTuningValueChanged(double value) {
    // Store the user-entered Hz value in the Keys protobuf
    Keys keys = m_trackRecord.getKeys();
    if (value <= spinTuning->minimum()) {
        // Special value (minimum) means "no tuning set" — store 0 Hz
        keys.setGlobalTuningFrequencyHz(0.0);
        m_trackRecord.setKeys(std::move(keys));
        txtTuningCents->clear();
        return;
    }

    keys.setGlobalTuningFrequencyHz(value);
    m_trackRecord.setKeys(std::move(keys));

    // Update the cents offset label so the user gets immediate feedback
    const double cents = kCentsPerOctave *
            std::log2(value / kStandardTuningHz);
    const int centsRounded = static_cast<int>(std::lround(cents));
    const QString offsetText = centsRounded >= 0
            ? QStringLiteral("+%1 ct").arg(centsRounded)
            : QStringLiteral("%1 ct").arg(centsRounded);
    txtTuningCents->setText(offsetText);
}

void DlgTrackInfo::slotKeyTextChanged() {
    updateKeyText();
}

void DlgTrackInfo::slotRatingChanged(int rating) {
    if (!m_pLoadedTrack) {
        return;
    }
    if (m_trackRecord.isValidRating(rating) &&
            rating != m_trackRecord.getRating()) {
        m_pWStarRating->slotSetRating(rating);
        m_trackRecord.setRating(rating);
    }
}

void DlgTrackInfo::slotImportMetadataFromFile() {
    if (!m_pLoadedTrack) {
        return;
    }

    // Initialize the metadata with the current metadata to avoid
    // losing existing metadata or to lose the beat grid by replacing
    // it with a default grid created from an imprecise BPM.
    // See also: https://github.com/mixxxdj/mixxx/issues/10420
    // In addition we need to preserve all other track properties
    // that are stored in TrackRecord, which serves as the underlying
    // model for this dialog.
    mixxx::TrackRecord trackRecord = m_pLoadedTrack->getRecord();
    mixxx::TrackMetadata trackMetadata = trackRecord.getMetadata();

    const auto resetMissingTagMetadata =
            m_pUserSettings->getValue<bool>(
                    mixxx::library::prefs::
                            kResetMissingTagMetadataOnImportConfigKey);

    constexpr QImage* pNoCoverImport = nullptr;

    const auto importTrackMetadata = [&](mixxx::TrackMetadata* metadata) {
        return SoundSourceProxy(m_pLoadedTrack)
                .importTrackMetadataAndCoverImage(
                        metadata,
                        pNoCoverImport,
                        resetMissingTagMetadata);
    };

    const auto [importResult, sourceSynchronizedAt] =
            importTrackMetadata(&trackMetadata);

    if (importResult != mixxx::MetadataSource::ImportResult::Succeeded) {
        return;
    }

    const mixxx::FileInfo fileInfo = m_pLoadedTrack->getFileInfo();

    trackRecord.replaceMetadataFromSource(
            std::move(trackMetadata),
            sourceSynchronizedAt);

    QString importedKeyText =
            trackRecord.getMetadata().getTrackInfo().getKeyText();

    {
        Keys newKeys = KeyFactory::makeBasicKeysKeepText(
                importedKeyText,
                mixxx::track::io::key::FILE_METADATA);

        if (newKeys.getGlobalKey() != mixxx::track::io::key::INVALID &&
                trackRecord.getKeys().getGlobalKeyText() !=
                        importedKeyText) {
            // Only replace the keys with a single new key if valid and different.
            // Otherwise preserve existing array of keys for different positions.
            trackRecord.setKeys(std::move(newKeys));
        }
    }

    replaceTrackRecord(std::move(trackRecord), fileInfo.location());
}

void DlgTrackInfo::slotTrackChanged(TrackId trackId) {
    if (m_pLoadedTrack &&
            m_pLoadedTrack->getId() == trackId) {
        updateFromTrack(*m_pLoadedTrack);
    }
}

void DlgTrackInfo::slotImportMetadataFromMusicBrainz() {
    if (!m_pDlgTagFetcher) {
        m_pDlgTagFetcher = std::make_unique<DlgTagFetcher>(
                m_pUserSettings, m_pTrackModel);
        connect(m_pDlgTagFetcher.get(),
                &QDialog::finished,
                this,
                [this]() {
                    if (m_pDlgTagFetcher.get() == sender()) {
                        m_pDlgTagFetcher.release()->deleteLater();
                    }
                });
        if (m_pTrackModel) {
            connect(m_pDlgTagFetcher.get(),
                    &DlgTagFetcher::next,
                    this,
                    &DlgTrackInfo::slotNextDlgTagFetcher);

            connect(m_pDlgTagFetcher.get(),
                    &DlgTagFetcher::previous,
                    this,
                    &DlgTrackInfo::slotPrevDlgTagFetcher);
        }
    }
    if (m_pTrackModel) {
        DEBUG_ASSERT(m_currentTrackIndex.isValid());
        m_pDlgTagFetcher->loadTrack(m_currentTrackIndex);
    } else {
        DEBUG_ASSERT(m_pLoadedTrack);
        m_pDlgTagFetcher->loadTrack(m_pLoadedTrack);
    }
    m_pDlgTagFetcher->show();
}
void DlgTrackInfo::showEvent(QShowEvent* pEvent) {
    QDialog::showEvent(pEvent);
    adjustWidgetSizes();
    maybeMakeDialogScrollable();
}

void DlgTrackInfo::resizeEvent(QResizeEvent* pEvent) {
    QDialog::resizeEvent(pEvent);
    adjustWidgetSizes();
}

void DlgTrackInfo::adjustWidgetSizes() {
    if (!isVisible()) {
        // Likely one of the resize events before show().
        // Widgets don't have their final size, yet, so it
        // makes no sense to resize the cover label.
        return;
    }

    if (m_widgetSizesFixed) {
        return;
    }
    // Set this now to avoid re-entrance on multiple resize events in quick succession
    m_widgetSizesFixed = true;

    // Set a maximum size on the cover label so it can use the available space
    // but doesn't force-expand the dialog.
    // The cover label spans across three tag rows and the two rightmost columns.
    // Unfortunately we can't read row/column sizes directly, so we use the widgets.
    int contHeight = txtTitle->height() + txtArtist->height() + txtAlbum->height();
    int vSpacing = tags_layout->verticalSpacing();
    int totalHeight = vSpacing * 2 + contHeight;

    int contWidth = lblYear->width() + txtYear->width();
    int hSpacing = tags_layout->horizontalSpacing();
    int totalWidth = contWidth + hSpacing;

    m_pWCoverArtLabel->setMaxSize(QSize(totalWidth, totalHeight));

    // Also clamp height of the cover's parent widget. Keeping its height minimal
    // can't be accomplished with QSizePolicies alone unfortunately.
    coverWidget->setFixedHeight(totalHeight);

    // Set fixed height on stars widget so it doesn't make the adjacent
    // txtAlbumArtist expand vertically
    m_pWStarRating->setFixedHeight(txtAlbumArtist->height());

    // Set the minimum height for the Comment editor to at least 3 line. Let's
    // use the triple the height of a QLineEdit because they are sized correctly.
    // The editor can expand vertically when the dialog is resized.
    txtComment->setMinimumHeight(txtTrackNumber->geometry().height() * 3);
}

void DlgTrackInfo::maybeMakeDialogScrollable() {
    // If the dialog doesn't fit the screen (with some margin), make it scrollable
    // by putting the Summary tab inside a QScrollArea (plus some magic);
    const QScreen* const pScreen = screen();
    QRect screenAvailableGeometry;
    VERIFY_OR_DEBUG_ASSERT(pScreen) {
        qWarning() << "Assuming screen size of 800x600px.";
        screenAvailableGeometry = QRect(0, 0, 800, 600);
    }
    else {
        screenAvailableGeometry = pScreen->availableGeometry();
    }

    const QRect geometry = frameGeometry();
    int currHeight = geometry.height();
    int top = geometry.top();
#ifndef __WINDOWS__
    // On Linux, when the window is shown for the first time by the window manager,
    // Qt doesn't have information about the frame size, so the offset is zero.
    // As such, the first time it opens the window does not include the offset.
    // Assume window decoration is 30 px tall, the frame is 2 px wide and some margin.
    // Even for taller decoration, this kind of works since the Cancel|Reset|Okay buttons
    // would still be partly visible.
    // FIXME: we could also assume the window decoration is about as tall as
    // those button and simply subtract btnCancel->height().
    constexpr int kDecorationHeight = 50;
    currHeight += kDecorationHeight;
    top -= kDecorationHeight;
#endif

    if (currHeight > screenAvailableGeometry.height()) {
        int origWidth = frameGeometry().width();
        parented_ptr<QScrollArea> pScrollArea = make_parented<QScrollArea>(tabWidget);
        pScrollArea->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContentsOnFirstShow);

        // Store the Summary tab's title before we (implicitly) remove its tab via
        // QScrollArea::setWidget().
        const QString summaryTitle = tabWidget->tabText(tabWidget->indexOf(tabSummary));
        pScrollArea->setWidget(tabSummary);

        // With true, adjustSize() avoids the horizontal scrollbar, but the comment
        // editor will grow taller than necessary (~5 lines).
        // With false, the comment editor will be small (~2 lines), but adjustSize()
        // won't avoid the horizontal scrollbar, even when we use the Summary tab's
        // width for the QScrollArea's minimum width.
        pScrollArea->setWidgetResizable(true);

        // Some settings to get the same look as the regular layout/view:
        // By default, the QScrollArea would use another palette. Disable that.
        pScrollArea->viewport()->setAutoFillBackground(false);
        pScrollArea->widget()->setAutoFillBackground(false);
        // Also don't draw an extra border
        pScrollArea->setFrameStyle(QFrame::NoFrame);
        // Now the scrollbar doesn't have borders anymore (it relied on those of
        // the QScrollArea it seems), but the borders of tabSummary do the trick.

        // This doesn't hurt either, though the scrollbar still stands out
        // a tiny bit at the top:
        // set margins to 0 before computing the size hint so the minimum
        // width below is based on the content's preferred size, not default
        // margins.
        pScrollArea->setContentsMargins(0, 0, 0, 0);
        tabSummary->setContentsMargins(0, 0, 0, 0);

        // Expand the QScrollArea so that we don't need the horizontal scrollbar.
        // Use the size hint (preferred width) instead of the current width,
        // because with long translations (e.g. French) the current width may
        // be too narrow for the content to fit without a horizontal scrollbar.
        pScrollArea->setMinimumWidth(tabSummary->sizeHint().width());

        // Move the Summary tab into the QScrollArea
        tabWidget->removeTab(tabWidget->indexOf(tabSummary));
        tabWidget->insertTab(0, pScrollArea.get(), summaryTitle);
        tabWidget->setCurrentIndex(0);

        // For some reason the reparenting removes the size adjustment we applied
        // to txtComment in adjustWidgetSizes(). Let's set a fixed...
        txtComment->setFixedHeight(txtTrackNumber->geometry().height() * 3);

        // Note: with this alone the dialog would be much smaller than necessary.
        // Without this the dialog would fit the screen exactly, but some parts
        // may still be occluded by taskbar or other (system) toolbars.
        // Also, for some setGeometry() would not trigger a resize event, even
        // though the dialog is reported to be visible. (noticed on Linux)
        adjustSize();

        // Now expand vertically to available screen height.
        // And show horizontally centered (Note: for some reason frameGeometry().left()
        // would not work reliably after adjustSize(), dialog would be moved to left side.
        // Use the dialog's width after adjustSize() which accounts for the scroll
        // area's minimum width (incl. long translations), but don't make it smaller
        // than the original width and cap it at the available screen width.
        int newWidth = math_min(
                math_max(origWidth, frameGeometry().width()),
                screenAvailableGeometry.width());
        int newX = screenAvailableGeometry.left() +
                screenAvailableGeometry.width() / 2 -
                newWidth / 2;
        int optHeight = screenAvailableGeometry.height();
#ifndef __WINDOWS__
        optHeight -= kDecorationHeight;
#endif
        setGeometry(
                newX,
                screenAvailableGeometry.top(),
                newWidth,
                optHeight);
    } else if (geometry.bottom() > screenAvailableGeometry.bottom()) {
        // Dialog fits the available space but is positioned too low and buttons
        // are (partially) occluded by the taskbar
        // Move it up.
        int overlap = geometry.bottom() - screenAvailableGeometry.bottom();
        move(geometry.x(), top - overlap);
    }
}
