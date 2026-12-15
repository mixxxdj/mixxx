#include "waveform/renderers/allshader/waveformrendererenvelope.h"

#include <QVector4D>

#include "rendergraph/material/rgbamaterial.h"
#include "rendergraph/vertexupdaters/rgbavertexupdater.h"
#include "track/track.h"
#include "waveform/renderers/waveformwidgetrenderer.h"
#include "waveform/waveform.h"

using namespace rendergraph;

namespace allshader {

WaveformRendererEnvelope::WaveformRendererEnvelope(WaveformWidgetRenderer* waveformWidget,
        ::WaveformRendererSignalBase::Options options)
        : WaveformRendererSignalBase(waveformWidget, options),
          m_trace(options.testFlag(::WaveformRendererSignalBase::Option::HighDetail)) {
    initForRectangles<RGBAMaterial>(0);
    setUsePreprocess(true);
}

void WaveformRendererEnvelope::onSetup(const QDomNode&) {
}

void WaveformRendererEnvelope::preprocess() {
    if (!preprocessInner()) {
        if (geometry().vertexCount() != 0) {
            geometry().allocate(0);
            markDirtyGeometry();
        }
    }
}

bool WaveformRendererEnvelope::preprocessInner() {
    TrackPointer pTrack = m_pWaveformRenderer->getTrackInfo();
    if (!pTrack) {
        return false;
    }

#ifdef __STEM__
    ConstWaveformPointer waveform = pTrack->getWaveform();
    auto stemInfo = pTrack->getStemInfo();
    // If this track is a stem track, skip the rendering
    if (!stemInfo.isEmpty() && waveform && waveform->hasStem() && !m_ignoreStem) {
        return false;
    }
#endif

    float allGain = 1.0f;
    float lowGain = 1.0f;
    float midGain = 1.0f;
    float highGain = 1.0f;
    getGains(&allGain, &lowGain, &midGain, &highGain);

    if (!m_trace.update(*m_pWaveformRenderer, pTrack, allGain, lowGain, midGain, highGain)) {
        return false;
    }

    const std::vector<WaveformEnvelopeTrace::Column>& columns = m_trace.columns();
    const int pixelLength = static_cast<int>(columns.size());
    const float devicePixelRatio =
            static_cast<float>(m_pWaveformRenderer->getDevicePixelRatio());
    const float invDevicePixelRatio = 1.f / devicePixelRatio;
    const float halfPixelSize = 0.5f / devicePixelRatio;

    const int numVerticesPerRectangle = 6; // 2 triangles
    // One rectangle per column
    const int reserved = numVerticesPerRectangle * pixelLength;

    geometry().setDrawingMode(Geometry::DrawingMode::Triangles);
    geometry().allocate(reserved);
    markDirtyGeometry();

    RGBAVertexUpdater vertexUpdater{geometry().vertexDataAs<Geometry::RGBAColoredPoint2D>()};

    for (int pos = 0; pos < pixelLength; ++pos) {
        const WaveformEnvelopeTrace::Column& column = columns[pos];
        const float fpos = static_cast<float>(pos) * invDevicePixelRatio;
        vertexUpdater.addRectangle({fpos - halfPixelSize, column.top},
                {fpos + halfPixelSize, column.bottom},
                QVector4D(column.color, 1.0f));
    }

    DEBUG_ASSERT(reserved == vertexUpdater.index());

    markDirtyMaterial();

    return true;
}

} // namespace allshader
