#pragma once

#include <QSharedPointer>
#include <QString>

#include "control/pollingcontrolproxy.h"
#include "preferences/usersettings.h"
#include "util/parented_ptr.h"
#include "util/types.h"

class PollingControlProxy;
class ControlProxy;
class VisualPlayPosition;
struct VinylSignalQualityReport;

class VinylControl : public QObject {
    Q_OBJECT
  public:
    VinylControl(UserSettingsPointer pConfig, const QString& group);
    virtual ~VinylControl();

    virtual void toggleVinylControl(bool enable);
    virtual bool isEnabled();
    virtual void analyzeSamples(CSAMPLE* pSamples, size_t nFrames, bool trackLoadRequested) = 0;
    virtual bool writeQualityReport(VinylSignalQualityReport* qualityReportFifo) = 0;

  protected:
    virtual float getAngle() = 0;

    UserSettingsPointer m_pConfig;
    const QString m_group;

    // The VC input gain preference.
    ControlProxy* m_pVinylControlInputGain;

    //The ControlObject used to start/stop playback of the song.
    ControlProxy* playButton;
    // Playback position in the song. VisualPlayPosition is updated at engine
    // rate, unlike the rate-limited playposition CO.
    QSharedPointer<VisualPlayPosition> m_visualPlayPos;
    ControlProxy* trackSamples;
    ControlProxy* trackSampleRate;
    //The ControlObject used to change the playback position in the song.
    ControlProxy* vinylSeek;
    // this rate is used in engine buffer for transport
    // 1.0 = original rate
    ControlProxy* m_pVCRate;
    // Reflects the mean value (filtered for display) used of m_pVCRate during
    // VC and and is used to change the speed/pitch of the song without VC
    // 1.0 = original rate
    ControlProxy* m_pRateRatio;
    // The ControlObject used to get the duration of the current song.
    ControlProxy* duration;
    // The ControlObject used to get the vinyl control mode
    // (absolute/relative/scratch)
    ControlProxy* m_pMode;
    // The ControlObject used to get if the vinyl control is
    // enabled or disabled.
    ControlProxy* enabled;
    // The ControlObject used to get if the vinyl control should try to
    // enable itself
    ControlProxy* wantenabled;
    // Should cueing mode be active?
    ControlProxy* cueing;
    // Is pitch changing very quickly?
    ControlProxy* scratching;
    ControlProxy* vinylStatus;
    // looping enabled?
    ControlProxy* m_pLoopEnabled;
    // show the signal in the skin?
    ControlProxy* signalenabled;
    // When the user has pressed the "reverse" button.
    ControlProxy* reverseButton;
    PollingControlProxy m_passthroughEnabled;
    PollingControlProxy m_scratchPositionEnabled;

    // The lead-in time...
    int m_iLeadInTime;

    // The position of the needle on the record as read by the VinylControl
    // implementation.
    double m_dVinylPosition;

    // Used as a measure of the quality of the timecode signal.
    float m_fTimecodeQuality;

    // Whether this VinylControl instance is enabled.
    bool m_bIsEnabled;
};
