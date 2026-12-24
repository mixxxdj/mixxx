#pragma once
#include <qtmetamacros.h>

#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>
#include <memory>
#include <type_traits>

#include "engine/controls/cuecontrol.h"
#include "engine/controls/ratecontrol.h"
#include "engine/defs_keylock.h"
#include "engine/sync/enginesync.h"
#include "mixer/basetrackplayer.h"
#include "preferences/constants.h"
#include "preferences/interface.h"
#include "preferences/usersettings.h"
#include "qml/qmlconfigproxybase.h"
#include "qml/qmlwaveformdisplay.h"

class ControlObject;

#define PROPERTY_DECL_ACCESSOR(TYPE, NAME)                              \
  public:                                                               \
    TYPE NAME() const;                                                  \
    void set_##NAME(                                                    \
            std::conditional_t<(sizeof(TYPE) <= 16), TYPE, const TYPE&> \
                    value);

namespace mixxx {
namespace qml {

// The following typedefs are used to prevent clazy warnings
typedef QmlWaveformDisplay::Type QmlWaveformDisplayType;
typedef QmlWaveformDisplay::Options QmlWaveformDisplayOptions;

class QmlConfigProxy : public QmlConfigProxyBase {
    Q_OBJECT
    QML_NAMED_ELEMENT(Config)
    QML_SINGLETON

    // Preference settings
    Q_PROPERTY(mixxx::preferences::MultiSamplingMode multiSamplingLevel READ
                    multiSamplingLevel WRITE set_multiSamplingLevel NOTIFY
                            multiSamplingLevelChanged);
    Q_PROPERTY(bool useAcceleration READ useAcceleration WRITE
                    set_useAcceleration NOTIFY useAccelerationChanged);

    // Waveform group
    Q_PROPERTY(bool waveformZoomSynchronization READ waveformZoomSynchronization
                    WRITE set_waveformZoomSynchronization NOTIFY
                            waveformZoomSynchronizationChanged);
    Q_PROPERTY(bool waveformOverviewNormalized READ waveformOverviewNormalized
                    WRITE set_waveformOverviewNormalized NOTIFY
                            waveformOverviewNormalizedChanged);
    Q_PROPERTY(int waveformOverviewType READ waveformOverviewType WRITE
                    set_waveformOverviewType NOTIFY waveformOverviewTypeChanged);
    Q_PROPERTY(bool waveformOverviewStereo READ waveformOverviewStereo WRITE
                    set_waveformOverviewStereo NOTIFY waveformOverviewStereoChanged);
    Q_PROPERTY(bool waveformOverviewMinuteMarkers READ
                    waveformOverviewMinuteMarkers WRITE
                            set_waveformOverviewMinuteMarkers NOTIFY
                                    waveformOverviewMinuteMarkersChanged);
    // 1..10
    Q_PROPERTY(double waveformDefaultZoom READ waveformDefaultZoom WRITE
                    set_waveformDefaultZoom NOTIFY waveformDefaultZoomChanged);
    // [0..1]
    Q_PROPERTY(double waveformPlayMarkerPosition READ waveformPlayMarkerPosition
                    WRITE set_waveformPlayMarkerPosition NOTIFY
                            waveformPlayMarkerPositionChanged);
    Q_PROPERTY(bool waveformEnabled READ waveformEnabled WRITE set_waveformEnabled
                    NOTIFY waveformEnabledChanged);
    Q_PROPERTY(int waveformFrameRate READ waveformFrameRate WRITE
                    set_waveformFrameRate NOTIFY waveformFrameRateChanged);
    Q_PROPERTY(bool waveformUntilMarkShowBeats READ waveformUntilMarkShowBeats
                    WRITE set_waveformUntilMarkShowBeats NOTIFY
                            waveformUntilMarkShowBeatsChanged);
    Q_PROPERTY(bool waveformUntilMarkShowTime READ waveformUntilMarkShowTime
                    WRITE set_waveformUntilMarkShowTime NOTIFY
                            waveformUntilMarkShowTimeChanged);
    // {1,2,3}, Qt::AlignTop, Qt::AlignVCenter, Qt::AlignBottom
    Q_PROPERTY(double waveformUntilMarkAlign READ waveformUntilMarkAlign WRITE
                    set_waveformUntilMarkAlign NOTIFY
                            waveformUntilMarkAlignChanged);
    Q_PROPERTY(int waveformUntilMarkTextPointSize READ
                    waveformUntilMarkTextPointSize WRITE
                            set_waveformUntilMarkTextPointSize NOTIFY
                                    waveformUntilMarkTextPointSizeChanged);
    // Fraction of the waveform viewer height available for until-mark text.
    Q_PROPERTY(double waveformUntilMarkTextHeightLimit READ
                    waveformUntilMarkTextHeightLimit WRITE
                            set_waveformUntilMarkTextHeightLimit NOTIFY
                                    waveformUntilMarkTextHeightLimitChanged);
    // [0..1..]
    Q_PROPERTY(double waveformVisualGainAll READ waveformVisualGainAll WRITE
                    set_waveformVisualGainAll NOTIFY
                            waveformVisualGainAllChanged);
    // [0..1..]
    Q_PROPERTY(double waveformVisualGainLow READ waveformVisualGainLow WRITE
                    set_waveformVisualGainLow NOTIFY
                            waveformVisualGainLowChanged);
    // [0..1..]
    Q_PROPERTY(double waveformVisualGainMedium READ waveformVisualGainMedium
                    WRITE set_waveformVisualGainMedium NOTIFY
                            waveformVisualGainMediumChanged);
    // [0..1..]
    Q_PROPERTY(double waveformVisualGainHigh READ waveformVisualGainHigh WRITE
                    set_waveformVisualGainHigh NOTIFY
                            waveformVisualGainHighChanged);
    // Seconds
    Q_PROPERTY(
            int waveformEndOfTrackWarningTime READ waveformEndOfTrackWarningTime
                    WRITE set_waveformEndOfTrackWarningTime NOTIFY
                            waveformEndOfTrackWarningTimeChanged);
    Q_PROPERTY(QmlWaveformDisplayType waveformType READ waveformType WRITE
                    set_waveformType NOTIFY waveformTypeChanged);
    Q_PROPERTY(QmlWaveformDisplayOptions waveformOptions READ waveformOptions
                    WRITE set_waveformOptions NOTIFY waveformOptionsChanged);
    // Percent, 0..100
    Q_PROPERTY(double waveformBeatGridAlpha READ waveformBeatGridAlpha WRITE
                    set_waveformBeatGridAlpha NOTIFY
                            waveformBeatGridAlphaChanged);
    Q_PROPERTY(double waveformStemOpacity READ waveformStemOpacity WRITE
                    set_waveformStemOpacity NOTIFY waveformStemOpacityChanged);
    Q_PROPERTY(double waveformStemOutlineOpacity READ waveformStemOutlineOpacity
                    WRITE set_waveformStemOutlineOpacity NOTIFY
                            waveformStemOutlineOpacityChanged);
    Q_PROPERTY(bool waveformStemReorderOnChange READ
                    waveformStemReorderOnChange WRITE
                            set_waveformStemReorderOnChange NOTIFY
                                    waveformStemReorderOnChangeChanged);
    Q_PROPERTY(bool waveformStemSplitTracks READ waveformStemSplitTracks WRITE
                    set_waveformStemSplitTracks NOTIFY
                            waveformStemSplitTracksChanged);
    // [AI-generated by Claude — start]
    // [Waveform],SignalShader: "off", "default" (the standard packages of the
    // types) or the name of a package.
    Q_PROPERTY(QString waveformShader READ waveformShader WRITE set_waveformShader
                    NOTIFY waveformShaderChanged);
    // The shader selections besides "off": "default", then the names of the
    // packages besides the standard looks; empty without OpenGL.
    Q_PROPERTY(QStringList waveformShaders READ waveformShaders NOTIFY waveformShadersChanged);
    // [AI-generated by Claude — end]
    Q_PROPERTY(bool waveformCachingEnabled READ waveformCachingEnabled WRITE
                    set_waveformCachingEnabled NOTIFY waveformCachingEnabledChanged);
    Q_PROPERTY(bool waveformGenerationWithAnalysisEnabled READ
                    waveformGenerationWithAnalysisEnabled WRITE
                            set_waveformGenerationWithAnalysisEnabled NOTIFY
                                    waveformGenerationWithAnalysisEnabledChanged);
    Q_PROPERTY(double waveformAverageFrameRate READ waveformAverageFrameRate
                    NOTIFY waveformAverageFrameRateChanged);

    // Library group
    Q_PROPERTY(mixxx::preferences::Tooltips libraryTooltips READ libraryTooltips
                    WRITE set_libraryTooltips NOTIFY libraryTooltipsChanged);
    Q_PROPERTY(mixxx::preferences::ScreenSaver libraryInhibitScreensaver READ
                    libraryInhibitScreensaver WRITE
                            set_libraryInhibitScreensaver NOTIFY
                                    libraryInhibitScreensaverChanged);
    Q_PROPERTY(bool libraryHideMenuBar READ libraryHideMenuBar WRITE
                    set_libraryHideMenuBar NOTIFY libraryHideMenuBarChanged);
    Q_PROPERTY(bool libraryEnableSearchCompletions READ
                    libraryEnableSearchCompletions WRITE
                            set_libraryEnableSearchCompletions NOTIFY
                                    libraryEnableSearchCompletionsChanged);
    Q_PROPERTY(bool libraryEnableSearchHistoryShortcuts READ
                    libraryEnableSearchHistoryShortcuts WRITE
                            set_libraryEnableSearchHistoryShortcuts NOTIFY
                                    libraryEnableSearchHistoryShortcutsChanged);
    // Decimal count, 0..10
    Q_PROPERTY(int libraryBpmColumnPrecision READ libraryBpmColumnPrecision
                    WRITE set_libraryBpmColumnPrecision NOTIFY
                            libraryBpmColumnPrecisionChanged);
    // Pixels
    Q_PROPERTY(double libraryRowHeight READ libraryRowHeight WRITE
                    set_libraryRowHeight NOTIFY libraryRowHeightChanged);
    // Controls group
    // [0..activePaletteColorCount-1]
    Q_PROPERTY(int controlHotcueDefaultColorIndex READ
                    controlHotcueDefaultColorIndex WRITE
                            set_controlHotcueDefaultColorIndex NOTIFY
                                    controlHotcueDefaultColorIndexChanged);
    // [0..activePaletteColorCount-1]
    Q_PROPERTY(double controlLoopDefaultColorIndex READ
                    controlLoopDefaultColorIndex WRITE
                            set_controlLoopDefaultColorIndex NOTIFY
                                    controlLoopDefaultColorIndexChanged);
    Q_PROPERTY(CueMode controlCueDefault READ controlCueDefault WRITE
                    set_controlCueDefault NOTIFY controlCueDefaultChanged);
    Q_PROPERTY(bool controlSetIntroStartAtMainCue READ
                    controlSetIntroStartAtMainCue WRITE
                            set_controlSetIntroStartAtMainCue NOTIFY
                                    controlSetIntroStartAtMainCueChanged);
    Q_PROPERTY(bool controlCloneDeckOnLoadDoubleTap READ
                    controlCloneDeckOnLoadDoubleTap WRITE
                            set_controlCloneDeckOnLoadDoubleTap NOTIFY
                                    controlCloneDeckOnLoadDoubleTapChanged);
    Q_PROPERTY(LoadWhenDeckPlaying controlLoadWhenDeckPlaying READ
                    controlLoadWhenDeckPlaying WRITE
                            set_controlLoadWhenDeckPlaying NOTIFY
                                    controlLoadWhenDeckPlayingChanged);
    Q_PROPERTY(TrackTime::DisplayFormat controlTimeFormat READ controlTimeFormat
                    WRITE set_controlTimeFormat NOTIFY
                            controlTimeFormatChanged);
    Q_PROPERTY(TrackTime::DisplayMode controlPositionDisplay READ
                    controlPositionDisplay WRITE set_controlPositionDisplay
                            NOTIFY controlPositionDisplayChanged);
    Q_PROPERTY(SeekOnLoadMode controlCueRecall READ controlCueRecall WRITE
                    set_controlCueRecall NOTIFY controlCueRecallChanged);
    Q_PROPERTY(BaseTrackPlayer::TrackLoadReset controlSpeedAutoReset READ
                    controlSpeedAutoReset WRITE set_controlSpeedAutoReset NOTIFY
                            controlSpeedAutoResetChanged);
    Q_PROPERTY(KeylockMode controlKeylockMode READ controlKeylockMode WRITE
                    set_controlKeylockMode NOTIFY controlKeylockModeChanged);
    Q_PROPERTY(KeyunlockMode controlKeyunlockMode READ controlKeyunlockMode
                    WRITE set_controlKeyunlockMode NOTIFY
                            controlKeyunlockModeChanged);
    // [100...2500]
    Q_PROPERTY(double controlRateRampSensitivity READ controlRateRampSensitivity
                    WRITE set_controlRateRampSensitivity NOTIFY
                            controlRateRampSensitivityChanged);
    // [0.01..10]
    Q_PROPERTY(double controlRateTempCoarse READ controlRateTempCoarse WRITE
                    set_controlRateTempCoarse NOTIFY
                            controlRateTempCoarseChanged);
    // [0.01..10]
    Q_PROPERTY(double controlRateTempFine READ controlRateTempFine WRITE
                    set_controlRateTempFine NOTIFY controlRateTempFineChanged);
    // [0.01..10]
    Q_PROPERTY(double controlRatePermCoarse READ controlRatePermCoarse WRITE
                    set_controlRatePermCoarse NOTIFY
                            controlRatePermCoarseChanged);
    // [0.01..10]
    Q_PROPERTY(double controlRatePermFine READ controlRatePermFine WRITE
                    set_controlRatePermFine NOTIFY controlRatePermFineChanged);
    // [4, 6, 8, 10, 16, 24, 50, 90, *]
    Q_PROPERTY(int controlRateRange READ controlRateRange WRITE
                    set_controlRateRange NOTIFY controlRateRangeChanged);
    // If true, down increases
    Q_PROPERTY(bool controlRateDir READ controlRateDir WRITE set_controlRateDir
                    NOTIFY controlRateDirChanged);
    Q_PROPERTY(RateControl::RampMode controlPitchBendBehaviour READ
                    controlPitchBendBehaviour WRITE
                            set_controlPitchBendBehaviour NOTIFY
                                    controlPitchBendBehaviourChanged);
    // Config group
    Q_PROPERTY(QString configHotcueColorPalette READ configHotcueColorPalette
                    WRITE set_configHotcueColorPalette NOTIFY
                            configHotcueColorPaletteChanged);
    Q_PROPERTY(QString configTrackColorPalette READ configTrackColorPalette
                    WRITE set_configTrackColorPalette NOTIFY
                            configTrackColorPaletteChanged);
    Q_PROPERTY(QString configKeyColorPalette READ configKeyColorPalette WRITE
                    set_configKeyColorPalette NOTIFY
                            configKeyColorPaletteChanged);
    Q_PROPERTY(bool configKeyColorsEnabled READ configKeyColorsEnabled WRITE
                    set_configKeyColorsEnabled NOTIFY
                            configKeyColorsEnabledChanged);
    Q_PROPERTY(bool configStartInFullscreenKey READ configStartInFullscreenKey
                    WRITE set_configStartInFullscreenKey NOTIFY
                            configStartInFullscreenKeyChanged);
    Q_PROPERTY(QString configScheme READ configScheme WRITE set_configScheme
                    NOTIFY configSchemeChanged);
    Q_PROPERTY(QString configSkin READ configSkin WRITE set_configSkin
                    NOTIFY configSkinChanged);
    // BPM group
    Q_PROPERTY(EngineSync::SyncLockAlgorithm bpmSyncLockAlgorithm READ
                    bpmSyncLockAlgorithm WRITE set_bpmSyncLockAlgorithm NOTIFY
                            bpmSyncLockAlgorithmChanged);

    // Library group
    Q_PROPERTY(bool librarySyncTrackMetadataExport READ
                    librarySyncTrackMetadataExport WRITE
                            set_librarySyncTrackMetadataExport NOTIFY
                                    librarySyncTrackMetadataExportChanged);
    Q_PROPERTY(bool librarySeratoMetadataExport READ librarySeratoMetadataExport
                    WRITE set_librarySeratoMetadataExport NOTIFY
                            librarySeratoMetadataExportChanged);
    Q_PROPERTY(bool libraryUseRelativePathOnExport READ
                    libraryUseRelativePathOnExport WRITE
                            set_libraryUseRelativePathOnExport NOTIFY
                                    libraryUseRelativePathOnExportChanged);
    // Count, 0..
    Q_PROPERTY(
            int libraryHistoryMinTracksToKeep READ libraryHistoryMinTracksToKeep
                    WRITE set_libraryHistoryMinTracksToKeep NOTIFY
                            libraryHistoryMinTracksToKeepChanged);
    // Count, 0..
    Q_PROPERTY(int libraryHistoryTrackDuplicateDistance READ
                    libraryHistoryTrackDuplicateDistance WRITE
                            set_libraryHistoryTrackDuplicateDistance NOTIFY
                                    libraryHistoryTrackDuplicateDistanceChanged);
    // Percent, 0..1.0
    Q_PROPERTY(double librarySearchBpmFuzzyRange READ librarySearchBpmFuzzyRange
                    WRITE set_librarySearchBpmFuzzyRange NOTIFY
                            librarySearchBpmFuzzyRangeChanged);
    // Duration (ms), 100..9999
    Q_PROPERTY(int librarySearchDebouncingTimeout READ
                    librarySearchDebouncingTimeout WRITE
                            set_librarySearchDebouncingTimeout NOTIFY
                                    librarySearchDebouncingTimeoutChanged);
    Q_PROPERTY(bool librarySearchCompletionsEnable READ
                    librarySearchCompletionsEnable WRITE
                            set_librarySearchCompletionsEnable NOTIFY
                                    librarySearchCompletionsEnableChanged);
    Q_PROPERTY(bool librarySearchHistoryShortcutsEnable READ
                    librarySearchHistoryShortcutsEnable WRITE
                            set_librarySearchHistoryShortcutsEnable NOTIFY
                                    librarySearchHistoryShortcutsEnableChanged);
    // Integration
    Q_PROPERTY(bool libraryRhythmboxEnabled READ libraryRhythmboxEnabled WRITE
                    set_libraryRhythmboxEnabled NOTIFY
                            libraryRhythmboxEnabledChanged);
    Q_PROPERTY(bool libraryBansheeEnabled READ libraryBansheeEnabled WRITE
                    set_libraryBansheeEnabled NOTIFY
                            libraryBansheeEnabledChanged);
    Q_PROPERTY(bool libraryITunesEnabled READ libraryITunesEnabled WRITE
                    set_libraryITunesEnabled NOTIFY
                            libraryITunesEnabledChanged);
    Q_PROPERTY(bool libraryTraktorEnabled READ libraryTraktorEnabled WRITE
                    set_libraryTraktorEnabled NOTIFY
                            libraryTraktorEnabledChanged);
    Q_PROPERTY(bool libraryRekordboxEnabled READ libraryRekordboxEnabled WRITE
                    set_libraryRekordboxEnabled NOTIFY
                            libraryRekordboxEnabledChanged);
    Q_PROPERTY(bool librarySeratoEnabled READ librarySeratoEnabled WRITE
                    set_librarySeratoEnabled NOTIFY
                            librarySeratoEnabledChanged);

    // Colors
    Q_PROPERTY(QVariantList hotcueColorPalette READ hotcueColorPalette NOTIFY
                    hotcueColorPaletteChanged);
    Q_PROPERTY(QVariantList trackColorPalette READ trackColorPalette NOTIFY
                    trackColorPaletteChanged);
    Q_PROPERTY(QVariantList keyColorPalette READ keyColorPalette NOTIFY
                    keyColorPaletteChanged); // We use method here instead of
                                             // properties as there is no way to
                                             // achieve property binding
  public:
    explicit QmlConfigProxy(
            UserSettingsPointer pConfig,
            QObject* pParent = nullptr);
    ~QmlConfigProxy() override;

    void setConfigScheme(const QString& scheme) override {
        set_configScheme(scheme);
    }

    // with UserSettings, since there is no synchronisation upon mutations.
    QVariantList hotcueColorPalette() const;
    Q_INVOKABLE QVariantList getHotcueColorPalette(const QString& paletteName) const;
    Q_INVOKABLE void setHotcueColorPalette(const QString& paletteName);
    QVariantList trackColorPalette() const;
    Q_INVOKABLE QVariantList getTrackColorPalette(const QString& paletteName) const;
    Q_INVOKABLE void setTrackColorPalette(const QString& paletteName);
    QVariantList keyColorPalette() const;
    Q_INVOKABLE QVariantList getKeyColorPalette(const QString& paletteName) const;
    Q_INVOKABLE void setKeyColorPalette(const QString& paletteName);
    Q_INVOKABLE QVariantList colorPalette(const QString& paletteName) const;

    Q_INVOKABLE QStringList paletteNames() const;
  signals:
    void hotcueColorPaletteChanged();
    void trackColorPaletteChanged();
    void keyColorPaletteChanged();

  public:
    // Preference settings
    PROPERTY_DECL_ACCESSOR(mixxx::preferences::MultiSamplingMode, multiSamplingLevel);
    PROPERTY_DECL_ACCESSOR(bool, useAcceleration);

    // Waveform settings
    PROPERTY_DECL_ACCESSOR(bool, waveformZoomSynchronization);
    PROPERTY_DECL_ACCESSOR(bool, waveformOverviewNormalized);
    PROPERTY_DECL_ACCESSOR(int, waveformOverviewType);
    PROPERTY_DECL_ACCESSOR(bool, waveformOverviewStereo);
    PROPERTY_DECL_ACCESSOR(bool, waveformOverviewMinuteMarkers);
    // 1..10
    PROPERTY_DECL_ACCESSOR(double, waveformDefaultZoom);
    // [0..1]
    PROPERTY_DECL_ACCESSOR(double, waveformPlayMarkerPosition);
    PROPERTY_DECL_ACCESSOR(bool, waveformEnabled);
    PROPERTY_DECL_ACCESSOR(int, waveformFrameRate);
    PROPERTY_DECL_ACCESSOR(bool, waveformUntilMarkShowBeats);
    PROPERTY_DECL_ACCESSOR(bool, waveformUntilMarkShowTime);
    // {1,2,3}, Qt::AlignTop, Qt::AlignVCenter, Qt::AlignBottom
    PROPERTY_DECL_ACCESSOR(double, waveformUntilMarkAlign);
    PROPERTY_DECL_ACCESSOR(int, waveformUntilMarkTextPointSize);
    PROPERTY_DECL_ACCESSOR(double, waveformUntilMarkTextHeightLimit);
    // [0..1..]
    PROPERTY_DECL_ACCESSOR(double, waveformVisualGainAll);
    // [0..1..]
    PROPERTY_DECL_ACCESSOR(double, waveformVisualGainLow);
    // [0..1..]
    PROPERTY_DECL_ACCESSOR(double, waveformVisualGainMedium);
    // [0..1..]
    PROPERTY_DECL_ACCESSOR(double, waveformVisualGainHigh);
    // Seconds
    PROPERTY_DECL_ACCESSOR(int, waveformEndOfTrackWarningTime);
    PROPERTY_DECL_ACCESSOR(QmlWaveformDisplayType, waveformType);
    PROPERTY_DECL_ACCESSOR(QmlWaveformDisplayOptions, waveformOptions);
    // Percent, 0..100
    PROPERTY_DECL_ACCESSOR(double, waveformBeatGridAlpha);
    PROPERTY_DECL_ACCESSOR(double, waveformStemOpacity);
    PROPERTY_DECL_ACCESSOR(double, waveformStemOutlineOpacity);
    PROPERTY_DECL_ACCESSOR(bool, waveformStemReorderOnChange);
    PROPERTY_DECL_ACCESSOR(bool, waveformStemSplitTracks);
    PROPERTY_DECL_ACCESSOR(bool, waveformCachingEnabled);
    PROPERTY_DECL_ACCESSOR(QString, waveformShader); // [AI-generated by Claude]
    QStringList waveformShaders() const;             // [AI-generated by Claude]
    // [AI-generated by Claude] The manifest name of package name, else name.
    Q_INVOKABLE QString waveformShaderLabel(const QString& name) const;
    PROPERTY_DECL_ACCESSOR(bool, waveformGenerationWithAnalysisEnabled);
    double waveformAverageFrameRate() const;

    // Library group
    PROPERTY_DECL_ACCESSOR(mixxx::preferences::Tooltips, libraryTooltips);
    PROPERTY_DECL_ACCESSOR(mixxx::preferences::ScreenSaver, libraryInhibitScreensaver);
    PROPERTY_DECL_ACCESSOR(bool, libraryHideMenuBar);
    PROPERTY_DECL_ACCESSOR(bool, libraryEnableSearchCompletions);
    PROPERTY_DECL_ACCESSOR(bool, libraryEnableSearchHistoryShortcuts);
    // Decimal count, 0..10
    PROPERTY_DECL_ACCESSOR(int, libraryBpmColumnPrecision);
    // Pixels
    PROPERTY_DECL_ACCESSOR(double, libraryRowHeight);

    // Controls group
    // [0..activePaletteColorCount-1]
    PROPERTY_DECL_ACCESSOR(int, controlHotcueDefaultColorIndex);
    // [0..activePaletteColorCount-1]
    PROPERTY_DECL_ACCESSOR(double, controlLoopDefaultColorIndex);
    PROPERTY_DECL_ACCESSOR(CueMode, controlCueDefault);
    PROPERTY_DECL_ACCESSOR(bool, controlSetIntroStartAtMainCue);
    PROPERTY_DECL_ACCESSOR(bool, controlCloneDeckOnLoadDoubleTap);
    PROPERTY_DECL_ACCESSOR(LoadWhenDeckPlaying, controlLoadWhenDeckPlaying);
    PROPERTY_DECL_ACCESSOR(TrackTime::DisplayFormat, controlTimeFormat);
    PROPERTY_DECL_ACCESSOR(TrackTime::DisplayMode, controlPositionDisplay);
    PROPERTY_DECL_ACCESSOR(SeekOnLoadMode, controlCueRecall);
    PROPERTY_DECL_ACCESSOR(BaseTrackPlayer::TrackLoadReset, controlSpeedAutoReset);
    PROPERTY_DECL_ACCESSOR(KeylockMode, controlKeylockMode);
    PROPERTY_DECL_ACCESSOR(KeyunlockMode, controlKeyunlockMode);
    // [100...2500]
    PROPERTY_DECL_ACCESSOR(double, controlRateRampSensitivity);
    // [0.01..10]
    PROPERTY_DECL_ACCESSOR(double, controlRateTempCoarse);
    // [0.01..10]
    PROPERTY_DECL_ACCESSOR(double, controlRateTempFine);
    // [0.01..10]
    PROPERTY_DECL_ACCESSOR(double, controlRatePermCoarse);
    // [0.01..10]
    PROPERTY_DECL_ACCESSOR(double, controlRatePermFine);
    // [4, 6, 8, 10, 16, 24, 50, 90, *]
    PROPERTY_DECL_ACCESSOR(int, controlRateRange);
    // If true, down increases
    PROPERTY_DECL_ACCESSOR(bool, controlRateDir);
    PROPERTY_DECL_ACCESSOR(RateControl::RampMode, controlPitchBendBehaviour);

    // Config group
    PROPERTY_DECL_ACCESSOR(QString, configHotcueColorPalette);
    PROPERTY_DECL_ACCESSOR(QString, configTrackColorPalette);
    PROPERTY_DECL_ACCESSOR(QString, configKeyColorPalette);
    PROPERTY_DECL_ACCESSOR(bool, configKeyColorsEnabled);
    PROPERTY_DECL_ACCESSOR(bool, configStartInFullscreenKey);
    PROPERTY_DECL_ACCESSOR(QString, configScheme);
    PROPERTY_DECL_ACCESSOR(QString, configSkin);

    // BPM group
    PROPERTY_DECL_ACCESSOR(EngineSync::SyncLockAlgorithm, bpmSyncLockAlgorithm);

    // Library group
    PROPERTY_DECL_ACCESSOR(bool, librarySyncTrackMetadataExport);
    PROPERTY_DECL_ACCESSOR(bool, librarySeratoMetadataExport);
    PROPERTY_DECL_ACCESSOR(bool, libraryUseRelativePathOnExport);
    // Count, 0..
    PROPERTY_DECL_ACCESSOR(int, libraryHistoryMinTracksToKeep);
    // Count, 0..
    PROPERTY_DECL_ACCESSOR(int, libraryHistoryTrackDuplicateDistance);
    // Percent, 0..1.0
    PROPERTY_DECL_ACCESSOR(double, librarySearchBpmFuzzyRange);
    // Duration (ms), 100..9999
    PROPERTY_DECL_ACCESSOR(int, librarySearchDebouncingTimeout);
    PROPERTY_DECL_ACCESSOR(bool, librarySearchCompletionsEnable);
    PROPERTY_DECL_ACCESSOR(bool, librarySearchHistoryShortcutsEnable);
    // Integration
    PROPERTY_DECL_ACCESSOR(bool, libraryRhythmboxEnabled);
    PROPERTY_DECL_ACCESSOR(bool, libraryBansheeEnabled);
    PROPERTY_DECL_ACCESSOR(bool, libraryITunesEnabled);
    PROPERTY_DECL_ACCESSOR(bool, libraryTraktorEnabled);
    PROPERTY_DECL_ACCESSOR(bool, libraryRekordboxEnabled);
    PROPERTY_DECL_ACCESSOR(bool, librarySeratoEnabled);

    static QmlConfigProxy* create(QQmlEngine* pQmlEngine, QJSEngine* pJsEngine);
    static inline void registerUserSettings(UserSettingsPointer pConfig) {
        s_pUserSettings = std::move(pConfig);
    }

    static UserSettingsPointer get() {
        return s_pUserSettings;
    }

    // Used by the shared QWidget preferences page when it updates waveform
    // settings while the QML scene graph is running.
    static void notifyWaveformSettingsChanged();
    static void notifyWaveformAverageFrameRateChanged();

  signals:
    void multiSamplingLevelChanged();
    void useAccelerationChanged();
    void waveformZoomSynchronizationChanged();
    void waveformOverviewNormalizedChanged();
    void waveformOverviewTypeChanged();
    void waveformOverviewStereoChanged();
    void waveformOverviewMinuteMarkersChanged();
    void waveformDefaultZoomChanged();
    void waveformPlayMarkerPositionChanged();
    void waveformEnabledChanged();
    void waveformFrameRateChanged();
    void waveformUntilMarkShowBeatsChanged();
    void waveformUntilMarkShowTimeChanged();
    void waveformUntilMarkAlignChanged();
    void waveformUntilMarkTextPointSizeChanged();
    void waveformUntilMarkTextHeightLimitChanged();
    void waveformVisualGainAllChanged();
    void waveformVisualGainLowChanged();
    void waveformVisualGainMediumChanged();
    void waveformVisualGainHighChanged();
    void waveformEndOfTrackWarningTimeChanged();
    void waveformTypeChanged();
    void waveformOptionsChanged();
    void waveformBeatGridAlphaChanged();
    void waveformStemOpacityChanged();
    void waveformStemOutlineOpacityChanged();
    void waveformStemReorderOnChangeChanged();
    void waveformStemSplitTracksChanged();
    void waveformCachingEnabledChanged();
    void waveformShaderChanged();  // [AI-generated by Claude]
    void waveformShadersChanged(); // [AI-generated by Claude]
    void waveformGenerationWithAnalysisEnabledChanged();
    void waveformAverageFrameRateChanged();
    void libraryTooltipsChanged();
    void libraryInhibitScreensaverChanged();
    void libraryHideMenuBarChanged();
    void libraryEnableSearchCompletionsChanged();
    void libraryEnableSearchHistoryShortcutsChanged();
    void libraryBpmColumnPrecisionChanged();
    void libraryRowHeightChanged();
    void controlHotcueDefaultColorIndexChanged();
    void controlLoopDefaultColorIndexChanged();
    void controlCueDefaultChanged();
    void controlSetIntroStartAtMainCueChanged();
    void controlCloneDeckOnLoadDoubleTapChanged();
    void controlLoadWhenDeckPlayingChanged();
    void controlTimeFormatChanged();
    void controlPositionDisplayChanged();
    void controlCueRecallChanged();
    void controlSpeedAutoResetChanged();
    void controlKeylockModeChanged();
    void controlKeyunlockModeChanged();
    void controlRateRampSensitivityChanged();
    void controlRateTempCoarseChanged();
    void controlRateTempFineChanged();
    void controlRatePermCoarseChanged();
    void controlRatePermFineChanged();
    void controlRateRangeChanged();
    void controlRateDirChanged();
    void controlPitchBendBehaviourChanged();
    void configHotcueColorPaletteChanged();
    void configTrackColorPaletteChanged();
    void configKeyColorPaletteChanged();
    void configKeyColorsEnabledChanged();
    void configStartInFullscreenKeyChanged();
    void configSkinChanged();
    void bpmSyncLockAlgorithmChanged();
    void librarySyncTrackMetadataExportChanged();
    void librarySeratoMetadataExportChanged();
    void libraryUseRelativePathOnExportChanged();
    void libraryHistoryMinTracksToKeepChanged();
    void libraryHistoryTrackDuplicateDistanceChanged();
    void librarySearchBpmFuzzyRangeChanged();
    void librarySearchDebouncingTimeoutChanged();
    void librarySearchCompletionsEnableChanged();
    void librarySearchHistoryShortcutsEnableChanged();
    void libraryRhythmboxEnabledChanged();
    void libraryBansheeEnabledChanged();
    void libraryITunesEnabledChanged();
    void libraryTraktorEnabledChanged();
    void libraryRekordboxEnabledChanged();
    void librarySeratoEnabledChanged();

  private:
    template<typename Type, typename Signal>
    void setConfigValueAndNotify(
            const QString& group,
            const QString& key,
            std::conditional_t<(sizeof(Type) <= 16), Type, const Type&> value,
            const Type& defaultValue,
            Signal signal) {
        if (value == defaultValue) {
            m_pConfig->remove(ConfigKey(group, key));
        } else {
            m_pConfig->setValue(ConfigKey(group, key), value);
        }
        emit(this->*signal)();
    }

    static inline UserSettingsPointer s_pUserSettings = nullptr;

    const UserSettingsPointer m_pConfig;
    std::unique_ptr<ControlObject> m_pOverviewStereoControl;
    mutable bool m_waveformShadersConnected{false}; // [AI-generated by Claude]
    std::unique_ptr<ControlObject> m_pOverviewMinuteMarkersControl;
};

} // namespace qml
} // namespace mixxx
