#pragma once

#include <QString>
#include <QUuid>

#include "sources/audiosource.h"
#include "track/bpm.h"
#include "track/replaygain.h"
#include "track/serato/tags.h"
#include "util/duration.h"
#include "util/macros.h"

namespace muxxx {

class TrackInfo final {
    // Properties in alphabetical order
    MUXXX_DECL_PROPERTY(QString, artist, Artist)
    MUXXX_DECL_PROPERTY(Bpm, bpm, Bpm)
    MUXXX_DECL_PROPERTY(QString, comment, Comment)
    MUXXX_DECL_PROPERTY(QString, composer, Composer)
#if defined(__EXTRA_METADATA__)
    MUXXX_DECL_PROPERTY(QString, conductor, Conductor)
    MUXXX_DECL_PROPERTY(QString, discNumber, DiscNumber)
    MUXXX_DECL_PROPERTY(QString, discTotal, DiscTotal)
    MUXXX_DECL_PROPERTY(QString, encoder, Encoder)
    MUXXX_DECL_PROPERTY(QString, encoderSettings, EncoderSettings)
#endif // __EXTRA_METADATA__
    MUXXX_DECL_PROPERTY(QString, genre, Genre)
    MUXXX_DECL_PROPERTY(QString, grouping, Grouping)
#if defined(__EXTRA_METADATA__)
    MUXXX_DECL_PROPERTY(QString, isrc, ISRC)
#endif // __EXTRA_METADATA__
    MUXXX_DECL_PROPERTY(QString, keyText, KeyText)
#if defined(__EXTRA_METADATA__)
    MUXXX_DECL_PROPERTY(QString, language, Language)
    MUXXX_DECL_PROPERTY(QString, lyricist, Lyricist)
    MUXXX_DECL_PROPERTY(QString, mood, Mood)
    MUXXX_DECL_PROPERTY(QString, movement, Movement)
    MUXXX_DECL_PROPERTY(QUuid, musicBrainzArtistId, MusicBrainzArtistId)
    MUXXX_DECL_PROPERTY(QUuid, musicBrainzRecordingId, MusicBrainzRecordingId)
    MUXXX_DECL_PROPERTY(QUuid, musicBrainzReleaseId, MusicBrainzReleaseId)
    MUXXX_DECL_PROPERTY(QUuid, musicBrainzWorkId, MusicBrainzWorkId)
    MUXXX_DECL_PROPERTY(QString, remixer, Remixer)
#endif // __EXTRA_METADATA__
    MUXXX_DECL_PROPERTY(ReplayGain, replayGain, ReplayGain)
    MUXXX_DECL_PROPERTY(SeratoTags, seratoTags, SeratoTags)
#if defined(__EXTRA_METADATA__)
    MUXXX_DECL_PROPERTY(QString, subtitle, Subtitle)
#endif // __EXTRA_METADATA__
    MUXXX_DECL_PROPERTY(QString, title, Title)
    MUXXX_DECL_PROPERTY(QString, trackNumber, TrackNumber)
    MUXXX_DECL_PROPERTY(QString, trackTotal, TrackTotal)
#if defined(__EXTRA_METADATA__)
    MUXXX_DECL_PROPERTY(QString, work, Work)
#endif // __EXTRA_METADATA__
    MUXXX_DECL_PROPERTY(QString, year, Year) // = release date

  public:
    TrackInfo() = default;
    TrackInfo(TrackInfo&&) = default;
    TrackInfo(const TrackInfo&) = default;
    /*non-virtual*/ ~TrackInfo() = default;

    TrackInfo& operator=(TrackInfo&&) = default;
    TrackInfo& operator=(const TrackInfo&) = default;

    QString getBpmText() const {
        return getBpm().displayText();
    }

    // Returns true if modified
    bool parseArtistTitleFromFileName(
            QString fileName,
            bool splitArtistTitle);

    // Adjusts floating-point properties to match their string representation
    // in file tags to account for rounding errors.
    void normalizeBeforeExport() {
        m_bpm.normalizeBeforeExport();
        m_replayGain.normalizeBeforeExport();
    }

    bool compareEq(
            const TrackInfo& trackInfo,
            Bpm::Comparison cmpBpm = Bpm::Comparison::Default) const;
};

inline
bool operator==(const TrackInfo& lhs, const TrackInfo& rhs) {
    return lhs.compareEq(rhs);
}

inline
bool operator!=(const TrackInfo& lhs, const TrackInfo& rhs) {
    return !(lhs == rhs);
}

QDebug operator<<(QDebug dbg, const TrackInfo& arg);

} // namespace muxxx

Q_DECLARE_METATYPE(muxxx::TrackInfo)
