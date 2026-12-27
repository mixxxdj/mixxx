#pragma once

#include <QByteArray>

#include "control/controlproxy.h"
#include "mixer/basetrackplayer.h"

#define PROPERTY_IMPL_GETTER(NAMESPACE, TYPE, NAME, GETTER) \
    TYPE NAMESPACE::GETTER() const {                        \
        const TrackPointer pTrack = m_pCurrentTrack;        \
        if (pTrack == nullptr) {                            \
            return TYPE();                                  \
        }                                                   \
        return pTrack->GETTER();                            \
    }

class JavascriptPlayerProxy : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString artist READ getArtist NOTIFY artistChanged)
    Q_PROPERTY(QString title READ getTitle NOTIFY titleChanged)
    Q_PROPERTY(QString album READ getAlbum NOTIFY albumChanged)
    Q_PROPERTY(QString albumArtist READ getAlbumArtist NOTIFY albumArtistChanged)
    Q_PROPERTY(QString genre READ getGenre STORED false NOTIFY genreChanged)
    Q_PROPERTY(QString composer READ getComposer NOTIFY composerChanged)
    Q_PROPERTY(QString grouping READ getGrouping NOTIFY groupingChanged)
    Q_PROPERTY(QString year READ getYear NOTIFY yearChanged)
    Q_PROPERTY(QString trackNumber READ getTrackNumber NOTIFY trackNumberChanged)
    Q_PROPERTY(QString trackTotal READ getTrackTotal NOTIFY trackTotalChanged)
    Q_PROPERTY(QString key READ getKeyText NOTIFY keyChanged)
    Q_PROPERTY(QByteArray waveformSummary READ getWaveformSummary NOTIFY waveformSummaryChanged)

  public:
    explicit JavascriptPlayerProxy(BaseTrackPlayer* pTrackPlayer, QObject* parent);

    QString getTitle() const;
    QString getArtist() const;
    QString getAlbum() const;
    QString getAlbumArtist() const;
    QString getGenre() const;
    QString getComposer() const;
    QString getGrouping() const;
    QString getYear() const;
    QString getTrackNumber() const;
    QString getTrackTotal() const;
    QString getKeyText() const;
    /// Returns the overview waveform at its stored resolution, 4 bytes
    /// (all, low, mid, high) per entry, with entries alternating between the
    /// left and right channel. Empty until the waveform is fully analyzed.
    QByteArray getWaveformSummary() const;

  public slots:
    void slotTrackLoaded(TrackPointer pTrack);
    void slotLoadingTrack(TrackPointer pNewTrack, TrackPointer pOldTrack);

  signals:
    void trackUnloaded();
    void albumChanged(const QString& newAlbum);
    void titleChanged(const QString& newTitle);
    void artistChanged(const QString& newArtist);
    void albumArtistChanged(const QString& newAlbumArtist);
    void genreChanged(const QString& newGenre);
    void composerChanged(const QString& newComposer);
    void groupingChanged(const QString& grouping);
    void yearChanged(const QString& newYear);
    void trackNumberChanged(const QString& newTrackNumber);
    void trackTotalChanged(const QString& newTrackTotal);
    void keyChanged(const QString& newKey);
    void waveformSummaryChanged(const QByteArray& newWaveformSummary);

  private slots:
    // Track::keyChanged and Track::waveformSummaryUpdated have no arguments,
    // so we bridge them with dedicated slots that re-read the value.
    void slotKeyChanged();
    void slotWaveformSummaryUpdated();

  protected:
    void disconnectTrack();
    QPointer<BaseTrackPlayer> m_pTrackPlayer;
    TrackPointer m_pCurrentTrack;
    ControlProxy m_keyNotation;
};
