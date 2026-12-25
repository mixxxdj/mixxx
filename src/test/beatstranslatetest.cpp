#include <cmath>
#include <memory>

#include "engine/sync/syncable.h"
#include "test/mockedenginebackendtest.h"
#include "track/beats.h"

class BeatsTranslateTest : public MockedEngineBackendTest {
};

TEST_F(BeatsTranslateTest, SimpleTranslateMatch) {
    ControlObject::set(ConfigKey(m_sGroup1, QStringLiteral("quantize")), 0);
    ControlObject::set(ConfigKey(m_sGroup2, QStringLiteral("quantize")), 0);
    // Set up BeatGrids for decks 1 and 2.
    const auto bpm = mixxx::Bpm(60.0);
    constexpr auto firstBeat = mixxx::audio::kStartFramePos;
    auto grid1 = mixxx::Beats::fromConstTempo(
            m_pTrack1->getSampleRate(), firstBeat, bpm);
    m_pTrack1->trySetBeats(grid1);
    ASSERT_DOUBLE_EQ(firstBeat.value(),
            grid1->findClosestBeat(mixxx::audio::kStartFramePos).value());

    auto grid2 = mixxx::Beats::fromConstTempo(
            m_pTrack2->getSampleRate(), firstBeat, bpm);
    m_pTrack2->trySetBeats(grid2);
    ASSERT_DOUBLE_EQ(firstBeat.value(),
            grid2->findClosestBeat(mixxx::audio::kStartFramePos).value());

    // Seek deck 1 forward a bit.
    const auto seekPosition = mixxx::audio::FramePos{1111.0};
    m_pChannel1->getEngineBuffer()->seekAbs(seekPosition);
    ProcessBuffer();
    EXPECT_TRUE(m_pChannel1->getEngineBuffer()->getVisualPlayPos() > 0);

    // Make both decks playing.
    ControlObject::getControl(m_sGroup1, "play")->set(1.0);
    ControlObject::getControl(m_sGroup2, "play")->set(1.0);
    ProcessBuffer();
    // Manually set the "bpm" control... I would like to figure out why this
    // doesn't get set naturally, but this will do for now.
    auto pBpm1 = std::make_unique<ControlProxy>(m_sGroup1, "bpm");
    auto pBpm2 = std::make_unique<ControlProxy>(m_sGroup1, "bpm");
    pBpm1->set(bpm.value());
    pBpm2->set(bpm.value());
    ProcessBuffer();

    // Push the button on deck 2.
    auto pTranslateMatchAlignment = std::make_unique<ControlProxy>(
        m_sGroup2, "beats_translate_match_alignment");
    pTranslateMatchAlignment->set(1.0);
    ProcessBuffer();

    // Deck 1 is +seekPosition away from its closest beat (which is at 0).
    // Deck 2 was left at 0. We translated grid 2 so that it is also +seekPosition
    // away from its closest beat, so that beat should be at -seekPosition.
    mixxx::BeatsPointer pBeats = m_pTrack2->getBeats();
    EXPECT_FRAMEPOS_EQ(seekPosition * -1, pBeats->findClosestBeat(mixxx::audio::kStartFramePos));
}

TEST_F(BeatsTranslateTest, BeatsUndoTest) {
    const auto bpm60 = mixxx::Bpm(60.0);
    const auto origin123 = mixxx::audio::FramePos{123.0};
    auto grid = mixxx::Beats::fromConstTempo(
            m_pTrack1->getSampleRate(), mixxx::audio::kStartFramePos, bpm60);
    m_pTrack1->trySetBeats(grid);
    EXPECT_FRAMEPOS_EQ(mixxx::audio::kStartFramePos, mixxx::audio::kStartFramePos);

    auto pBpm = std::make_unique<ControlProxy>(m_sGroup1, "bpm");
    auto pBeatsTranslateCurPos =
            std::make_unique<ControlProxy>(m_sGroup1, "beats_translate_curpos");
    auto pBeatsUndo = std::make_unique<ControlProxy>(m_sGroup1, "beats_undo_adjustment");
    pBpm->set(bpm60.value());
    m_pChannel1->getEngineBuffer()->seekAbs(origin123);
    ProcessBuffer(); // first process to schedule seek in a stopped deck
    ProcessBuffer(); // then seek
    // Beats undo ignores changes done in quick succession (ignore delay is 800 millis),
    // so after the each set of beat changes, the newest item in the undo stack
    QTest::qSleep(810);

    // Populate the beats_undo stack with 10 "beats_translate_curpos" actions at
    // different positions.
    // should be the state from before the sequence.
    // In order to have a before state, we translate the beats to 123.
    pBeatsTranslateCurPos->set(1.0);
    pBeatsTranslateCurPos->set(0.0);
    // Now sleep so only the steps of the sequence are recognized as quick actions.
    auto newSeekPosition = m_pChannel1->getEngineBuffer()->getExactPlayPos();
    EXPECT_FRAMEPOS_EQ(origin123, newSeekPosition);
    QTest::qSleep(810);

    for (int i = 0; i < 5; i++) {
        newSeekPosition += 5.0;
        m_pChannel1->getEngineBuffer()->seekAbs(newSeekPosition);
        ProcessBuffer(); // first process to schedule seek in a stopped deck
        ProcessBuffer(); // then seek
        pBeatsTranslateCurPos->set(1.0);
        pBeatsTranslateCurPos->set(0.0);
    }

    // We should be at 148 now
    newSeekPosition = m_pChannel1->getEngineBuffer()->getExactPlayPos();
    const auto pos148 = mixxx::audio::FramePos{148.0};
    EXPECT_FRAMEPOS_EQ(newSeekPosition, pos148);

    // Sleep to keep the current state in the undo stack.
    QTest::qSleep(810);

    for (int i = 0; i < 5; i++) {
        newSeekPosition += 5.0;
        m_pChannel1->getEngineBuffer()->seekAbs(newSeekPosition);
        ProcessBuffer(); // first process to schedule seek in a stopped deck
        ProcessBuffer(); // then seek
        pBeatsTranslateCurPos->set(1.0);
        pBeatsTranslateCurPos->set(0.0);
    }
    // After this quick sequence we're at frame 173.
    newSeekPosition = m_pChannel1->getEngineBuffer()->getExactPlayPos();
    EXPECT_FRAMEPOS_EQ(newSeekPosition, mixxx::audio::FramePos{173.0});

    pBeatsUndo->set(1.0);
    pBeatsUndo->set(0.0);
    mixxx::BeatsPointer pBeats = m_pTrack1->getBeats();
    EXPECT_FRAMEPOS_EQ(pos148, pBeats->findClosestBeat(mixxx::audio::kStartFramePos));

    // Undo once more to get back to 123.
    pBeatsUndo->set(1.0);
    pBeatsUndo->set(0.0);
    pBeats = m_pTrack1->getBeats();
    EXPECT_FRAMEPOS_EQ(origin123, pBeats->findClosestBeat(mixxx::audio::kStartFramePos));
}

namespace {

// A beat at 120 BPM in the 44.1 kHz test tracks.
constexpr double kBeatLengthFrames = 22050.0;
// Off the beatgrid by a whole number of frames, so that aligning with it is
// exact.
constexpr double kOffGridFrames = 5000.0;
// The phase seek after an alignment moves a deck by at most half a frame,
// because the beat markers are at whole frames. A seek caused by a defect is
// at least a frame long.
constexpr double kMaxFrameEpsilon = 0.75;
// kMaxFrameEpsilon at 120 BPM.
constexpr double kMaxBeatDistanceEpsilon = kMaxFrameEpsilon / kBeatLengthFrames;
// The sync adjustment ignores phase errors up to this fraction of a beat
// (kErrorThreshold in BpmControl::calcSyncAdjustment()).
constexpr double kSyncPhaseDeadBand = 0.01;
// Buffers to process after an alignment before checking the play positions.
// A seek or a sync adjustment shows after the first buffer already; the
// margin covers a reaction delayed by a few callbacks.
constexpr int kBuffersAfterAlignment = 10;
// A deck that starts playing counts as audible for sync only from its second
// buffer on: EngineBuffer reads the main gain of its channel, which
// EngineMixer computes after processing the channel. Leader election prefers
// audible decks.
constexpr int kBuffersUntilAudible = 2;

} // namespace

class BeatsTranslateMatchAlignmentTest : public MockedEngineBackendTest {
  protected:
    static void set(const QString& group, const QString& item, double value) {
        ControlObject::set(ConfigKey(group, item), value);
    }

    static double get(const QString& group, const QString& item) {
        return ControlObject::get(ConfigKey(group, item));
    }

    static double beatDistance(const QString& group) {
        return get(group, "beat_distance");
    }

    static mixxx::audio::FrameDiff_t framesPerBuffer() {
        return kProcessBufferSize / mixxx::audio::ChannelCount::stereo();
    }

    EngineBuffer* engineBuffer(const QString& group) {
        return m_pEngineMixer->getChannel(group)->getEngineBuffer();
    }

    void processBuffers(int count) {
        for (int i = 0; i < count; ++i) {
            ProcessBuffer();
        }
    }

    void setUpBeatgrid(const TrackPointer& pTrack, mixxx::Bpm bpm) {
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(
                pTrack->getSampleRate(), mixxx::audio::kStartFramePos, bpm));
    }

    void setUpBeatgrids() {
        setUpBeatgrid(m_pTrack1, mixxx::Bpm(120.0));
        setUpBeatgrid(m_pTrack2, mixxx::Bpm(120.0));
    }

    void seekStoppedDeck(const QString& group, mixxx::audio::FramePos position) {
        engineBuffer(group)->seekAbs(position);
        ProcessBuffer();
    }

    void playSynced(const QString& group) {
        set(group, "quantize", 1.0);
        set(group, "sync_enabled", 1.0);
        set(group, "play", 1.0);
    }

    void assertSyncMode(const QString& group, SyncMode mode) {
        ASSERT_EQ(mode, static_cast<SyncMode>(get(group, "sync_mode")))
                << group.toStdString();
    }

    // Nudges a playing, synced deck with the jog wheel, far enough that its
    // user offset exceeds the dead band of the sync adjustment.
    void nudge(const QString& group) {
        set(group, "wheel", 0.4);
        processBuffers(10);
        set(group, "wheel", 0.0);
        ProcessBuffer();
        ASSERT_GT(std::abs(engineBuffer(group)->getUserOffset()), kSyncPhaseDeadBand);
    }

    void processUntilBeatDistance(const QString& group, double low, double high) {
        for (int i = 0; i < 1000; ++i) {
            const double distance = beatDistance(group);
            if (distance >= low && distance <= high) {
                return;
            }
            ProcessBuffer();
        }
        FAIL() << "Beat distance of " << group.toStdString() << " did not reach ["
               << low << ", " << high << "]";
    }

    void pressTranslateMatchAlignment(const QString& group) {
        set(group, "beats_translate_match_alignment", 1.0);
        set(group, "beats_translate_match_alignment", 0.0);
    }

    // Starts decks 1 and 2 synced at the same tempo, then slows deck 1 down
    // for one buffer so that it lags slightly behind the internal clock. The
    // lag stays below the phase error that sync tolerates, so that the sync
    // adjustment does not move either deck afterwards. Quantize is disabled
    // on deck 1, otherwise sync would put it back into phase.
    void setUpDeck1LaggingBehindClock() {
        setUpBeatgrids();
        playSynced(m_sGroup1);
        playSynced(m_sGroup2);
        processBuffers(kBuffersUntilAudible);

        set(m_sGroup1, "quantize", 0.0);
        set(m_sGroup1, "scratch2", 0.7);
        set(m_sGroup1, "scratch2_enable", 1.0);
        ProcessBuffer();
        set(m_sGroup1, "scratch2_enable", 0.0);
        ProcessBuffer();

        const double lag = beatDistance(m_sGroup2) - beatDistance(m_sGroup1);
        ASSERT_GT(lag, kMaxBeatDistanceEpsilon);
        ASSERT_LT(lag, kSyncPhaseDeadBand);
    }

    // Starts deck `leader` synced, then deck `follower`.
    void setUpLeaderAndFollower(const QString& leader, const QString& follower) {
        playSynced(leader);
        processBuffers(kBuffersUntilAudible);
        playSynced(follower);
        processBuffers(kBuffersUntilAudible);
        ASSERT_NO_FATAL_FAILURE(assertSyncMode(leader, SyncMode::LeaderSoft));
        ASSERT_NO_FATAL_FAILURE(assertSyncMode(follower, SyncMode::Follower));
    }

    // Expects that the deck advanced by the given number of buffers since it
    // was at `positionBefore`. Assumes a rate ratio of 1.
    void expectPlayedWithoutSeek(const QString& group,
            mixxx::audio::FramePos positionBefore,
            int buffers) {
        EXPECT_NEAR((positionBefore + buffers * framesPerBuffer()).value(),
                engineBuffer(group)->getExactPlayPos().value(),
                kMaxFrameEpsilon)
                << group.toStdString();
    }

    // Presses beats_translate_match_alignment on deck 2, processes
    // kBuffersAfterAlignment buffers, and expects that neither deck was
    // seeked.
    void alignDeck2AndExpectNoSeek() {
        const auto position1Before = engineBuffer(m_sGroup1)->getExactPlayPos();
        const auto position2Before = engineBuffer(m_sGroup2)->getExactPlayPos();
        pressTranslateMatchAlignment(m_sGroup2);
        processBuffers(kBuffersAfterAlignment);
        expectPlayedWithoutSeek(m_sGroup1, position1Before, kBuffersAfterAlignment);
        expectPlayedWithoutSeek(m_sGroup2, position2Before, kBuffersAfterAlignment);
    }

    // Presses beats_translate_match_alignment on the deck and expects that
    // this changes neither its beatgrid nor its user offset, and that the deck
    // keeps playing (or stays stopped) without a seek.
    void expectAlignmentDoesNothing(const QString& group) {
        EngineBuffer* pEngineBuffer = engineBuffer(group);
        const TrackPointer pTrack = pEngineBuffer->getLoadedTrack();
        const mixxx::BeatsPointer pBeatsBefore = pTrack->getBeats();
        const double userOffsetBefore = pEngineBuffer->getUserOffset();
        const auto positionBefore = pEngineBuffer->getExactPlayPos();
        const double play = get(group, "play");

        pressTranslateMatchAlignment(group);
        ProcessBuffer();

        EXPECT_EQ(pBeatsBefore, pTrack->getBeats());
        EXPECT_DOUBLE_EQ(userOffsetBefore, pEngineBuffer->getUserOffset());
        // Assumes a rate ratio of 1.
        EXPECT_NEAR((positionBefore + framesPerBuffer() * play).value(),
                pEngineBuffer->getExactPlayPos().value(),
                kMaxFrameEpsilon);
    }

    // Starts decks 1 and 2 unsynced at a tempo ratio of 1:2 or 2:1 from the
    // start of their beatgrids, so that every beat of the slower deck
    // coincides with every second beat of the faster deck. When the slower
    // deck is within the given range of its beat, translates the beatgrid of
    // deck 2 off that alignment and expects that aligning it with deck 1
    // brings it back.
    void expectUnsyncedDoubleTempoBeatgridRestored(mixxx::Bpm bpm1,
            mixxx::Bpm bpm2,
            double beatDistanceLow,
            double beatDistanceHigh) {
        setUpBeatgrid(m_pTrack1, bpm1);
        setUpBeatgrid(m_pTrack2, bpm2);
        const QString& slowerGroup = bpm1 < bpm2 ? m_sGroup1 : m_sGroup2;
        set(m_sGroup1, "quantize", 0.0);
        set(m_sGroup2, "quantize", 0.0);
        set(m_sGroup1, "play", 1.0);
        set(m_sGroup2, "play", 1.0);
        ASSERT_NO_FATAL_FAILURE(
                processUntilBeatDistance(slowerGroup, beatDistanceLow, beatDistanceHigh));

        const auto position = engineBuffer(m_sGroup2)->getExactPlayPos();
        const auto closestBeatBefore = m_pTrack2->getBeats()->findClosestBeat(position);
        const auto translatedBeats = m_pTrack2->getBeats()->tryTranslate(kOffGridFrames);
        ASSERT_TRUE(translatedBeats);
        ASSERT_TRUE(m_pTrack2->trySetBeats(*translatedBeats));
        pressTranslateMatchAlignment(m_sGroup2);
        const auto closestBeatAfter = m_pTrack2->getBeats()->findClosestBeat(position);

        const mixxx::audio::FrameDiff_t beatLength2 =
                m_pTrack2->getSampleRate().value() * 60.0 / bpm2.value();
        EXPECT_NEAR(0.0,
                std::remainder(closestBeatAfter - closestBeatBefore, beatLength2),
                kMaxFrameEpsilon);
    }

    // Starts both decks synced at the same tempo with deck `leader` as the
    // soft leader and nudges deck `nudged`. Expects that aligning the beatgrid
    // of deck 2 makes the raw beatgrids (beat distance plus user offset)
    // coincide without a seek, and leaves both decks with the same user
    // offset.
    void expectAlignedWithoutSeekAfterNudge(const QString& leader, const QString& nudged) {
        setUpBeatgrids();
        const QString& follower = leader == m_sGroup1 ? m_sGroup2 : m_sGroup1;
        ASSERT_NO_FATAL_FAILURE(setUpLeaderAndFollower(leader, follower));
        ASSERT_NO_FATAL_FAILURE(nudge(nudged));

        alignDeck2AndExpectNoSeek();

        const double userOffset1 = engineBuffer(m_sGroup1)->getUserOffset();
        const double userOffset2 = engineBuffer(m_sGroup2)->getUserOffset();
        EXPECT_NEAR(beatDistance(m_sGroup1) + userOffset1,
                beatDistance(m_sGroup2) + userOffset2,
                kMaxBeatDistanceEpsilon);
        EXPECT_DOUBLE_EQ(userOffset1, userOffset2);
    }

    // Starts deck 1 as the leader and deck 2 as the follower at a tempo ratio
    // of 1:2 or 2:1, then nudges deck 1. Expects that aligning the beatgrid of
    // deck 2 seeks neither deck and that the user offset of deck 2 then equals
    // that of deck 1, scaled by `userOffsetFactor` to its own beat length.
    void expectDoubleTempoUserOffsetTakenOver(
            mixxx::Bpm bpm1, mixxx::Bpm bpm2, double userOffsetFactor) {
        setUpBeatgrid(m_pTrack1, bpm1);
        setUpBeatgrid(m_pTrack2, bpm2);
        ASSERT_NO_FATAL_FAILURE(setUpLeaderAndFollower(m_sGroup1, m_sGroup2));
        ASSERT_NO_FATAL_FAILURE(nudge(m_sGroup1));

        alignDeck2AndExpectNoSeek();

        EXPECT_DOUBLE_EQ(userOffsetFactor * engineBuffer(m_sGroup1)->getUserOffset(),
                engineBuffer(m_sGroup2)->getUserOffset());
    }
};

TEST_F(BeatsTranslateMatchAlignmentTest, FollowerOfLeaderDeck) {
    ASSERT_NO_FATAL_FAILURE(setUpDeck1LaggingBehindClock());
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup1, SyncMode::LeaderSoft));
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup2, SyncMode::Follower));

    alignDeck2AndExpectNoSeek();

    EXPECT_NEAR(beatDistance(m_sGroup1), beatDistance(m_sGroup2), kMaxBeatDistanceEpsilon);
}

// With the "lock tempo" preference, the internal clock becomes the sync leader
// as soon as two synced decks play.
TEST_F(BeatsTranslateMatchAlignmentTest, FollowerOfInternalClock) {
    m_pConfig->set(ConfigKey(kBpmConfigGroup, kSyncLockAlgorithmConfigKey),
            ConfigValue(EngineSync::PREFER_LOCK_BPM));
    ASSERT_NO_FATAL_FAILURE(setUpDeck1LaggingBehindClock());
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup1, SyncMode::Follower));
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup2, SyncMode::Follower));

    alignDeck2AndExpectNoSeek();

    EXPECT_NEAR(beatDistance(m_sGroup1), beatDistance(m_sGroup2), kMaxBeatDistanceEpsilon);
}

TEST_F(BeatsTranslateMatchAlignmentTest, WithStoppedSyncTarget) {
    setUpBeatgrids();
    seekStoppedDeck(m_sGroup1, mixxx::audio::FramePos{kOffGridFrames});
    playSynced(m_sGroup2);
    processBuffers(kBuffersUntilAudible);
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup2, SyncMode::LeaderSoft));

    expectAlignmentDoesNothing(m_sGroup2);
}

TEST_F(BeatsTranslateMatchAlignmentTest, StoppedDeckWithPlayingTarget) {
    setUpBeatgrids();
    seekStoppedDeck(m_sGroup2, mixxx::audio::FramePos{kOffGridFrames});
    set(m_sGroup1, "play", 1.0);
    ProcessBuffer();

    expectAlignmentDoesNothing(m_sGroup2);
}

// Deck 1 has no beatgrid, hence no valid BPM, which makes it ineligible as
// sync target. Deck 2 has no other deck to align with.
TEST_F(BeatsTranslateMatchAlignmentTest, WithoutSyncTarget) {
    setUpBeatgrids();
    m_pTrack1->trySetBeats(nullptr);
    set(m_sGroup1, "play", 1.0);
    set(m_sGroup2, "play", 1.0);
    ProcessBuffer();

    expectAlignmentDoesNothing(m_sGroup2);
}

TEST_F(BeatsTranslateMatchAlignmentTest, BothStopped) {
    setUpBeatgrids();
    seekStoppedDeck(m_sGroup1, mixxx::audio::FramePos{kOffGridFrames});
    seekStoppedDeck(m_sGroup2, mixxx::audio::kStartFramePos);
    const auto positionBefore = engineBuffer(m_sGroup2)->getExactPlayPos();

    pressTranslateMatchAlignment(m_sGroup2);
    ProcessBuffer();

    EXPECT_NEAR(beatDistance(m_sGroup1), beatDistance(m_sGroup2), kMaxBeatDistanceEpsilon);
    EXPECT_NEAR(positionBefore.value(),
            engineBuffer(m_sGroup2)->getExactPlayPos().value(),
            kMaxFrameEpsilon);
}

TEST_F(BeatsTranslateMatchAlignmentTest, BpmLockedKeepsUserOffset) {
    setUpBeatgrids();
    playSynced(m_sGroup1);
    playSynced(m_sGroup2);
    processBuffers(kBuffersUntilAudible);
    ASSERT_NO_FATAL_FAILURE(nudge(m_sGroup2));
    m_pTrack2->setBpmLocked(true);

    expectAlignmentDoesNothing(m_sGroup2);
}

TEST_F(BeatsTranslateMatchAlignmentTest, UnsyncedDoubleTempoFirstHalfOfBeat) {
    expectUnsyncedDoubleTempoBeatgridRestored(mixxx::Bpm(60.0), mixxx::Bpm(120.0), 0.2, 0.3);
}

TEST_F(BeatsTranslateMatchAlignmentTest, UnsyncedDoubleTempoSecondHalfOfBeat) {
    expectUnsyncedDoubleTempoBeatgridRestored(mixxx::Bpm(60.0), mixxx::Bpm(120.0), 0.7, 0.8);
}

TEST_F(BeatsTranslateMatchAlignmentTest, UnsyncedHalfTempoFirstHalfOfBeat) {
    expectUnsyncedDoubleTempoBeatgridRestored(mixxx::Bpm(120.0), mixxx::Bpm(60.0), 0.2, 0.3);
}

TEST_F(BeatsTranslateMatchAlignmentTest, UnsyncedHalfTempoSecondHalfOfBeat) {
    expectUnsyncedDoubleTempoBeatgridRestored(mixxx::Bpm(120.0), mixxx::Bpm(60.0), 0.7, 0.8);
}

TEST_F(BeatsTranslateMatchAlignmentTest, UnsyncedDeckWithNudgedSyncTarget) {
    setUpBeatgrids();
    playSynced(m_sGroup1);
    set(m_sGroup2, "play", 1.0);
    ProcessBuffer();
    ASSERT_NO_FATAL_FAILURE(nudge(m_sGroup1));
    const double userOffset1 = engineBuffer(m_sGroup1)->getUserOffset();

    pressTranslateMatchAlignment(m_sGroup2);
    ProcessBuffer();

    // Deck 1 reports its beat distance without its user offset, but deck 2 is
    // aligned with the actual beatgrid of deck 1.
    EXPECT_NEAR(beatDistance(m_sGroup1) + userOffset1,
            beatDistance(m_sGroup2),
            kMaxBeatDistanceEpsilon);
}

TEST_F(BeatsTranslateMatchAlignmentTest, FollowerWithNudgedLeader) {
    expectAlignedWithoutSeekAfterNudge(m_sGroup1, m_sGroup1);
}

TEST_F(BeatsTranslateMatchAlignmentTest, NudgedFollower) {
    expectAlignedWithoutSeekAfterNudge(m_sGroup1, m_sGroup2);
}

TEST_F(BeatsTranslateMatchAlignmentTest, LeaderWithNudgedFollower) {
    expectAlignedWithoutSeekAfterNudge(m_sGroup2, m_sGroup1);
}

TEST_F(BeatsTranslateMatchAlignmentTest, NudgedLeader) {
    expectAlignedWithoutSeekAfterNudge(m_sGroup2, m_sGroup2);
}

TEST_F(BeatsTranslateMatchAlignmentTest, FollowerDoubleTempoWithNudgedLeader) {
    expectDoubleTempoUserOffsetTakenOver(mixxx::Bpm(60.0), mixxx::Bpm(120.0), 2.0);
}

TEST_F(BeatsTranslateMatchAlignmentTest, FollowerHalfTempoWithNudgedLeader) {
    expectDoubleTempoUserOffsetTakenOver(mixxx::Bpm(120.0), mixxx::Bpm(60.0), 0.5);
}

TEST_F(BeatsTranslateMatchAlignmentTest, Twice) {
    ASSERT_NO_FATAL_FAILURE(setUpDeck1LaggingBehindClock());
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup1, SyncMode::LeaderSoft));
    ASSERT_NO_FATAL_FAILURE(assertSyncMode(m_sGroup2, SyncMode::Follower));
    const mixxx::BeatsPointer pBeatsBefore = m_pTrack2->getBeats();

    alignDeck2AndExpectNoSeek();
    const mixxx::BeatsPointer pBeatsAfterFirst = m_pTrack2->getBeats();
    ASSERT_NE(pBeatsBefore, pBeatsAfterFirst);

    // The beatgrids are aligned already, so the second press does nothing.
    alignDeck2AndExpectNoSeek();
    EXPECT_EQ(pBeatsAfterFirst, m_pTrack2->getBeats());
}
