#include "vinylcontrol/vinylcontrolxwax.h"

#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "control/controlobject.h"
#include "engine/slipmodestate.h"
#include "test/mixxxtest.h"
#include "test/timecodedefinitions.h"
#include "test/timecodesynthesizer.h"
#include "util/defs.h"
#include "vinylcontrol/defs_vinylcontrol.h"
#include "vinylcontrol/vinylsignalquality.h"
#include "waveform/visualplayposition.h"

namespace {

const QString kChannel = QStringLiteral("[Channel1]");
constexpr size_t kFrames = 512;
constexpr double kSampleRate = 44100.0;
constexpr double kTrackDuration = 100.0;
constexpr double kBufferDuration = kFrames / kSampleRate;

// Value of `vinylcontrol_seek` while no seek is requested
constexpr double kNoSeek = -1.0;

class VinylControlXwaxTest : public MixxxTest {
  protected:
    VinylControlXwaxTest() {
        addControl("[App]", "samplerate")->set(kSampleRate);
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
        control("track_samplerate")->set(kSampleRate);
        control("track_samples")->set(kTrackDuration * kSampleRate * 2);
        control("rate_ratio")->set(1.0);
        control("vinylcontrol_mode")->set(MIXXX_VCMODE_RELATIVE);

        m_pVinylControl = std::make_unique<VinylControlXwax>(config(), kChannel);
        m_pSynthesizer = TimecodeSynthesizer::create(kSerato2aTimecode, kSampleRate);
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

    /// Analyze a buffer of the timecode with the record turning at `pitch`
    /// times the nominal speed.
    void analyzeTimecode(double pitch) {
        auto samples = m_pSynthesizer->render(kFrames, pitch);
        m_pVinylControl->analyzeSamples(samples.data(), kFrames);
    }

    /// Analyze a single buffer of the timecode, which is too short for the
    /// decoder to report a position, but remembers the current file position
    /// as the last one with a signal.
    void analyzeSignal() {
        analyzeTimecode(1.0);
    }

    float timecodeQuality() const {
        VinylSignalQualityReport report;
        m_pVinylControl->writeQualityReport(&report);

        return report.timecode_quality;
    }

    std::vector<std::unique_ptr<ControlObject>> m_controls;
    std::unique_ptr<VinylControlXwax> m_pVinylControl;
    std::unique_ptr<TimecodeSynthesizer> m_pSynthesizer;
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

    analyze(0.5f);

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

/// Feeds VinylControlXwax with a synthesized timecode signal instead of
/// constant samples, so that the decoder reports a position and a pitch. Runs
/// for every timecode, as they differ in the modulation, the channel order,
/// the phase between the channels and the polarity of the bits. The tests
/// are member functions, which `VINYLCONTROL_TIMECODE_TESTS` turns into a
/// test suite per timecode.
class VinylControlXwaxTimecodeTest : public VinylControlXwaxTest {
  protected:
    VinylControlXwaxTimecodeTest(const char* vinylType, const TimecodeDefinition& definition) {
        // Replace the instance of the base class by one for the tested timecode
        m_pVinylControl.reset();
        config()->setValue(ConfigKey(kChannel, "vinylcontrol_vinyl_type"),
                QString::fromLatin1(vinylType));
        m_pVinylControl = std::make_unique<VinylControlXwax>(config(), kChannel);

        m_pSynthesizer = TimecodeSynthesizer::create(definition, kSampleRate);

        control("vinylcontrol_seek")->set(kNoSeek);
    }

    /// Position in seconds that the decoder reports for the current needle
    /// position while the record plays forwards.
    double decodedPosition() const {
        return (m_pSynthesizer->positionMs() - m_pSynthesizer->decoderLagMs()) / 1000.0;
    }

    /// Analyze the timecode until a seek is requested, for one second at most.
    /// Returns the requested position in seconds or `kNoSeek`.
    double analyzeTimecodeUntilSeek() {
        auto* pSeek = control("vinylcontrol_seek");

        for (double t = 0.0; t < 1.0 && pSeek->get() == kNoSeek; t += kBufferDuration) {
            analyzeTimecode(1.0);
        }

        const double seek = pSeek->get();

        pSeek->set(kNoSeek);

        return seek == kNoSeek ? kNoSeek : seek * kTrackDuration;
    }

    /// Let the record turn at `pitch` for `seconds`. The deck follows like the
    /// engine would: it jumps to a requested seek position and otherwise moves
    /// on at the vinyl control rate.
    void playTimecode(double seconds, double pitch = 1.0) {
        auto* pSeek = control("vinylcontrol_seek");

        for (double t = 0.0; t < seconds; t += kBufferDuration) {
            analyzeTimecode(pitch);

            if (pSeek->get() != kNoSeek) {
                m_playPosition = pSeek->get();
                pSeek->set(kNoSeek);
            } else {
                m_playPosition += control("vinylcontrol_rate")->get() *
                        kBufferDuration / kTrackDuration;
            }

            setPlayPosition(m_playPosition);
        }
    }

    // The first decoded position after enabling vinyl control in absolute mode
    // makes the deck seek to the position of the needle. This fails if the
    // synthesized bits don't match the lookup table of the timecode or if the
    // decoder reads them in the wrong direction.
    void absoluteModeSeeksToNeedlePosition() {
        control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);
        enable();
        m_pSynthesizer->seek(30000.0);

        const double seek = analyzeTimecodeUntilSeek();

        EXPECT_NEAR(decodedPosition(), seek, 0.005);
    }

    // Dropping the needle somewhere else in absolute mode makes the deck follow,
    // as the position jumps by more than the resync threshold.
    void needleDropInAbsoluteModeSeeks() {
        control("vinylcontrol_mode")->set(MIXXX_VCMODE_ABSOLUTE);
        enable();
        m_pSynthesizer->seek(30000.0);
        playTimecode(1.0);

        m_pSynthesizer->seek(60000.0);
        const double seek = analyzeTimecodeUntilSeek();

        EXPECT_NEAR(decodedPosition(), seek, 0.005);
    }

    // Relative mode ignores the position of the needle, so the deck must not seek.
    void relativeModeDoesNotSeek() {
        enable();
        m_pSynthesizer->seek(30000.0);

        EXPECT_DOUBLE_EQ(kNoSeek, analyzeTimecodeUntilSeek());
    }

    // A record that turns steadily at normal speed starts the deck and makes it
    // play at that speed, with a good signal quality reported to the UI.
    void steadyTimecodeStartsPlayback() {
        enable();
        m_pSynthesizer->seek(30000.0);

        playTimecode(1.5);

        EXPECT_DOUBLE_EQ(true, control("play")->get());
        EXPECT_NEAR(1.0, control("vinylcontrol_rate")->get(), 0.01);
        EXPECT_NEAR(1.0, control("rate_ratio")->get(), 0.01);
        EXPECT_GT(timecodeQuality(), 0.9f);
    }

    // The deck follows the speed of the record, e.g. when the pitch fader of the
    // turntable is moved.
    void rateFollowsPitch() {
        enable();
        m_pSynthesizer->seek(30000.0);

        playTimecode(1.5, 1.08);

        EXPECT_DOUBLE_EQ(true, control("play")->get());
        EXPECT_NEAR(1.08, control("vinylcontrol_rate")->get(), 0.01);
        EXPECT_NEAR(1.08, control("rate_ratio")->get(), 0.01);
    }

    // Spinning the record backwards results in a negative rate. This fails if the
    // phase between the channels of the timecode is the wrong way around.
    void reverseTimecodeResultsInNegativeRate() {
        enable();
        m_pSynthesizer->seek(30000.0);

        playTimecode(1.5, -1.0);

        EXPECT_NEAR(-1.0, control("vinylcontrol_rate")->get(), 0.01);
    }

    // When the deck reaches the end of the track while the record keeps turning,
    // the deck is stopped.
    void endOfTrackStopsPlayback() {
        enable();
        m_pSynthesizer->seek(30000.0);
        playTimecode(1.5);
        ASSERT_DOUBLE_EQ(true, control("play")->get());

        setPlayPosition(1.0);
        analyzeTimecode(1.0);

        EXPECT_DOUBLE_EQ(false, control("play")->get());
        EXPECT_DOUBLE_EQ(0.0, control("vinylcontrol_rate")->get());
    }

    double m_playPosition{0.0};
};

/// Defines a test suite that runs the tests of VinylControlXwaxTimecodeTest
/// for one timecode, so that each timecode shows up with its own results.
#define VINYLCONTROL_TIMECODE_TESTS(Suite, vinylType, definition)       \
    class Suite : public VinylControlXwaxTimecodeTest {                 \
      protected:                                                        \
        Suite()                                                         \
                : VinylControlXwaxTimecodeTest(vinylType, definition) { \
        }                                                               \
    };                                                                  \
    TEST_F(Suite, absoluteModeSeeksToNeedlePosition) {                  \
        absoluteModeSeeksToNeedlePosition();                            \
    }                                                                   \
    TEST_F(Suite, needleDropInAbsoluteModeSeeks) {                      \
        needleDropInAbsoluteModeSeeks();                                \
    }                                                                   \
    TEST_F(Suite, relativeModeDoesNotSeek) {                            \
        relativeModeDoesNotSeek();                                      \
    }                                                                   \
    TEST_F(Suite, steadyTimecodeStartsPlayback) {                       \
        steadyTimecodeStartsPlayback();                                 \
    }                                                                   \
    TEST_F(Suite, rateFollowsPitch) {                                   \
        rateFollowsPitch();                                             \
    }                                                                   \
    TEST_F(Suite, reverseTimecodeResultsInNegativeRate) {               \
        reverseTimecodeResultsInNegativeRate();                         \
    }                                                                   \
    TEST_F(Suite, endOfTrackStopsPlayback) {                            \
        endOfTrackStopsPlayback();                                      \
    }                                                                   \
    static_assert(true, "the macro call must end with a semicolon")

VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxSerato2aTest,
        MIXXX_VINYL_SERATOCV02VINYLSIDEA,
        kSerato2aTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxSerato2bTest,
        MIXXX_VINYL_SERATOCV02VINYLSIDEB,
        kSerato2bTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxSeratoCdTest,
        MIXXX_VINYL_SERATOCD,
        kSeratoCdTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxTraktorMk1ATest,
        MIXXX_VINYL_TRAKTORSCRATCHMK1SIDEA,
        kTraktorMk1ATimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxTraktorMk1BTest,
        MIXXX_VINYL_TRAKTORSCRATCHMK1SIDEB,
        kTraktorMk1BTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxMixvibesV2Test,
        MIXXX_VINYL_MIXVIBESDVS,
        kMixvibesV2Timecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxMixvibes7InchTest,
        MIXXX_VINYL_MIXVIBES7INCH,
        kMixvibes7InchTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxPioneerATest,
        MIXXX_VINYL_PIONEERA,
        kPioneerATimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxPioneerBTest,
        MIXXX_VINYL_PIONEERB,
        kPioneerBTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxAlgoriddimATest,
        MIXXX_VINYL_ALGORIDDIMA,
        kAlgoriddimATimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxAlgoriddimBTest,
        MIXXX_VINYL_ALGORIDDIMB,
        kAlgoriddimBTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxTraktorMk2ATest,
        MIXXX_VINYL_TRAKTORSCRATCHMK2SIDEA,
        kTraktorMk2ATimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxTraktorMk2BTest,
        MIXXX_VINYL_TRAKTORSCRATCHMK2SIDEB,
        kTraktorMk2BTimecode);
VINYLCONTROL_TIMECODE_TESTS(VinylControlXwaxTraktorMk2CdTest,
        MIXXX_VINYL_TRAKTORSCRATCHMK2CD,
        kTraktorMk2CdTimecode);

} // namespace
