#include "javascriptplayerproxy.h"

#include "library/library_prefs.h"
#include "moc_javascriptplayerproxy.cpp"
#include "track/track.h"
#include "waveform/waveform.h"

namespace {

bool isComplete(const Waveform& waveform) {
    return waveform.getDataSize() > 0 &&
            waveform.getCompletion() >= waveform.getDataSize();
}

} // namespace

JavascriptPlayerProxy::JavascriptPlayerProxy(BaseTrackPlayer* pTrackPlayer, QObject* parent)
        : QObject(parent),
          m_pTrackPlayer(pTrackPlayer),
          m_keyNotation(mixxx::library::prefs::kKeyNotationConfigKey, this) {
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
    emit waveformSummaryChanged(getWaveformSummary());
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
    // The analyzer already sets the still empty waveform on the track when it
    // starts. Skip that one, the signal is emitted again once it is complete.
    const ConstWaveformPointer pWaveform = m_pCurrentTrack->getWaveformSummary();
    if (pWaveform && !isComplete(*pWaveform)) {
        return;
    }
    emit waveformSummaryChanged(getWaveformSummary());
}

QByteArray JavascriptPlayerProxy::getWaveformSummary() const {
    // Not a null QByteArray: Qt converts that to a detached ArrayBuffer, and
    // creating a typed array from it throws a TypeError.
    const QByteArray empty("");
    if (m_pCurrentTrack == nullptr) {
        return empty;
    }
    const ConstWaveformPointer pWaveform = m_pCurrentTrack->getWaveformSummary();
    if (!pWaveform || !isComplete(*pWaveform)) {
        return empty;
    }
    const int dataSize = pWaveform->getDataSize();
    QByteArray result;
    result.reserve(dataSize * 4);
    for (int i = 0; i < dataSize; ++i) {
        result.append(static_cast<char>(pWaveform->getAll(i)));
        result.append(static_cast<char>(pWaveform->getLow(i)));
        result.append(static_cast<char>(pWaveform->getMid(i)));
        result.append(static_cast<char>(pWaveform->getHigh(i)));
    }
    return result;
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
