#include "track/cue.h"

#include <QMutexLocker>

#include "audio/frame.h"
#include "moc_cue.cpp"
#include "util/assert.h"
#include "util/color/predefinedcolorpalettes.h"

namespace {

inline std::optional<double> positionFramesToMillis(
        muxxx::audio::FramePos position,
        muxxx::audio::SampleRate sampleRate) {
    VERIFY_OR_DEBUG_ASSERT(sampleRate.isValid()) {
        return std::nullopt;
    }
    if (!position.isValid()) {
        return std::nullopt;
    }
    // Try to avoid rounding errors
    return (position.value() * 1000) / sampleRate;
}

inline muxxx::audio::FramePos positionMillisToFrames(
        std::optional<double> positionMillis,
        muxxx::audio::SampleRate sampleRate) {
    VERIFY_OR_DEBUG_ASSERT(sampleRate.isValid()) {
        return muxxx::audio::kInvalidFramePos;
    }

    if (!positionMillis) {
        return muxxx::audio::kInvalidFramePos;
    }

    return muxxx::audio::FramePos((*positionMillis * sampleRate) / 1000);
}
} // namespace

//static
void CuePointer::deleteLater(Cue* pCue) {
    if (pCue) {
        pCue->deleteLater();
    }
}

Cue::Cue(
        DbId id,
        muxxx::CueType type,
        muxxx::audio::FramePos position,
        muxxx::audio::FrameDiff_t length,
        int hotCue,
        const QString& label,
        muxxx::RgbColor color)
        : m_bDirty(false), // clear flag after loading from database
          m_dbId(id),
          m_type(type),
          m_startPosition(position),
          m_iHotCue(hotCue),
          m_label(label),
          m_color(color) {
    DEBUG_ASSERT(m_dbId.isValid());
    if (length != 0) {
        if (position.isValid()) {
            m_endPosition = position + length;
        } else {
            m_endPosition = muxxx::audio::kStartFramePos + length;
        }
    }
}

Cue::Cue(
        const muxxx::CueInfo& cueInfo,
        muxxx::audio::SampleRate sampleRate,
        bool setDirty)
        : m_bDirty(setDirty),
          m_type(cueInfo.getType()),
          m_startPosition(
                  positionMillisToFrames(
                          cueInfo.getStartPositionMillis(),
                          sampleRate)),
          m_endPosition(
                  positionMillisToFrames(
                          cueInfo.getEndPositionMillis(),
                          sampleRate)),
          m_iHotCue(cueInfo.getHotCueIndex().value_or(kNoHotCue)),
          m_label(cueInfo.getLabel()),
          m_color(cueInfo.getColor().value_or(muxxx::PredefinedColorPalettes::kDefaultCueColor)) {
    DEBUG_ASSERT(!m_dbId.isValid());
}

/// Initialize new cue points
Cue::Cue(
        muxxx::CueType type,
        int hotCueIndex,
        muxxx::audio::FramePos startPosition,
        muxxx::audio::FramePos endPosition,
        muxxx::RgbColor color)
        : m_bDirty(true), // not yet in database, needs to be saved
          m_type(type),
          m_startPosition(startPosition),
          m_endPosition(endPosition),
          m_iHotCue(hotCueIndex),
          m_color(color) {
    DEBUG_ASSERT(m_iHotCue == kNoHotCue || m_iHotCue >= muxxx::kFirstHotCueIndex);
    DEBUG_ASSERT(m_startPosition.isValid() || m_endPosition.isValid());
    DEBUG_ASSERT(!m_dbId.isValid());
}

muxxx::CueInfo Cue::getCueInfo(
        muxxx::audio::SampleRate sampleRate) const {
    const auto lock = QMutexLocker(&m_mutex);
    return muxxx::CueInfo(
            m_type,
            positionFramesToMillis(m_startPosition, sampleRate),
            positionFramesToMillis(m_endPosition, sampleRate),
            m_iHotCue == kNoHotCue ? std::nullopt : std::make_optional(m_iHotCue),
            m_label,
            m_color);
}

DbId Cue::getId() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_dbId;
}

void Cue::setId(DbId cueId) {
    const auto lock = QMutexLocker(&m_mutex);
    m_dbId = cueId;
    // Neither mark as dirty nor do emit the updated() signal.
    // This function is only called after adding the Cue object
    // to the database. The id is not visible for anyone else.
    // Unintended side effects with the LibraryScanner occur
    // when adding new tracks that have their cue points stored
    // in Serato marker tags!!
}

muxxx::CueType Cue::getType() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_type;
}

void Cue::setType(muxxx::CueType type) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_type == type) {
        return;
    }
    m_type = type;
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

muxxx::audio::FramePos Cue::getPosition() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_startPosition;
}

void Cue::setStartPosition(muxxx::audio::FramePos position) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_startPosition == position) {
        return;
    }
    m_startPosition = position;
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

void Cue::setEndPosition(muxxx::audio::FramePos position) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_endPosition == position) {
        return;
    }
    m_endPosition = position;
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

void Cue::setStartAndEndPosition(
        muxxx::audio::FramePos startPosition,
        muxxx::audio::FramePos endPosition) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_startPosition == startPosition &&
            m_endPosition == endPosition) {
        return;
    }
    m_startPosition = startPosition;
    m_endPosition = endPosition;
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

Cue::StartAndEndPositions Cue::getStartAndEndPosition() const {
    const auto lock = QMutexLocker(&m_mutex);
    return {m_startPosition, m_endPosition};
}

void Cue::shiftPositionFrames(muxxx::audio::FrameDiff_t frameOffset) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_startPosition.isValid()) {
        m_startPosition += frameOffset;
    }
    if (m_endPosition.isValid()) {
        m_endPosition += frameOffset;
    }
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

muxxx::audio::FrameDiff_t Cue::getLengthFrames() const {
    const auto lock = QMutexLocker(&m_mutex);
    if (!m_endPosition.isValid()) {
        return 0;
    }
    if (!m_startPosition.isValid()) {
        return m_endPosition.value();
    }
    return m_endPosition - m_startPosition;
}

void Cue::setHotCue(int n) {
    VERIFY_OR_DEBUG_ASSERT(n >= muxxx::kFirstHotCueIndex) {
        return;
    }
    const auto lock = QMutexLocker(&m_mutex);
    if (m_iHotCue == n) {
        return;
    }
    m_iHotCue = n;
}

int Cue::getHotCue() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_iHotCue;
}

QString Cue::getLabel() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_label;
}

void Cue::setLabel(const QString& label) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_label == label) {
        return;
    }
    m_label = label;
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

muxxx::RgbColor Cue::getColor() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_color;
}

void Cue::setColor(muxxx::RgbColor color) {
    auto lock = QMutexLocker(&m_mutex);
    if (m_color == color) {
        return;
    }
    m_color = color;
    m_bDirty = true;
    lock.unlock();
    emit updated();
}

bool Cue::isDirty() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_bDirty;
}

void Cue::setDirty(bool dirty) {
    const auto lock = QMutexLocker(&m_mutex);
    m_bDirty = dirty;
}

muxxx::audio::FramePos Cue::getEndPosition() const {
    const auto lock = QMutexLocker(&m_mutex);
    return m_endPosition;
}
