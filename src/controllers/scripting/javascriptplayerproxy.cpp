#include "javascriptplayerproxy.h"

#include <algorithm>

#include "library/library_prefs.h"
#include "moc_javascriptplayerproxy.cpp"
#include "track/track.h"

namespace {

// More than the resolution of the stored overview waveform
constexpr int kMaxWaveformSummaryColumns = 4096;
// Number of different sizes kept per player
constexpr int kWaveformSummaryCacheSize = 8;

bool isComplete(const Waveform& waveform) {
    return waveform.getDataSize() > 0 &&
            waveform.getCompletion() >= waveform.getDataSize();
}

QByteArray resamplePeaks(const Waveform& waveform, int columns) {
    const WaveformData* pData = waveform.data();
    const int dataSize = waveform.getDataSize();
    // The left and right channel are interleaved
    const int frames = std::max(dataSize / ChannelCount, 1);
    QByteArray result(columns * 4, Qt::Uninitialized);
    char* pOut = result.data();
    for (int column = 0; column < columns; ++column) {
        const int startFrame = column * frames / columns;
        const int endFrame = std::max((column + 1) * frames / columns, startFrame + 1);
        const int end = std::min(endFrame * ChannelCount, dataSize);
        WaveformFilteredData peak{};
        for (int i = startFrame * ChannelCount; i < end; ++i) {
            const WaveformFilteredData& data = pData[i].filtered;
            peak.all = std::max(peak.all, data.all);
            peak.low = std::max(peak.low, data.low);
            peak.mid = std::max(peak.mid, data.mid);
            peak.high = std::max(peak.high, data.high);
        }
        *pOut++ = static_cast<char>(peak.all);
        *pOut++ = static_cast<char>(peak.low);
        *pOut++ = static_cast<char>(peak.mid);
        *pOut++ = static_cast<char>(peak.high);
    }
    return result;
}

} // namespace

JavascriptPlayerProxy::JavascriptPlayerProxy(BaseTrackPlayer* pTrackPlayer, QObject* parent)
        : QObject(parent),
          m_pTrackPlayer(pTrackPlayer),
          m_keyNotation(mixxx::library::prefs::kKeyNotationConfigKey, this),
          m_waveformSummaryCache(kWaveformSummaryCacheSize) {
    if (m_pTrackPlayer && m_pTrackPlayer->getLoadedTrack()) {
        slotTrackLoaded(pTrackPlayer->getLoadedTrack());
    }

    connect(m_pTrackPlayer,
            &BaseTrackPlayer::loadingTrack,
            this,
            &JavascriptPlayerProxy::slotLoadingTrack);
    connect(m_pTrackPlayer,
            &BaseTrackPlayer::newTrackLoaded,
            this,
            &JavascriptPlayerProxy::slotTrackLoaded);
    connect(m_pTrackPlayer,
            &BaseTrackPlayer::playerEmpty,
            this,
            [this]() {
                disconnectTrack();
                emit trackUnloaded();
            });
}

void JavascriptPlayerProxy::slotTrackLoaded(TrackPointer pTrack) {
    m_pCurrentTrack = pTrack;
    if (pTrack == nullptr) {
        emit trackUnloaded();
        return;
    }

    connect(pTrack.get(),
            &Track::artistChanged,
            this,
            &JavascriptPlayerProxy::artistChanged);
    connect(pTrack.get(),
            &Track::titleChanged,
            this,
            &JavascriptPlayerProxy::titleChanged);
    connect(pTrack.get(),
            &Track::albumChanged,
            this,
            &JavascriptPlayerProxy::albumChanged);
    connect(pTrack.get(),
            &Track::albumArtistChanged,
            this,
            &JavascriptPlayerProxy::albumArtistChanged);
    connect(pTrack.get(),
            &Track::genreChanged,
            this,
            &JavascriptPlayerProxy::genreChanged);
    connect(pTrack.get(),
            &Track::composerChanged,
            this,
            &JavascriptPlayerProxy::composerChanged);
    connect(pTrack.get(),
            &Track::groupingChanged,
            this,
            &JavascriptPlayerProxy::groupingChanged);
    connect(pTrack.get(),
            &Track::yearChanged,
            this,
            &JavascriptPlayerProxy::yearChanged);
    connect(pTrack.get(),
            &Track::trackNumberChanged,
            this,
            &JavascriptPlayerProxy::trackNumberChanged);
    connect(pTrack.get(),
            &Track::trackTotalChanged,
            this,
            &JavascriptPlayerProxy::trackTotalChanged);
    connect(pTrack.get(),
            &Track::keyChanged,
            this,
            &JavascriptPlayerProxy::slotKeyChanged);
    connect(pTrack.get(),
            &Track::waveformSummaryUpdated,
            this,
            &JavascriptPlayerProxy::slotWaveformSummaryUpdated);

    // Re-emit keyChanged when the user changes the notation setting,
    // so JS listeners stay in sync even without a track reload.
    m_keyNotation.connectValueChanged(this, [this](double) {
        slotKeyChanged();
    });

    emit artistChanged(m_pCurrentTrack->getArtist());
    emit titleChanged(m_pCurrentTrack->getTitle());
    emit albumChanged(m_pCurrentTrack->getAlbum());
    emit albumArtistChanged(m_pCurrentTrack->getAlbumArtist());
    emit genreChanged(m_pCurrentTrack->getGenre());
    emit composerChanged(m_pCurrentTrack->getComposer());
    emit groupingChanged(m_pCurrentTrack->getGrouping());
    emit yearChanged(m_pCurrentTrack->getYear());
    emit trackNumberChanged(m_pCurrentTrack->getTrackNumber());
    emit trackTotalChanged(m_pCurrentTrack->getTrackTotal());
    emit keyChanged(getKeyText());
    emit waveformSummaryChanged();
}

void JavascriptPlayerProxy::slotLoadingTrack(TrackPointer pNewTrack, TrackPointer pOldTrack) {
    VERIFY_OR_DEBUG_ASSERT(pOldTrack == m_pCurrentTrack) {
        qWarning() << "Javascript Player proxy was expected to contain "
                   << pOldTrack.get() << "as active track but got"
                   << m_pCurrentTrack.get();
    }

    if (pNewTrack == m_pCurrentTrack) {
        return;
    }

    disconnectTrack();
    m_pCurrentTrack = pNewTrack;
}

void JavascriptPlayerProxy::disconnectTrack() {
    if (m_pCurrentTrack != nullptr) {
        m_pCurrentTrack->disconnect(this);
    }
}

void JavascriptPlayerProxy::slotKeyChanged() {
    if (m_pCurrentTrack != nullptr) {
        emit keyChanged(getKeyText());
    }
}

void JavascriptPlayerProxy::slotWaveformSummaryUpdated() {
    if (m_pCurrentTrack == nullptr) {
        return;
    }
    // AnalyzerWaveform sets the waveform summary on the track twice: still
    // empty in initialize() and complete in storeResults(). Skip the first one.
    const ConstWaveformPointer pWaveform = m_pCurrentTrack->getWaveformSummary();
    if (pWaveform && !isComplete(*pWaveform)) {
        return;
    }
    emit waveformSummaryChanged();
}

QByteArray JavascriptPlayerProxy::getWaveformSummary(int columns) {
    // Not a null QByteArray: Qt converts that to a detached ArrayBuffer, and
    // creating a typed array from it throws a TypeError.
    const QByteArray empty = QByteArrayLiteral("");
    if (columns < 1 || columns > kMaxWaveformSummaryColumns) {
        qWarning() << "getWaveformSummary: columns must be between 1 and"
                   << kMaxWaveformSummaryColumns << "but got" << columns;
        return empty;
    }
    if (m_pCurrentTrack == nullptr) {
        return empty;
    }
    const ConstWaveformPointer pWaveform = m_pCurrentTrack->getWaveformSummary();
    if (!pWaveform || !isComplete(*pWaveform)) {
        return empty;
    }
    // A new analysis always creates a new Waveform, so comparing the pointer
    // is enough to detect outdated results.
    if (m_pCachedWaveformSummary != pWaveform) {
        m_waveformSummaryCache.clear();
        m_pCachedWaveformSummary = pWaveform;
    }
    QByteArray* pCached = m_waveformSummaryCache.object(columns);
    if (!pCached) {
        pCached = new QByteArray(resamplePeaks(*pWaveform, columns));
        m_waveformSummaryCache.insert(columns, pCached);
    }
    // Return a deep copy: scripts can write to the ArrayBuffer, and Qt does not
    // detach it from the implicitly shared QByteArray.
    return QByteArray(pCached->constData(), pCached->size());
}

QString JavascriptPlayerProxy::getKeyText() const {
    if (m_pCurrentTrack == nullptr) {
        return QString();
    }
    return KeyUtils::formatGlobalKey(m_pCurrentTrack->getKeys(),
            KeyUtils::keyNotationFromNumericValue(m_keyNotation.get()));
}

PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, artist, getArtist)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, title, getTitle)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, album, getAlbum)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, albumArtist, getAlbumArtist)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, genre, getGenre)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, composer, getComposer)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, grouping, getGrouping)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, year, getYear)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, trackNumber, getTrackNumber)
PROPERTY_IMPL_GETTER(JavascriptPlayerProxy, QString, trackTotal, getTrackTotal)
