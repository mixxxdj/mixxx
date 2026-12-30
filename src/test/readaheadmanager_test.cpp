#include <gtest/gtest.h>

#include <QtDebug>
#include <QScopedPointer>

#include "engine/cachingreader/cachingreader.h"
#include "control/controlobject.h"
#include "engine/controls/loopingcontrol.h"
#include "engine/readaheadmanager.h"
#include "test/mixxxtest.h"
#include "util/assert.h"
#include "util/defs.h"
#include "util/sample.h"

namespace {
const QString kGroup = "[test]";
} // namespace

class StubReader : public CachingReader {
  public:
    StubReader()
            : CachingReader(kGroup, UserSettingsPointer(), mixxx::audio::ChannelCount::stereo()) {
    }

    CachingReader::ReadResult read(SINT startSample,
            SINT numSamples,
            bool reverse,
            CSAMPLE* buffer,
            mixxx::audio::ChannelCount channelCount) override {
        Q_UNUSED(startSample);
        Q_UNUSED(reverse);
        Q_UNUSED(channelCount);
        SampleUtil::clear(buffer, numSamples);
        return CachingReader::ReadResult::AVAILABLE;
    }
};

class StubLoopControl : public LoopingControl {
  public:
    StubLoopControl()
            : LoopingControl(kGroup, UserSettingsPointer()) {
    }

    void pushTriggerReturnValue(double value) {
        m_triggerReturnValues.push_back(
                mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(value));
    }

    void pushTargetReturnValue(double value) {
        m_targetReturnValues.push_back(
                mixxx::audio::FramePos::fromEngineSamplePosMaybeInvalid(value));
    }

    mixxx::audio::FramePos nextTrigger(bool reverse,
            mixxx::audio::FramePos currentPosition,
            mixxx::audio::FramePos* pTargetPosition) override {
        Q_UNUSED(reverse);
        Q_UNUSED(currentPosition);
        Q_UNUSED(pTargetPosition);
        RELEASE_ASSERT(!m_targetReturnValues.isEmpty());
        *pTargetPosition = m_targetReturnValues.takeFirst();
        RELEASE_ASSERT(!m_triggerReturnValues.isEmpty());
        return m_triggerReturnValues.takeFirst();
    }

  protected:
    QList<mixxx::audio::FramePos> m_triggerReturnValues;
    QList<mixxx::audio::FramePos> m_targetReturnValues;
};

class ReadAheadManagerTest : public MixxxTest {
  public:
    ReadAheadManagerTest()
            : m_beatClosestCO(ConfigKey(kGroup, "beat_closest")),
              m_beatNextCO(ConfigKey(kGroup, "beat_next")),
              m_beatPrevCO(ConfigKey(kGroup, "beat_prev")),
              m_playCO(ConfigKey(kGroup, "play")),
              m_quantizeCO(ConfigKey(kGroup, "quantize")),
              m_repeatCO(ConfigKey(kGroup, "repeat")),
              m_slipEnabledCO(ConfigKey(kGroup, "slip_enabled")),
              m_trackSamplesCO(ConfigKey(kGroup, "track_samples")),
              m_pBuffer(SampleUtil::alloc(MAX_BUFFER_LEN)) {
    }

  protected:
    void SetUp() override {
        SampleUtil::clear(m_pBuffer, MAX_BUFFER_LEN);
        m_pReader.reset(new StubReader());
        m_pLoopControl.reset(new StubLoopControl());
        m_pReadAheadManager.reset(new ReadAheadManager(m_pReader.data(),
                                                       m_pLoopControl.data()));
    }

    ControlObject m_beatClosestCO;
    ControlObject m_beatNextCO;
    ControlObject m_beatPrevCO;
    ControlObject m_playCO;
    ControlObject m_quantizeCO;
    ControlObject m_repeatCO;
    ControlObject m_slipEnabledCO;
    ControlObject m_trackSamplesCO;
    CSAMPLE* m_pBuffer;
    QScopedPointer<StubReader> m_pReader;
    QScopedPointer<StubLoopControl> m_pLoopControl;
    QScopedPointer<ReadAheadManager> m_pReadAheadManager;
};

TEST_F(ReadAheadManagerTest, FractionalFrameLoop) {
    // If we are in reverse, a loop is enabled, and the current playposition
    // is before of the loop, we should seek to the out point of the loop.
    m_pReadAheadManager->notifySeek(0.5);
    // Trigger value means, the sample that triggers the loop (loop in)
    m_pLoopControl->pushTriggerReturnValue(20.2);
    m_pLoopControl->pushTriggerReturnValue(20.2);
    m_pLoopControl->pushTriggerReturnValue(20.2);
    m_pLoopControl->pushTriggerReturnValue(20.2);
    m_pLoopControl->pushTriggerReturnValue(20.2);
    m_pLoopControl->pushTriggerReturnValue(20.2);
    // Process value is the sample we should seek to.
    m_pLoopControl->pushTargetReturnValue(3.3);
    m_pLoopControl->pushTargetReturnValue(3.3);
    m_pLoopControl->pushTargetReturnValue(3.3);
    m_pLoopControl->pushTargetReturnValue(3.3);
    m_pLoopControl->pushTargetReturnValue(3.3);
    m_pLoopControl->pushTargetReturnValue(kNoTrigger);
    // read from start to loop trigger, overshoot 0.3
    EXPECT_EQ(20,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 100, mixxx::audio::ChannelCount::stereo()));
    // read loop
    EXPECT_EQ(18,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 80, mixxx::audio::ChannelCount::stereo()));
    // read loop
    EXPECT_EQ(16,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 62, mixxx::audio::ChannelCount::stereo()));
    // read loop
    EXPECT_EQ(18,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 46, mixxx::audio::ChannelCount::stereo()));
    // read loop
    EXPECT_EQ(16,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 28, mixxx::audio::ChannelCount::stereo()));
    // read loop
    EXPECT_EQ(12,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 12, mixxx::audio::ChannelCount::stereo()));

    // start 0.5 to 20.2 = 19.7
    // loop 3.3 to 20.2 = 16.9
    // 100 - 19,7 - 4 * 16,9 = 12,7
    // 12.7 + 3.3 = 16

    // The rounding error must not exceed a half frame (one samples in stereo)
    EXPECT_NEAR(16, m_pReadAheadManager->getPlaypos(), 1);
}

TEST_F(ReadAheadManagerTest, RepeatExactBoundaryWrapAround) {
    m_pReadAheadManager->notifySeek(80.0);
    m_pLoopControl->pushTriggerReturnValue(100.0);
    m_pLoopControl->pushTargetReturnValue(0.0);

    EXPECT_EQ(20,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 20, mixxx::audio::ChannelCount::stereo()));
    EXPECT_DOUBLE_EQ(0.0, m_pReadAheadManager->getPlaypos());
    EXPECT_DOUBLE_EQ(0.0, m_pReadAheadManager->getFilePlaypositionFromLog(80.0, 20.0));

    m_pReadAheadManager->notifySeek(80.0);
    m_pLoopControl->pushTriggerReturnValue(100.0);
    m_pLoopControl->pushTargetReturnValue(0.0);
    m_pLoopControl->pushTriggerReturnValue(100.0);
    m_pLoopControl->pushTargetReturnValue(0.0);

    EXPECT_EQ(20,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 20, mixxx::audio::ChannelCount::stereo()));
    EXPECT_EQ(10,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 10, mixxx::audio::ChannelCount::stereo()));
    EXPECT_DOUBLE_EQ(0.0, m_pReadAheadManager->getFilePlaypositionFromLog(80.0, 20.0));
    EXPECT_DOUBLE_EQ(10.0, m_pReadAheadManager->getFilePlaypositionFromLog(0.0, 10.0));
}

TEST_F(ReadAheadManagerTest, RepeatFractionalOvershootForward) {
    m_pReadAheadManager->notifySeek(80.3);
    m_pLoopControl->pushTriggerReturnValue(100.0);
    m_pLoopControl->pushTargetReturnValue(0.0);

    EXPECT_EQ(20,
            m_pReadAheadManager->getNextSamples(
                    1.0, m_pBuffer, 40, mixxx::audio::ChannelCount::stereo()));
    EXPECT_NEAR(0.3, m_pReadAheadManager->getPlaypos(), 1e-9);

    const double posBeforeWrap = m_pReadAheadManager->getFilePlaypositionFromLog(80.3, 19.6);
    EXPECT_NEAR(99.9, posBeforeWrap, 1e-9);

    const double posAfterWrap = m_pReadAheadManager->getFilePlaypositionFromLog(posBeforeWrap, 0.2);
    EXPECT_NEAR(0.1, posAfterWrap, 1e-9);

    const double posAfterOvershoot =
            m_pReadAheadManager->getFilePlaypositionFromLog(posAfterWrap, 0.2);
    EXPECT_NEAR(0.3, posAfterOvershoot, 1e-9);
}

TEST_F(ReadAheadManagerTest, RepeatFractionalOvershootReverse) {
    m_pLoopControl->setFrameInfo(mixxx::audio::kStartFramePos,
            mixxx::audio::FramePos(50.0),
            mixxx::audio::SampleRate(44100));
    m_pReadAheadManager->notifySeek(19.7);
    m_pLoopControl->pushTriggerReturnValue(0.0);
    m_pLoopControl->pushTargetReturnValue(100.0);

    EXPECT_EQ(20,
            m_pReadAheadManager->getNextSamples(
                    -1.0, m_pBuffer, 40, mixxx::audio::ChannelCount::stereo()));
    EXPECT_NEAR(99.7, m_pReadAheadManager->getPlaypos(), 1e-9);

    const double posAfterWrap = m_pReadAheadManager->getFilePlaypositionFromLog(19.7, 19.8);
    EXPECT_NEAR(99.9, posAfterWrap, 1e-9);

    const double posAfterOvershoot =
            m_pReadAheadManager->getFilePlaypositionFromLog(posAfterWrap, 0.2);
    EXPECT_NEAR(99.7, posAfterOvershoot, 1e-9);
}
