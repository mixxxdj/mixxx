#ifdef __BUNGEE__

// Integration tests for EngineBuffer with the Bungee keylock engine.
//
// These tests exercise the real EngineBufferScaleBungee worker publication and
// layout safety paths end-to-end without bypassing EngineBuffer's keylock
// selection in BungeeRapidReconfigurationAndEngineChanges.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <thread>

#include "control/controlobject.h"
#include "engine/bufferscalers/enginebufferscalebungee.h"
#include "engine/enginebuffer.h"
#include "test/mockedenginebackendtest.h"
#include "test/signalpathtest.h"
#include "track/track.h"
#include "util/fpclassify.h"

namespace {

bool spanHasInvalidSamples(std::span<const CSAMPLE> buf) {
    for (const CSAMPLE s : buf) {
        if (!util_isfinite(static_cast<double>(s))) {
            return true;
        }
    }
    return false;
}

} // namespace

#ifdef __STEM__
namespace {
constexpr std::size_t kLayoutTransitionFrames = 256;
constexpr std::size_t kStereoSamples = kLayoutTransitionFrames * 2;
constexpr CSAMPLE kPoison = 12345.0f;

class LayoutTestScaler final : public MockScaler {
  public:
    void resetCalls() {
        m_scaleBufferCalls = 0;
    }

    double scaleBuffer(CSAMPLE* pOutput, SINT bufferSize) override {
        ++m_scaleBufferCalls;
        std::fill_n(pOutput, bufferSize, 1.0f);
        return static_cast<double>(bufferSize / getOutputSignal().getChannelCount());
    }

    int scaleBufferCalls() const {
        return m_scaleBufferCalls;
    }

  private:
    int m_scaleBufferCalls = 0;
};
} // namespace

class EngineBufferBungeeLayoutTest : public BaseSignalPathTest {
  protected:
    static TrackPointer makeTrack(mixxx::audio::ChannelCount channelCount) {
        auto pTrack = Track::newTemporary();
        pTrack->setAudioProperties(
                channelCount,
                mixxx::audio::SampleRate(44100),
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromSeconds(60));
        pTrack->trySetBpm(128.0);
        return pTrack;
    }

    static bool hasOnlyFiniteNonPoisonSamples(
            std::span<const CSAMPLE> samples) {
        return std::all_of(samples.begin(), samples.end(), [](CSAMPLE sample) {
            return util_isfinite(static_cast<double>(sample)) && sample != kPoison;
        });
    }

    void addStemHandles() {
        for (int stemIdx = 0; stemIdx < mixxx::kMaxSupportedStems; ++stemIdx) {
            const auto stemHandleGroup = m_pEngineMixer->registerChannelGroup(
                    EngineDeck::getGroupForStem(m_pChannel1->getGroup(), stemIdx));
            m_pChannel1->addStemHandle(stemHandleGroup);
        }
    }

    void warmScaler(EngineBuffer* pEngineBuffer,
            LayoutTestScaler* pScaler,
            mixxx::audio::ChannelCount channelCount,
            std::size_t outputBufferSize) {
        pScaler->setSignal(mixxx::audio::SampleRate(44100), channelCount);
        pEngineBuffer->setScalerForTest(pScaler, pScaler);
        ControlObject::set(ConfigKey(m_sGroup1, QStringLiteral("play")), 1.0);
        std::array<CSAMPLE, kStereoSamples> output;
        std::fill(output.begin(), output.end(), kPoison);
        pScaler->resetCalls();
        m_pChannel1->process(output.data(), outputBufferSize);
        ASSERT_GT(pScaler->scaleBufferCalls(), 0);
        ASSERT_TRUE(hasOnlyFiniteNonPoisonSamples(
                std::span<const CSAMPLE>(output.data(), outputBufferSize)));
    }

    void assertStaleLayoutIsCleared(EngineBuffer* pEngineBuffer,
            LayoutTestScaler* pScaler,
            TrackPointer pNewTrack,
            mixxx::audio::ChannelCount oldChannelCount,
            mixxx::audio::ChannelCount newChannelCount,
            std::size_t outputBufferSize) {
        pEngineBuffer->loadFakeTrack(pNewTrack, true);
        ControlObject::set(ConfigKey(m_sGroup1, QStringLiteral("play")), 1.0);
        ASSERT_EQ(pEngineBuffer->getChannelCount(), newChannelCount);
        ASSERT_EQ(pScaler->getOutputSignal().getChannelCount(), oldChannelCount);

        std::array<CSAMPLE, kStereoSamples> output;
        std::fill(output.begin(), output.end(), kPoison);
        pScaler->resetCalls();
        const double playPosBefore = pEngineBuffer->getPlayPos().value();
        m_pChannel1->process(output.data(), outputBufferSize);
        const double playPosAfter = pEngineBuffer->getPlayPos().value();

        ASSERT_EQ(pScaler->scaleBufferCalls(), 0);
        ASSERT_TRUE(hasOnlyFiniteNonPoisonSamples(
                std::span<const CSAMPLE>(output.data(), outputBufferSize)));
        ASSERT_GE(playPosAfter, playPosBefore);
    }
};

TEST_F(EngineBufferBungeeLayoutTest, StaleScalerLayoutIsClearedBothDirections) {
    const auto pStereoTrack = makeTrack(mixxx::audio::ChannelCount::stereo());
    const auto pStemTrack = makeTrack(mixxx::audio::ChannelCount::stem());
    EngineBuffer* const pEngineBuffer = m_pChannel1->getEngineBuffer();
    LayoutTestScaler scaler;

    ControlObject::set(ConfigKey(QStringLiteral("[App]"), QStringLiteral("keylock_engine")),
            static_cast<double>(EngineBuffer::KeylockEngine::Bungee));
    ControlObject::set(ConfigKey(m_sGroup1, QStringLiteral("keylock")), 1.0);
    addStemHandles();

    pEngineBuffer->loadFakeTrack(pStereoTrack, true);
    warmScaler(pEngineBuffer,
            &scaler,
            mixxx::audio::ChannelCount::stereo(),
            kStereoSamples);
    assertStaleLayoutIsCleared(pEngineBuffer,
            &scaler,
            pStemTrack,
            mixxx::audio::ChannelCount::stereo(),
            mixxx::audio::ChannelCount::stem(),
            kStereoSamples);

    warmScaler(pEngineBuffer,
            &scaler,
            mixxx::audio::ChannelCount::stem(),
            kStereoSamples);
    assertStaleLayoutIsCleared(pEngineBuffer,
            &scaler,
            pStereoTrack,
            mixxx::audio::ChannelCount::stem(),
            mixxx::audio::ChannelCount::stereo(),
            kStereoSamples);
}
#endif // __STEM__

class EngineBufferBungeeTest : public BaseSignalPathTest {
  protected:
    void SetUp() override {
        BaseSignalPathTest::SetUp();
        m_pTrack1 = m_pMixerDeck1->loadFakeTrack(false, 128.0);
        ControlObject::set(ConfigKey(m_sGroup1, "play"), 1.0);
        ProcessBuffer();
    }

    void selectEngine(EngineBuffer::KeylockEngine eng) {
        ControlObject::set(ConfigKey(QStringLiteral("[App]"), QStringLiteral("keylock_engine")),
                static_cast<double>(eng));
    }

    void setKeylock(bool on) {
        ControlObject::set(ConfigKey(m_sGroup1, "keylock"), on ? 1.0 : 0.0);
    }

    bool processFinite(int n) {
        for (int i = 0; i < n; ++i) {
            ProcessBuffer();
            if (spanHasInvalidSamples(m_pEngineMixer->getMainBuffer())) {
                return false;
            }
        }
        return true;
    }

    TrackPointer m_pTrack1;
};

// Repeatedly publish new sample-rate/channel-compatible Bungee states while
// changing the selected keylock engine. This drives the worker's retired-state
// acknowledgement path deterministically through callback boundaries.
TEST_F(EngineBufferBungeeTest, BungeeRapidReconfigurationAndEngineChanges) {
    setKeylock(true);

    const ConfigKey sampleRateKey(QStringLiteral("[App]"),
            QStringLiteral("samplerate"));
    EngineBuffer* pEB = m_pChannel1->getEngineBuffer();
    const auto* pInitialState = pEB->m_pBungeePublishedState.load(
            std::memory_order_seq_cst);
    ASSERT_NE(nullptr, pInitialState);
    const auto initialStateAddress =
            reinterpret_cast<std::uintptr_t>(pInitialState);

    for (int i = 0; i < 24; ++i) {
        ControlObject::set(sampleRateKey, i % 2 == 0 ? 44100.0 : 48000.0);
        selectEngine(i % 3 == 0
                        ? EngineBuffer::KeylockEngine::Bungee
                        : EngineBuffer::KeylockEngine::SoundTouch);
        EXPECT_TRUE(processFinite(2))
                << "Invalid audio during reconfiguration " << i;
    }

    selectEngine(EngineBuffer::KeylockEngine::Bungee);
    EXPECT_TRUE(processFinite(4));

    const auto waitForPublishedState = [&](int expectedSampleRate) {
        for (int i = 0; i < 500; ++i) {
            const auto* pPublishedState = pEB->m_pBungeePublishedState.load(
                    std::memory_order_seq_cst);
            if (pPublishedState &&
                    pPublishedState->sampleRate == expectedSampleRate &&
                    pPublishedState->channelCount == 2) {
                ProcessBuffer();
                const auto* pSelectedState =
                        pEB->m_pBungeePublishedState.load(
                                std::memory_order_seq_cst);
                if (pSelectedState == pPublishedState &&
                        pEB->m_pScale == pPublishedState->pScaler) {
                    return true;
                }
            } else {
                ProcessBuffer();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };

    ASSERT_TRUE(waitForPublishedState(48000));
    const auto* pPublished48000 = pEB->m_pBungeePublishedState.load(
            std::memory_order_seq_cst);
    ASSERT_NE(nullptr, pPublished48000);
    const auto published48000Address =
            reinterpret_cast<std::uintptr_t>(pPublished48000);
    EXPECT_NE(initialStateAddress, published48000Address);

    ControlObject::set(sampleRateKey, 44100.0);
    selectEngine(EngineBuffer::KeylockEngine::Bungee);
    ASSERT_TRUE(waitForPublishedState(44100));
    const auto* pPublished44100 = pEB->m_pBungeePublishedState.load(
            std::memory_order_seq_cst);
    ASSERT_NE(nullptr, pPublished44100);
    const auto published44100Address =
            reinterpret_cast<std::uintptr_t>(pPublished44100);
    EXPECT_NE(published48000Address, published44100Address);
}

#endif // __BUNGEE__
