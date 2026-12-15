#include "waveform/renderers/waveformenvelopetrace.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "track/track.h"
#include "waveform/renderers/waveformspectrumcolor.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "waveform/waveform.h"

namespace {

// Thickness of the line in logical pixels. Bass heavy parts are drawn
// thicker, so the slow bass waves stand out from the thin treble.
constexpr float kLineWidthBass = 2.0f;
constexpr float kLineWidthTreble = 1.0f;

struct ColumnColor {
    QVector3D color;
    // 0 = only bass, 1 = only highs, see waveformSpectrumColor::spectralPosition()
    float spectralPosition;
    // Scales the amplitude by the visual EQ gains, as the envelope waveforms do
    float eqGain;
};

const WaveformFilteredData& filtered(const WaveformData& data) {
    return data.filtered;
}

const WaveformFilteredData& filtered(const WaveformFilteredData& data) {
    return data;
}

/// The color of the visual frames from firstVisualFrame up to, but not
/// including lastVisualFrame, from the band peaks of both channels.
template<typename Data>
ColumnColor columnColor(const Data* data,
        int dataSize,
        int firstVisualFrame,
        int lastVisualFrame,
        float lowGain,
        float midGain,
        float highGain) {
    float low = 0.0f;
    float mid = 0.0f;
    float high = 0.0f;
    float unscaled = 0.0f;
    // data is interleaved left / right
    for (int chn = 0; chn < 2; ++chn) {
        float maxLow = 0.0f;
        float maxMid = 0.0f;
        float maxHigh = 0.0f;
        for (int i = std::max(firstVisualFrame * 2 + chn, chn);
                i < std::min(lastVisualFrame * 2 + chn, dataSize);
                i += 2) {
            const WaveformFilteredData& waveformData = filtered(data[i]);
            maxLow = std::max(maxLow, static_cast<float>(waveformData.low));
            maxMid = std::max(maxMid, static_cast<float>(waveformData.mid));
            maxHigh = std::max(maxHigh, static_cast<float>(waveformData.high));
        }
        low += maxLow * lowGain;
        mid += maxMid * midGain;
        high += maxHigh * highGain;
        unscaled += maxLow + maxMid + maxHigh;
    }

    const float eqGain = unscaled > 0.0f ? (low + mid + high) / unscaled : 1.0f;
    const float spectralPosition = waveformSpectrumColor::spectralPosition(low, mid, high);

    return {waveformSpectrumColor::color(spectralPosition), spectralPosition, eqGain};
}

struct SampleRange {
    float low;
    float high;
};

/// The part of the wave shape within the column starting at binPosition.
SampleRange traceRange(const std::vector<WaveformDetail::Bin>& bins,
        double binPosition,
        double binsPerPixel) {
    const int binCount = static_cast<int>(bins.size());
    if (binsPerPixel >= 1.0) {
        const int firstBin = std::clamp(static_cast<int>(binPosition), 0, binCount - 1);
        const int lastBin = std::clamp(
                static_cast<int>(binPosition + binsPerPixel), firstBin + 1, binCount);
        SampleRange range{static_cast<float>(bins[firstBin].min),
                static_cast<float>(bins[firstBin].max)};
        for (int i = firstBin + 1; i < lastBin; ++i) {
            range.low = std::min(range.low, static_cast<float>(bins[i].min));
            range.high = std::max(range.high, static_cast<float>(bins[i].max));
        }
        return range;
    }

    // Less than one bin per pixel: interpolate between the bin centers to get
    // a smooth line instead of steps
    const double center = binPosition + binsPerPixel / 2.0 - 0.5;
    const int bin = std::clamp(static_cast<int>(std::floor(center)), 0, binCount - 2);
    const float t = std::clamp(static_cast<float>(center - bin), 0.f, 1.f);

    return {bins[bin].min + (bins[bin + 1].min - bins[bin].min) * t,
            bins[bin].max + (bins[bin + 1].max - bins[bin].max) * t};
}

} // namespace

bool WaveformEnvelopeTrace::update(const WaveformWidgetRenderer& renderer,
        const TrackPointer& pTrack,
        float allGain,
        float lowGain,
        float midGain,
        float highGain) {
    if (!pTrack) {
        return false;
    }

    ConstWaveformPointer waveform = pTrack->getWaveform();
    if (waveform.isNull()) {
        return false;
    }

    const int dataSize = waveform->getDataSize();
    if (dataSize <= 1) {
        return false;
    }

    const WaveformData* data = waveform->data();
    if (data == nullptr) {
        return false;
    }

    const ConstWaveformDetailPointer pDetail = detail(pTrack);
    if (!pDetail) {
        // Still decoding
        return false;
    }

    const std::vector<WaveformDetail::Bin>& bins = pDetail->bins();
    const int binCount = static_cast<int>(bins.size());
    if (binCount < 2) {
        return false;
    }

    const float devicePixelRatio = static_cast<float>(renderer.getDevicePixelRatio());
    const int pixelLength = static_cast<int>(renderer.getLength() * devicePixelRatio);
    if (pixelLength <= 0) {
        return false;
    }

    // See waveformrenderersimple.cpp for a detailed explanation of the frame and index calculation
    const int visualFramesSize = dataSize / 2;
    const double firstVisualFrame = renderer.getFirstDisplayedPosition() * visualFramesSize;
    const double lastVisualFrame = renderer.getLastDisplayedPosition() * visualFramesSize;

    // Represents the # of visual frames per horizontal pixel.
    const double visualIncrementPerPixel =
            (lastVisualFrame - firstVisualFrame) / static_cast<double>(pixelLength);
    if (visualIncrementPerPixel == 0.0) {
        return false;
    }

    const float halfBreadth = static_cast<float>(renderer.getBreadth()) / 2.0f;
    const float heightFactor =
            allGain * halfBreadth / std::numeric_limits<std::int16_t>::max();

    // Same alignment as the envelope waveforms
    const double firstColumnVisualFrame =
            qRound(firstVisualFrame / visualIncrementPerPixel) * visualIncrementPerPixel;
    const double binsPerPixel = visualIncrementPerPixel *
            waveform->getAudioVisualRatio() / WaveformDetail::kFramesPerBin;
    // Position of the left edge of the first column in bins
    const double firstBinPosition =
            (firstColumnVisualFrame - visualIncrementPerPixel / 2.0) *
            waveform->getAudioVisualRatio() / WaveformDetail::kFramesPerBin;

    // The analysis waveform is too coarse to color the line when a visual
    // frame spans more than a pixel, use the high resolution one then once it
    // is available
    ConstHighResolutionWaveformPointer pHighResolution;
    if (m_highDetail && renderer.getVisualSamplePerPixel() < 1.0) {
        pHighResolution = highResolutionWaveform(pTrack);
        if (pHighResolution && pHighResolution->getDataSize() <= 1) {
            pHighResolution.reset();
        }
    }
    // Converts visual frames of the analysis waveform to those of the high
    // resolution waveform
    const double highResolutionRatio = pHighResolution
            ? waveform->getAudioVisualRatio() / pHighResolution->getAudioVisualRatio()
            : 0.0;
    const double highResolutionFramesPerPixel = visualIncrementPerPixel * highResolutionRatio;

    // 1st pass: the line within each column and its color
    m_columns.resize(pixelLength);
    m_traceLow.assign(pixelLength, 0.0f);
    m_traceHigh.assign(pixelLength, 0.0f);
    m_lineWidths.resize(pixelLength);
    m_scales.resize(pixelLength);
    float previousCenter = 0.0f;
    for (int pos = 0; pos < pixelLength; ++pos) {
        const double xVisualFrame = firstColumnVisualFrame + pos * visualIncrementPerPixel;
        ColumnColor color;
        if (pHighResolution) {
            // The column is centered at xVisualFrame
            const double center = xVisualFrame * highResolutionRatio;
            const int first = static_cast<int>(center - highResolutionFramesPerPixel / 2.0);
            const int last = std::max(first + 1,
                    static_cast<int>(center + highResolutionFramesPerPixel / 2.0));
            color = columnColor(pHighResolution->data(),
                    pHighResolution->getDataSize(),
                    first,
                    last,
                    lowGain,
                    midGain,
                    highGain);
        } else {
            const int visualFrame = static_cast<int>(xVisualFrame);
            color = columnColor(data,
                    dataSize,
                    visualFrame,
                    visualFrame + 1,
                    lowGain,
                    midGain,
                    highGain);
        }
        m_columns[pos].color = color.color;
        m_scales[pos] = heightFactor * color.eqGain;
        m_lineWidths[pos] = kLineWidthBass +
                (kLineWidthTreble - kLineWidthBass) * color.spectralPosition;

        const double binPosition = firstBinPosition + pos * binsPerPixel;
        // Silence before the start and after the end of the track
        if (binPosition + binsPerPixel > 0.0 && binPosition < binCount) {
            SampleRange range = traceRange(bins, binPosition, binsPerPixel);
            const float center = (range.low + range.high) / 2.0f;
            // Connect to the previous column, otherwise steep slopes would
            // break up into separate dots
            if (pos > 0) {
                range.low = std::min(range.low, previousCenter);
                range.high = std::max(range.high, previousCenter);
            }
            previousCenter = center;
            m_traceLow[pos] = range.low;
            m_traceHigh[pos] = range.high;
        }
    }

    // 2nd pass: widen the line horizontally by the line width as well.
    // Otherwise steep slopes would only be one pixel wide, much thinner than
    // flat parts. There is no axis, silence is drawn as a flat line in the
    // waveform color.
    for (int pos = 0; pos < pixelLength; ++pos) {
        // Rounded down, so thin treble lines are not widened at all
        const int lineRadius = static_cast<int>(m_lineWidths[pos] * devicePixelRatio / 2.0f);
        const int first = std::max(pos - lineRadius, 0);
        const int last = std::min(pos + lineRadius + 1, pixelLength);
        const float lineLow = *std::min_element(
                m_traceLow.begin() + first, m_traceLow.begin() + last);
        const float lineHigh = *std::max_element(
                m_traceHigh.begin() + first, m_traceHigh.begin() + last);

        const float halfLineWidth = m_lineWidths[pos] / 2.0f;
        m_columns[pos].top = halfBreadth - lineHigh * m_scales[pos] - halfLineWidth;
        m_columns[pos].bottom = halfBreadth - lineLow * m_scales[pos] + halfLineWidth;
    }

    return true;
}

ConstWaveformDetailPointer WaveformEnvelopeTrace::detail(const TrackPointer& pTrack) {
    const QString location = pTrack->getLocation();
    if (location != m_detailLocation) {
        m_detailLocation = location;
        m_pDetail.reset();
    }

    if (!m_pDetail) {
        m_pDetail = waveformDetailCache::request(pTrack);
    }

    return m_pDetail;
}

ConstHighResolutionWaveformPointer WaveformEnvelopeTrace::highResolutionWaveform(
        const TrackPointer& pTrack) {
    const QString location = pTrack->getLocation();
    if (location != m_highResolutionLocation) {
        m_highResolutionLocation = location;
        m_pHighResolutionWaveform.reset();
    }

    if (!m_pHighResolutionWaveform) {
        m_pHighResolutionWaveform = highResolutionWaveformCache::request(pTrack);
    }

    return m_pHighResolutionWaveform;
}
