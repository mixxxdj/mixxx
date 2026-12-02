#pragma once

#include <QColor>
#include <QMutex>
#include <QObject>
#include <memory>
#include <type_traits> // static_assert

#include "audio/frame.h"
#include "audio/types.h"
#include "track/cueinfo.h"
#include "util/color/rgbcolor.h"
#include "util/db/dbid.h"

class Cue : public QObject {
    Q_OBJECT

  public:
    /// A position value for the cue that signals its position is not set
    static constexpr double kNoPosition = -1.0;

    /// Invalid hot cue index
    static constexpr int kNoHotCue = -1;

    static_assert(kNoHotCue != muxxx::kFirstHotCueIndex,
            "Conflicting definitions of invalid and first hot cue index");

    struct StartAndEndPositions {
        muxxx::audio::FramePos startPosition;
        muxxx::audio::FramePos endPosition;
    };

    Cue() = delete;

    /// For roundtrips during tests
    Cue(
            const muxxx::CueInfo& cueInfo,
            muxxx::audio::SampleRate sampleRate,
            bool setDirty);

    /// Load entity from database.
    Cue(
            DbId id,
            muxxx::CueType type,
            muxxx::audio::FramePos position,
            muxxx::audio::FrameDiff_t length,
            int hotCue,
            const QString& label,
            muxxx::RgbColor color);

    /// Initialize new cue points
    Cue(
            muxxx::CueType type,
            int hotCueIndex,
            muxxx::audio::FramePos startPosition,
            muxxx::audio::FramePos endPosition,
            muxxx::RgbColor color);

    ~Cue() override = default;

    bool isDirty() const;
    DbId getId() const;

    muxxx::CueType getType() const;
    void setType(muxxx::CueType type);

    muxxx::audio::FramePos getPosition() const;
    void setStartPosition(muxxx::audio::FramePos position);
    void setEndPosition(muxxx::audio::FramePos position);
    void setStartAndEndPosition(
            muxxx::audio::FramePos startPosition,
            muxxx::audio::FramePos endPosition);
    void shiftPositionFrames(muxxx::audio::FrameDiff_t frameOffset);

    muxxx::audio::FrameDiff_t getLengthFrames() const;

    void setHotCue(int n);
    int getHotCue() const;

    QString getLabel() const;
    void setLabel(const QString& label);

    muxxx::RgbColor getColor() const;
    void setColor(muxxx::RgbColor color);

    muxxx::audio::FramePos getEndPosition() const;

    StartAndEndPositions getStartAndEndPosition() const;

    muxxx::CueInfo getCueInfo(
            muxxx::audio::SampleRate sampleRate) const;

  signals:
    void updated();

  private:
    void setDirty(bool dirty);

    void setId(DbId dbId);

    mutable QMutex m_mutex;

    bool m_bDirty;
    DbId m_dbId;
    muxxx::CueType m_type;
    muxxx::audio::FramePos m_startPosition;
    muxxx::audio::FramePos m_endPosition;
    int m_iHotCue;
    QString m_label;
    muxxx::RgbColor m_color;

    friend class Track;
    friend class CueDAO;
};

static_assert(muxxx::audio::FramePos::kLegacyInvalidEnginePosition ==
                Cue::kNoPosition,
        "Invalid engine position value mismatch");

class CuePointer : public std::shared_ptr<Cue> {
  public:
    CuePointer() = default;
    explicit CuePointer(Cue* pCue)
            : std::shared_ptr<Cue>(pCue, deleteLater) {
    }

  private:
    static void deleteLater(Cue* pCue);
};
