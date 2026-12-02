#include "engine/controls/bpmcontrol.h"

#include <gtest/gtest.h>

#include <QScopedPointer>
#include <QtDebug>

#include "audio/types.h"
#include "control/controlobject.h"
#include "control/controlpushbutton.h"
#include "muxxxtest.h"
#include "track/beats.h"
#include "track/track.h"

class BpmControlTest : public MuxxxTest {
};

TEST_F(BpmControlTest, ShortestPercentageChange) {
    const double kEpsilon = 0.0000000001;
    EXPECT_NEAR(-0.02, BpmControl::shortestPercentageChange(0.01, 0.99), kEpsilon);
    EXPECT_NEAR(0.02, BpmControl::shortestPercentageChange(0.99, 0.01), kEpsilon);
    EXPECT_NEAR(0.40, BpmControl::shortestPercentageChange(0.80, 0.20), kEpsilon);
    EXPECT_NEAR(-0.40, BpmControl::shortestPercentageChange(0.20, 0.80), kEpsilon);
}

TEST_F(BpmControlTest, BeatContext_BeatGrid) {
    constexpr auto sampleRate = muxxx::audio::SampleRate(44100);

    TrackPointer pTrack = Track::newTemporary();
    pTrack->setAudioProperties(
            muxxx::audio::ChannelCount(2),
            muxxx::audio::SampleRate(sampleRate),
            muxxx::audio::Bitrate(),
            muxxx::Duration::fromSeconds(180));

    const auto bpm = muxxx::Bpm(60.0);
    const muxxx::audio::FrameDiff_t expectedBeatLengthFrames = (60.0 * sampleRate / bpm.value());

    const muxxx::BeatsPointer pBeats = muxxx::Beats::fromConstTempo(
            pTrack->getSampleRate(), muxxx::audio::kStartFramePos, bpm);

    // On a beat.
    muxxx::audio::FramePos prevBeatPosition;
    muxxx::audio::FramePos nextBeatPosition;
    muxxx::audio::FrameDiff_t beatLengthFrames;
    double beatPercentage;
    EXPECT_TRUE(BpmControl::getBeatContext(pBeats,
            muxxx::audio::kStartFramePos,
            &prevBeatPosition,
            &nextBeatPosition,
            &beatLengthFrames,
            &beatPercentage));
    EXPECT_EQ(muxxx::audio::kStartFramePos, prevBeatPosition);
    EXPECT_EQ(muxxx::audio::FramePos{beatLengthFrames}, nextBeatPosition);
    EXPECT_DOUBLE_EQ(expectedBeatLengthFrames, beatLengthFrames);
    EXPECT_DOUBLE_EQ(0.0, beatPercentage);
}
