#pragma once

#include <QString>
#include <QVector3D>
#include <vector>

#include "track/track_decl.h"
#include "util/class.h"
#include "waveform/highresolutionwaveform.h"
#include "waveform/waveformdetail.h"

class WaveformWidgetRenderer;

/// Computes the line of the Envelope waveform for every pixel column. It is
/// shared by the accelerated and the software renderer, which only draw the
/// resulting columns.
///
/// The line is the actual (signed) wave shape of the decoded audio: the
/// minimum and maximum of the signal within each pixel column, connected to
/// the neighboring columns. When zoomed in, e.g. the sine of a kick drum is
/// visible, when zoomed out the columns span whole cycles and form the
/// envelope. See WaveformDetail. The line is colored by the spectral balance
/// like the Spectrum waveform and drawn thicker for bass heavy parts. Nothing
/// is drawn until the track has been decoded. With high detail, the color is
/// taken from the high resolution waveform when zooming in deeply, so it
/// changes as smoothly as the line.
class WaveformEnvelopeTrace {
  public:
    /// One column per device pixel
    struct Column {
        /// Vertical extent of the line in logical pixels
        float top;
        float bottom;
        QVector3D color;
    };

    explicit WaveformEnvelopeTrace(bool highDetail)
            : m_highDetail(highDetail) {
    }

    /// Computes the columns of the displayed part of the track. Returns
    /// false if there is nothing to draw (yet).
    bool update(const WaveformWidgetRenderer& renderer,
            const TrackPointer& pTrack,
            float allGain,
            float lowGain,
            float midGain,
            float highGain);

    const std::vector<Column>& columns() const {
        return m_columns;
    }

  private:
    ConstWaveformDetailPointer detail(const TrackPointer& pTrack);
    ConstHighResolutionWaveformPointer highResolutionWaveform(const TrackPointer& pTrack);

    const bool m_highDetail;

    QString m_detailLocation;
    ConstWaveformDetailPointer m_pDetail;
    QString m_highResolutionLocation;
    ConstHighResolutionWaveformPointer m_pHighResolutionWaveform;

    std::vector<Column> m_columns;

    // Per column buffers, reused to avoid allocations on every frame
    std::vector<float> m_lineWidths;
    std::vector<float> m_scales;
    std::vector<float> m_traceLow;
    std::vector<float> m_traceHigh;

    DISALLOW_COPY_AND_ASSIGN(WaveformEnvelopeTrace);
};
