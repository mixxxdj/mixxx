#pragma once

#include <QVector>
#include <optional>

#include "audio/frame.h"
#include "track/bpm.h"

class BeatUtils {
  public:
    struct ConstRegion {
        muxxx::audio::FramePos firstBeat;
        muxxx::audio::FrameDiff_t beatLength;
    };

    static muxxx::Bpm calculateBpm(const QVector<muxxx::audio::FramePos>& beats,
            muxxx::audio::SampleRate sampleRate);

    static QVector<ConstRegion> retrieveConstRegions(
            const QVector<muxxx::audio::FramePos>& coarseBeats,
            muxxx::audio::SampleRate sampleRate);

    static muxxx::Bpm calculateAverageBpm(int numberOfBeats,
            muxxx::audio::SampleRate sampleRate,
            muxxx::audio::FramePos lowerFrame,
            muxxx::audio::FramePos upperFrame);

    static muxxx::Bpm makeConstBpm(
            const QVector<ConstRegion>& constantRegions,
            muxxx::audio::SampleRate sampleRate,
            muxxx::audio::FramePos* pFirstBeat);

    static muxxx::audio::FramePos adjustPhase(
            muxxx::audio::FramePos firstBeat,
            muxxx::Bpm bpm,
            muxxx::audio::SampleRate sampleRate,
            const QVector<muxxx::audio::FramePos>& beats);

    static QVector<muxxx::audio::FramePos> getBeats(const QVector<ConstRegion>& constantRegions);

    static std::optional<muxxx::Bpm> trySnap(muxxx::Bpm minBpm,
            muxxx::Bpm centerBpm,
            muxxx::Bpm maxBpm,
            double fraction);

    static muxxx::Bpm roundBpmWithinRange(
            muxxx::Bpm minBpm, muxxx::Bpm centerBpm, muxxx::Bpm maxBpm);
};

Q_DECLARE_TYPEINFO(BeatUtils::ConstRegion, Q_PRIMITIVE_TYPE);
