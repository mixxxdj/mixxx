#pragma once

#include <memory>

#include "preferences/dialog/dlgpreferencepage.h"
#include "preferences/dialog/ui_dlgprefwaveformdlg.h"
#include "preferences/usersettings.h"
#include "waveform/widgets/waveformwidgettype.h"
#ifdef MIXXX_USE_QOPENGL
#include "waveform/renderers/allshader/waveformrenderersignalbase.h"
#endif

class ControlPushButton;
class ControlObject;
class Library;

class DlgPrefWaveform : public DlgPreferencePage, public Ui::DlgPrefWaveformDlg {
    Q_OBJECT
  public:
    DlgPrefWaveform(
            QWidget* pParent,
            UserSettingsPointer pConfig,
            std::shared_ptr<Library> pLibrary);

  public slots:
    void slotUpdate() override;
    void slotApply() override;
    void slotResetToDefaults() override;
    void slotSetWaveformEndRender(int endTime);

  private slots:
    void slotSetFrameRate(int frameRate);
    void slotSetWaveformType(int index);
    void slotSetWaveformEnabled(bool checked);
    void slotSetWaveformAcceleration(bool checked);
#ifdef MIXXX_USE_QOPENGL
    void slotSetWaveformOptions(WaveformRendererSignalBase::Option option, bool enabled);
    void slotSetWaveformOptionSplitStereoSignal(bool checked) {
        slotSetWaveformOptions(WaveformRendererSignalBase::Option::
                                       SplitStereoSignal,
                checked);
    }
    void slotSetWaveformOptionHighDetail(bool checked) {
        slotSetWaveformOptions(WaveformRendererSignalBase::Option::HighDetail, checked);
    }
#endif
    void slotSetDefaultZoom(int index);
    void slotSetZoomSynchronization(bool checked);
    void slotSetVisualGainAll(double gain);
    void slotSetVisualGainLow(double gain);
    void slotSetVisualGainMid(double gain);
    void slotSetVisualGainHigh(double gain);
    void slotWaveformMeasured(float frameRate, int droppedFrames);
    void slotClearCachedWaveforms();
    void slotSetBeatGridAlpha(int alpha);
    void slotSetPlayMarkerPosition(int position);
    void slotSetShowMemoryCueMarkers(bool checked);
    void slotSetMemoryCueMarkerView(int index);
    void slotSetMemoryCueMarkerAlign(int index);
    void slotSetMemoryCueMarkerLineWidth(int width);
    void slotSetMemoryCueMarkerSize(int size);
    void slotSetMemoryCueMarkerOpacity(int percent);
    void slotSetMemoryCueMarkerCustomOutline(bool checked);
    void slotChooseMemoryCueMarkerOutlineColor();
    void slotSetMemoryCueMarkerSingleColor(bool checked);
    void slotChooseMemoryCueMarkerColor();
    void slotSetMemoryCueMarkerShowNames(bool checked);
    void slotSetMemoryCueNameAlign(int index);
    void slotSetMemoryCueNameBackground(int index);
    void slotChooseMemoryCueNameBackgroundColor();
    void slotSetMemoryCueNameCustomTextColor(bool checked);
    void slotChooseMemoryCueNameTextColor();
    void slotSetUntilMarkShowBeats(bool checked);
    void slotSetUntilMarkShowTime(bool checked);
    void slotSetUntilMarkAlign(int index);
    void slotSetUntilMarkTextPointSize(int value);
    void slotSetUntilMarkTextHeightLimit(int index);
#ifdef __STEM__
    void slotStemOpacity(double value);
    void slotStemReorderOnChange(bool value);
    void slotStemOutlineOpacity(double value);
    void slotStemDisplayMode(int index);
#endif
    // overview options
    void slotSetWaveformOverviewType();
    void slotSetOverviewStereoMode(bool mono);
    void slotSetOverviewMinuteMarkers(bool minuteMarkers);
    void slotSetOverviewScaling();

  private:
    void initWaveformControl();
    void calculateCachedWaveformDiskUsage();
    void notifyRebootNecessary();
    void updateEnableUntilMark();
    void updateWaveformTypeOptions(bool useWaveform);
    void updateWaveformAcceleration(WaveformWidgetType::Type type);
    void updateWaveformGeneralOptionsEnabled();
    void updateWaveformGainEnabled();
    void updateStemOptionsEnabled();
    void notifyQmlWaveformSettingsChanged();
    void updateEnableMemoryCueMarkers();
    void updateMemoryCueMarkerOutlineColorButton();
    void updateMemoryCueMarkerColorButton();
    void updateMemoryCueNameTextColorButton();
    void updateMemoryCueNameBackgroundColorButton();

    std::unique_ptr<ControlPushButton> m_pTypeControl;
    std::unique_ptr<ControlObject> m_pOverviewMinuteMarkersControl;
    std::unique_ptr<ControlObject> m_pOverviewStereoControl;

    UserSettingsPointer m_pConfig;
    std::shared_ptr<Library> m_pLibrary;
};
