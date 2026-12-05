#ifdef __BUNGEE__

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "engine/bufferscalers/enginebufferscalebungee.h"
#include "engine/readaheadmanager.h"
#include "util/fpclassify.h"
#include "util/sample.h"

namespace {

constexpr int kSampleRate = 44100;
constexpr double kPi = 3.14159265358979323846;

class ToneReadAhead final : public ReadAheadManager {
  public:
    explicit ToneReadAhead(SINT startFrame = 0)
            : m_cursorFrame(startFrame) {
    }

    SINT getNextSamples(double dRate,
            CSAMPLE* pOutput,
            SINT samples,
            mixxx::audio::ChannelCount channels) override {
        EXPECT_EQ(samples % channels, 0);
        if (m_zeroReadsRemaining > 0) {
            --m_zeroReadsRemaining;
            return 0;
        }
        const SINT frames = samples / static_cast<SINT>(channels);
        const int chCount = static_cast<int>(channels);
        const SINT step = dRate < 0.0 ? -1 : 1;
        for (SINT frame = 0; frame < frames; ++frame) {
            const double t = static_cast<double>(m_cursorFrame) / kSampleRate;
            const CSAMPLE value = static_cast<CSAMPLE>(
                    0.5 * std::sin(2.0 * kPi * 440.0 * t));
            for (int ch = 0; ch < chCount; ++ch) {
                pOutput[frame * chCount + ch] = value;
            }
            m_cursorFrame += step;
        }
        return samples;
    }

    SINT cursorFrame() const {
        return m_cursorFrame;
    }

    void seekFrame(SINT frame) {
        m_cursorFrame = frame;
    }

    void injectZeroReads(int count) {
        m_zeroReadsRemaining = count;
    }

  private:
    SINT m_cursorFrame;
    int m_zeroReadsRemaining{0};
};

class SilenceAdvancingReadAhead final : public ReadAheadManager {
  public:
    SINT getNextSamples(double dRate,
            CSAMPLE* pOutput,
            SINT samples,
            mixxx::audio::ChannelCount channels) override {
        Q_UNUSED(dRate);
        EXPECT_EQ(samples % channels, 0);
        SampleUtil::clear(pOutput, samples);
        m_advancedFrames += samples / static_cast<SINT>(channels);
        return samples;
    }

    SINT advancedFrames() const {
        return m_advancedFrames;
    }

  private:
    SINT m_advancedFrames{0};
};

double goertzelPower(const std::vector<CSAMPLE>& mono, double hz) {
    const double coeff = 2.0 * std::cos(2.0 * kPi * hz / kSampleRate);
    double s1 = 0.0;
    double s2 = 0.0;
    for (CSAMPLE x : mono) {
        const double s0 = static_cast<double>(x) + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2);
}

} // namespace

TEST(EngineBufferScaleBungeeTest, TempoAndPitchIndependentWithExactSourceAccounting) {
    constexpr SINT kCallbackFrames = 256;
    constexpr SINT kTotalFrames = 2 * kSampleRate;

    auto runCase = [&](double baseRate, double tempo, double pitch) {
        ToneReadAhead readAhead;
        EngineBufferScaleBungee scaler(&readAhead);
        scaler.setSignal(mixxx::audio::SampleRate(kSampleRate),
                mixxx::audio::ChannelCount::stereo());
        double tempoArg = tempo;
        double pitchArg = pitch;
        scaler.setScaleParameters(baseRate, &tempoArg, &pitchArg);

        std::vector<CSAMPLE> mono;
        mono.reserve(kTotalFrames);
        std::array<CSAMPLE, kCallbackFrames * 2> output{};
        double sourceFrames = 0.0;
        for (SINT done = 0; done < kTotalFrames; done += kCallbackFrames) {
            const SINT frames = std::min(kCallbackFrames, kTotalFrames - done);
            sourceFrames += scaler.scaleBuffer(output.data(), frames * 2);
            for (SINT i = 0; i < frames; ++i) {
                EXPECT_TRUE(util_isfinite(static_cast<double>(output[i * 2])));
                EXPECT_TRUE(util_isfinite(static_cast<double>(output[i * 2 + 1])));
                mono.push_back(output[i * 2]);
            }
        }
        return std::pair{mono, sourceFrames};
    };

    const auto [keylockedAudio, keylockedSource] = runCase(1.0, 0.85, 1.0);
    EXPECT_NEAR(keylockedSource, kTotalFrames * 0.85, 1.0);
    std::vector<CSAMPLE> steadyKeylocked(
            keylockedAudio.begin() + kSampleRate / 2, keylockedAudio.end());
    EXPECT_GT(goertzelPower(steadyKeylocked, 440.0),
            goertzelPower(steadyKeylocked, 374.0) * 100.0);

    const auto [pitchedAudio, pitchedSource] = runCase(1.0, 0.85, 1.25);
    EXPECT_NEAR(pitchedSource, kTotalFrames * 0.85, 1.0);
    std::vector<CSAMPLE> steadyPitched(
            pitchedAudio.begin() + kSampleRate / 2, pitchedAudio.end());
    EXPECT_GT(goertzelPower(steadyPitched, 550.0),
            goertzelPower(steadyPitched, 440.0) * 100.0);

    const auto [nonUnityAudio, nonUnitySource] = runCase(1.125, 0.85, 1.0);
    Q_UNUSED(nonUnityAudio);
    EXPECT_NEAR(nonUnitySource, kTotalFrames * 1.125 * 0.85, 1.0);
}

TEST(EngineBufferScaleBungeeTest, ReversePlaybackAndDirectionSwitchStayFinite) {
    ToneReadAhead readAhead(kSampleRate * 4);
    EngineBufferScaleBungee scaler(&readAhead);
    scaler.setSignal(mixxx::audio::SampleRate(kSampleRate),
            mixxx::audio::ChannelCount::stereo());

    double tempo = -0.85;
    double pitch = 1.0;
    scaler.setScaleParameters(1.0, &tempo, &pitch);

    std::array<CSAMPLE, 512> output{};
    double reverseSource = 0.0;
    double energy = 0.0;
    for (int i = 0; i < 64; ++i) {
        reverseSource += scaler.scaleBuffer(output.data(), output.size());
        for (CSAMPLE sample : output) {
            ASSERT_TRUE(util_isfinite(static_cast<double>(sample)));
            energy += static_cast<double>(sample) * static_cast<double>(sample);
        }
    }
    EXPECT_NEAR(reverseSource, 64 * 256 * 0.85, 1.0);
    EXPECT_LT(readAhead.cursorFrame(), kSampleRate * 4);
    EXPECT_GT(energy, 1.0);

    // Reverse back to forward and verify continuity without NaN/Inf.
    const SINT cursorBeforeForward = readAhead.cursorFrame();
    tempo = 1.0;
    scaler.setScaleParameters(1.0, &tempo, &pitch);
    double forwardSource = 0.0;
    for (int i = 0; i < 32; ++i) {
        forwardSource += scaler.scaleBuffer(output.data(), output.size());
        ASSERT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
            return util_isfinite(static_cast<double>(sample));
        }));
    }
    EXPECT_NEAR(forwardSource, 32 * 256 * 1.0, 1.0);
    EXPECT_GT(readAhead.cursorFrame(), cursorBeforeForward);
}

TEST(EngineBufferScaleBungeeTest, HighRateAndSeekClearMaintainWindowBounds) {
    ToneReadAhead readAhead;
    EngineBufferScaleBungee scaler(&readAhead);
    scaler.setSignal(mixxx::audio::SampleRate(kSampleRate),
            mixxx::audio::ChannelCount::stereo());

    double tempo = 8.0;
    double pitch = 1.0;
    scaler.setScaleParameters(1.0, &tempo, &pitch);

    std::array<CSAMPLE, 1024> output{};
    double highRateSource = 0.0;
    for (int i = 0; i < 32; ++i) {
        highRateSource += scaler.scaleBuffer(output.data(), output.size());
        ASSERT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
            return util_isfinite(static_cast<double>(sample));
        }));
    }
    EXPECT_NEAR(highRateSource, 32 * 512 * 8.0, 2.0);
    EXPECT_GT(readAhead.cursorFrame(), 100000);

    // Seek and clear must resume cleanly from the new source frame.
    readAhead.seekFrame(kSampleRate * 2);
    scaler.clear();
    tempo = 1.0;
    scaler.setScaleParameters(1.0, &tempo, &pitch);
    const double postSeekSource = scaler.scaleBuffer(output.data(), output.size());
    EXPECT_NEAR(postSeekSource, 512.0, 1.0);
    EXPECT_GT(readAhead.cursorFrame(), kSampleRate * 2);
    EXPECT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
        return util_isfinite(static_cast<double>(sample));
    }));
}

TEST(EngineBufferScaleBungeeTest, CacheMissAdvancesAndTransientZeroReadRecovers) {
    SilenceAdvancingReadAhead silenceReadAhead;
    EngineBufferScaleBungee silenceScaler(&silenceReadAhead);
    silenceScaler.setSignal(mixxx::audio::SampleRate(kSampleRate),
            mixxx::audio::ChannelCount::stereo());
    double tempo = 1.0;
    double pitch = 1.0;
    silenceScaler.setScaleParameters(1.0, &tempo, &pitch);
    std::array<CSAMPLE, 1024> output{};

    double silenceSource = 0.0;
    for (int callback = 0; callback < 16; ++callback) {
        silenceSource += silenceScaler.scaleBuffer(output.data(), output.size());
        ASSERT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
            return util_isfinite(static_cast<double>(sample));
        }));
    }
    EXPECT_GT(silenceSource, 0.0);
    EXPECT_GT(silenceReadAhead.advancedFrames(), 0);

    ToneReadAhead transientReadAhead;
    EngineBufferScaleBungee retryScaler(&transientReadAhead);
    retryScaler.setSignal(mixxx::audio::SampleRate(kSampleRate),
            mixxx::audio::ChannelCount::stereo());
    tempo = 0.85;
    pitch = 1.0;
    retryScaler.setScaleParameters(1.0, &tempo, &pitch);
    // Inject enough consecutive zero reads to exhaust one callback's zero-read
    // budget, then verify the next callback completes the pending grain.
    transientReadAhead.injectZeroReads(64);
    const double missedSource = retryScaler.scaleBuffer(output.data(), output.size());
    EXPECT_EQ(missedSource, 0.0);
    EXPECT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
        return sample == 0.0f;
    }));

    const double recoveredSource = retryScaler.scaleBuffer(output.data(), output.size());
    EXPECT_NEAR(recoveredSource, 512.0 * 0.85, 1.0);
    EXPECT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
        return util_isfinite(static_cast<double>(sample));
    }));
}

#endif // __BUNGEE__
