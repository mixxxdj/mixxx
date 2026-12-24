#pragma once

#include <algorithm>
#include <cmath>

#include "engine/sync/syncable.h"
#include "test/mockedenginebackendtest.h"
#include "track/beats.h"

/// Fixture for tests of the phase of decks relative to each other.
class DeckPhaseTest : public MockedEngineBackendTest {
  protected:
    // Tempo of the beatgrids, unless a test sets another one.
    static constexpr double kBpm = 120.0;
    // A beat at kBpm in the 44.1 kHz test tracks.
    static constexpr double kBeatLengthFrames = 44100.0 * 60.0 / kBpm;
    // Tolerance for the play position of a deck. The phase seek after a
    // beatgrid alignment moves a deck by at most half a frame, because the
    // beat markers are at whole frames. Any other seek and the sync adjustment
    // move it by a frame or more.
    static constexpr double kMaxFrameEpsilon = 0.75;
    // kMaxFrameEpsilon at kBpm.
    static constexpr double kMaxBeatDistanceEpsilon = kMaxFrameEpsilon / kBeatLengthFrames;

    // Sets a beatgrid of constant tempo. A new beatgrid takes effect in the
    // engine with the next buffer, hence the ProcessBuffer().
    void setUpBeatgrid(const TrackPointer& pTrack, mixxx::Bpm bpm = mixxx::Bpm(kBpm)) {
        pTrack->trySetBeats(mixxx::Beats::fromConstTempo(
                pTrack->getSampleRate(), mixxx::audio::kStartFramePos, bpm));
        ProcessBuffer();
    }

    static void enableSync(const QString& group) {
        set(group, "quantize", 1.0);
        set(group, "sync_enabled", 1.0);
    }

    static void playSynced(const QString& group) {
        enableSync(group);
        set(group, "play", 1.0);
    }

    static void assertSyncMode(const QString& group, SyncMode mode) {
        ASSERT_EQ(mode, static_cast<SyncMode>(get(group, "sync_mode")))
                << group.toStdString();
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

    // Phase of deck `group` relative to deck `reference`, in beats of
    // `reference`. `beatsPerReferenceBeat` is the number of beats of `group`
    // per beat of `reference`. The result is wrapped to the shorter of the
    // two beats and centered on 0.
    static double phaseDifference(const QString& group,
            const QString& reference,
            double beatsPerReferenceBeat = 1.0) {
        return wrappedPhaseDifference(beatDistance(group),
                beatDistance(reference),
                beatsPerReferenceBeat);
    }

    // As phaseDifference(), for the beatgrids. Unlike the beat distances, the
    // beatgrid phases include the user offsets.
    double beatgridPhaseDifference(const QString& group,
            const QString& reference,
            double beatsPerReferenceBeat = 1.0) {
        return wrappedPhaseDifference(
                beatDistance(group) + engineBuffer(group)->getUserOffset(),
                beatDistance(reference) + engineBuffer(reference)->getUserOffset(),
                beatsPerReferenceBeat);
    }

    // Expects that the deck played `buffers` buffers from `positionBefore`
    // without a seek or a sync adjustment. Assumes a rate ratio of 1.
    void expectPlayedUndisturbed(const QString& group,
            mixxx::audio::FramePos positionBefore,
            int buffers) {
        EXPECT_NEAR((positionBefore + buffers * framesPerBuffer()).value(),
                engineBuffer(group)->getExactPlayPos().value(),
                kMaxFrameEpsilon)
                << group.toStdString();
    }

  private:
    static double wrappedPhaseDifference(
            double phase, double referencePhase, double beatsPerReferenceBeat) {
        const double period = std::min(1.0, 1.0 / beatsPerReferenceBeat);
        return std::remainder(phase / beatsPerReferenceBeat - referencePhase, period);
    }
};
