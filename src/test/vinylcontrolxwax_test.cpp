#include "vinylcontrol/vinylcontrolxwax.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "control/controlobject.h"
#include "engine/slipmodestate.h"
#include "test/mixxxtest.h"
#include "util/defs.h"
#include "vinylcontrol/defs_vinylcontrol.h"
#include "vinylcontrol/vinylsignalquality.h"
#include "waveform/visualplayposition.h"

namespace {

const QString kChannel = QStringLiteral("[Channel1]");
constexpr size_t kFrames = 512;
constexpr double kTrackDuration = 100.0;

class VinylControlXwaxTest : public MixxxTest {
  protected:
    VinylControlXwaxTest() {
        addControl("[App]", "samplerate")->set(44100);
        addControl("[App]", "output_latency_ms")->set(20);
        addControl("[VinylControl]", "gain");

        for (const auto* key : {
                     "duration",
                     "loop_enabled",
                     "passthrough",
                     "play",
                     "rate_ratio",
                     "reverse",
                     "scratch_position_enable",
                     "track_samplerate",
                     "track_samples",
                     "vinylcontrol_cueing",
                     "vinylcontrol_enabled",
                     "vinylcontrol_mode",
                     "vinylcontrol_rate",
                     "vinylcontrol_scratching",
                     "vinylcontrol_seek",
                     "vinylcontrol_signal_enabled",
                     "vinylcontrol_status",
                     "vinylcontrol_wantenabled",
             }) {
            addControl(kChannel, QString::fromLatin1(key));
        }

        control("duration")->set(kTrackDuration);
        control("track_samplerate")->set(44100);
        control("track_samples")->set(kTrackDuration * 44100 * 2);
        control("rate_ratio")->set(1.0);
        control("vinylcontrol_mode")->set(MIXXX_VCMODE_RELATIVE);

        m_pVinylControl = std::make_unique<VinylControlXwax>(config(), kChannel);
    }

    ~VinylControlXwaxTest() override {
        m_pVinylControl.reset();
        VinylControlXwax::freeLUTs();
    }

    ControlObject* addControl(const QString& group, const QString& key) {
        m_controls.push_back(std::make_unique<ControlObject>(ConfigKey(group, key)));

        return m_controls.back().get();
    }

    ControlObject* control(const QString& key) const {
        return ControlObject::getControl(kChannel, key);
    }

    void enable() {
        control("vinylcontrol_enabled")->set(true);
        analyzeSilence();
    }

    /// Pretend that the engine has played up to `fractionalPos`, given as a
    /// fraction of the track length (0.0 = start, 1.0 = end). VinylControlXwax
    /// reads the deck position from the VisualPlayPosition, which is normally
    /// fed by the engine, so the tests have to feed it instead.

    void setPlayPosition(double fractionalPos) const {
        // Only the play position matters to VinylControlXwax, everything else
        // describes a deck playing at normal speed without slip mode or loop.

        const double audioBufferMicroS = 0.0;
        const double loopEndPos = 0.0;
        const double loopStartPos = 0.0;
        const double playRate = 1.0;
        const double positionStep = 0.0;
        const double slipPos = fractionalPos;
        const double slipRate = 1.0;

        const bool loopEnabled = false;
        const bool loopInAdjustActive = false;
        const bool loopOutAdjustActive = false;

        VisualPlayPosition::getVisualPlayPosition(kChannel)->set(fractionalPos,
                playRate,
                positionStep,
                slipPos,
                slipRate,
                SlipModeState::Disabled,
                loopEnabled,
                loopInAdjustActive,
                loopOutAdjustActive,
                loopStartPos,
                loopEndPos,
                kTrackDuration,
                audioBufferMicroS);
    }

    void analyze(CSAMPLE value, size_t frames = kFrames) {
        std::vector samples(frames * 2, value);
        m_pVinylControl->analyzeSamples(samples.data(), frames);
    }

    void analyzeSilence() {
        analyze(0.0f);
    }

    /// Analyze a buffer with a signal but without a decodable timecode, which
    /// remembers the current file position as the last one with a signal.
    void analyzeSignal() {
        analyze(0.5f);
    }

    float timecodeQuality() const {
        VinylSignalQualityReport report;
        m_pVinylControl->writeQualityReport(&report);

        return report.timecode_quality;
    }

    std::vector<std::unique_ptr<ControlObject>> m_controls;
    std::unique_ptr<VinylControlXwax> m_pVinylControl;
};

// While vinyl control is disabled, analyzing samples must leave the play
// button and the vinyl control rate alone and only report the disabled status.
TEST_F(VinylControlXwaxTest, disabledDoesNotTouchPlayback) {
    control("play")->set(true);
    control("vinylcontrol_rate")->set(0.5);

    analyzeSilence();

    EXPECT_FALSE(m_pVinylControl->isEnabled());
    EXPECT_DOUBLE_EQ(true, control("play")->get());
    EXPECT_DOUBLE_EQ(0.5, control("vinylcontrol_rate")->get());
    EXPECT_DOUBLE_EQ(VINYL_STATUS_DISABLED, control("vinylcontrol_status")->get());
}

// vinylcontrol_wantenabled is set when an enabled VinylControl instance is
// destroyed, e.g. because vinyl control restarts. The new instance then
// enables itself on the next buffer and clears the request so that it is only
// handled once.
TEST_F(VinylControlXwaxTest, wantEnabledEnablesVinylControl) {
    control("vinylcontrol_wantenabled")->set(true);

    analyzeSilence();

    EXPECT_TRUE(m_pVinylControl->isEnabled());
    EXPECT_DOUBLE_EQ(true, control("vinylcontrol_enabled")->get());
    EXPECT_DOUBLE_EQ(false, control("vinylcontrol_wantenabled")->get());
}

// The transition from disabled to enabled resets the status to OK.
TEST_F(VinylControlXwaxTest, enablingSetsStatusOk) {
    enable();

    EXPECT_TRUE(m_pVinylControl->isEnabled());
    EXPECT_DOUBLE_EQ(VINYL_STATUS_OK, control("vinylcontrol_status")->get());
}

// When vinyl control gets disabled, the vinyl control rate is set to the
// current rate slider value instead of zero, so that a playing track continues
// at its previous speed (single-deck control, DJ handoffs).
TEST_F(VinylControlXwaxTest, disablingKeepsRateRatioAndSetsStatusDisabled) {
    enable();
    control("rate_ratio")->set(1.2);

    control("vinylcontrol_enabled")->set(false);
    analyzeSilence();

    EXPECT_FALSE(m_pVinylControl->isEnabled());
    EXPECT_DOUBLE_EQ(1.2, control("vinylcontrol_rate")->get());
    EXPECT_DOUBLE_EQ(VINYL_STATUS_DISABLED, control("vinylcontrol_status")->get());
}

// No signal and a deck position that hasn't changed since the last buffer
// with a signal means that the needle was lifted or the record stopped: stop
// the deck, zero the vinyl control rate, reset the rate slider and report a
// timecode quality of zero.
TEST_F(VinylControlXwaxTest, silenceStopsPlaybackWhenPositionDoesNotMove) {
    setPlayPosition(0.1);
    enable();
    analyzeSignal();
    control("play")->set(true);
    control("vinylcontrol_rate")->set(1.0);

    analyzeSilence();

    EXPECT_DOUBLE_EQ(false, control("play")->get());
    EXPECT_DOUBLE_EQ(0.0, control("vinylcontrol_rate")->get());
    EXPECT_DOUBLE_EQ(1.0, control("rate_ratio")->get());
    EXPECT_DOUBLE_EQ(VINYL_STATUS_OK, control("vinylcontrol_status")->get());
    EXPECT_FLOAT_EQ(0.0f, timecodeQuality());
}

// A short dropout of the signal must not stop the deck: as long as the
// deck has moved less than 0.3 seconds since the last buffer with a signal, it
// keeps playing.
TEST_F(VinylControlXwaxTest, silenceKeepsPlayingBrieflyWhilePositionMoves) {
    setPlayPosition(0.1);
    enable();
    analyzeSignal();
    control("play")->set(1.0);

    // Advance by 0.1 seconds, less than the 0.3 seconds grace period
    setPlayPosition(0.1 + 0.1 / kTrackDuration);
    analyzeSilence();

    EXPECT_DOUBLE_EQ(true, control("play")->get());
    EXPECT_DOUBLE_EQ(1.0, control("rate_ratio")->get());
}

// Counterpart of the test above: once the deck has moved more than 0.3
// seconds without a signal, the dropout is treated as a stopped record and the
// deck is stopped.
TEST_F(VinylControlXwaxTest, silenceStopsPlaybackAfterGracePeriod) {
    setPlayPosition(0.1);
    enable();
    analyzeSignal();
    control("play")->set(true);

    // Advance by 0.5 seconds, more than the 0.3 seconds grace period
    setPlayPosition(0.1 + 0.5 / kTrackDuration);
    analyzeSilence();

    EXPECT_DOUBLE_EQ(false, control("play")->get());
}

// Switching to absolute mode while the deck is playing would make the track
// jump to the needle position, so the request is rejected and the mode control
// is set back to relative.
TEST_F(VinylControlXwaxTest, switchingToAbsoluteWhilePlayingFallsBackToRelative) {
    enable();
    control("play")->set(true);
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);

    analyzeSilence();

    EXPECT_DOUBLE_EQ(MIXXX_VCMODE_RELATIVE, control("vinylcontrol_mode")->get());
}

// Counterpart of the test above: while the deck is stopped, switching to
// absolute mode is allowed.
TEST_F(VinylControlXwaxTest, switchingToAbsoluteWhileStoppedIsAccepted) {
    enable();
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);

    analyzeSilence();

    EXPECT_DOUBLE_EQ(MIXXX_VCMODE_ABSOLUTE, control("vinylcontrol_mode")->get());
}

// Absolute mode can't follow a loop, so enabling a loop while in absolute
// mode switches to relative mode.
TEST_F(VinylControlXwaxTest, loopForcesRelativeMode) {
    enable();
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);
    analyzeSilence();

    control("loop_enabled")->set(true);
    analyzeSilence();

    EXPECT_DOUBLE_EQ(MIXXX_VCMODE_RELATIVE, control("vinylcontrol_mode")->get());
}

// The cueing modes only make sense in relative mode, so they are switched
// off when absolute mode gets active.
TEST_F(VinylControlXwaxTest, absoluteModeDisablesCueing) {
    enable();
    control("vinylcontrol_cueing")->set(MIXXX_RELATIVE_CUE_HOTCUE);
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);

    analyzeSilence();

    EXPECT_DOUBLE_EQ(MIXXX_RELATIVE_CUE_OFF, control("vinylcontrol_cueing")->get());
}

// An error status is cleared when the mode changes to relative. The status
// is set by hand here, because VinylControlXwax never sets it itself.
TEST_F(VinylControlXwaxTest, switchingToRelativeClearsErrorStatus) {
    enable();
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);
    analyzeSilence();
    control("vinylcontrol_status")->set(VINYL_STATUS_ERROR);

    // Keep the position moving so that the silence doesn't reset the status
    setPlayPosition(0.1 / kTrackDuration);
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_RELATIVE);
    analyzeSilence();

    EXPECT_DOUBLE_EQ(VINYL_STATUS_OK, control("vinylcontrol_status")->get());
}

// In constant mode the timecode is ignored: a playing deck runs at the
// speed of the rate slider and keeps playing even without a signal.
TEST_F(VinylControlXwaxTest, constantModeWhilePlayingUsesRateRatio) {
    enable();
    control("play")->set(true);
    control("rate_ratio")->set(1.1);
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_CONSTANT);

    analyzeSilence();

    EXPECT_DOUBLE_EQ(1.1, control("vinylcontrol_rate")->get());
    EXPECT_DOUBLE_EQ(true, control("play")->get());
}

// Counterpart of the test above: a stopped deck in constant mode gets a
// vinyl control rate of zero instead of the rate slider value.
TEST_F(VinylControlXwaxTest, constantModeWhileStoppedStopsRate) {
    enable();
    control("vinylcontrol_rate")->set(1.0);
    control("vinylcontrol_mode")->set(MIXXX_VCMODE_CONSTANT);

    analyzeSilence();

    EXPECT_DOUBLE_EQ(0.0, control("vinylcontrol_rate")->get());
}

// A signal that can't be decoded as timecode (noise, a regular record)
// has no steady pitch and therefore must not start the deck.
TEST_F(VinylControlXwaxTest, signalWithoutTimecodeDoesNotStartPlayback) {
    enable();

    analyzeSignal();

    EXPECT_DOUBLE_EQ(false, control("play")->get());
}

// The internal buffer for the sample conversion holds MAX_BUFFER_LEN
// samples. Passing MAX_BUFFER_LEN stereo frames, i.e. twice as many samples,
// must grow that buffer instead of writing past its end.
TEST_F(VinylControlXwaxTest, buffersLargerThanTheWorkBufferAreAccepted) {
    enable();

    analyze(0.0f, MAX_BUFFER_LEN);

    EXPECT_TRUE(m_pVinylControl->isEnabled());
}

} // namespace
