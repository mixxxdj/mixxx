#include "waveform/renderers/waveformrendererenvelope.h"

#include <QColor>
#include <QPainter>

#include "util/painterscope.h"
#include "waveform/renderers/waveformwidgetrenderer.h"

WaveformRendererEnvelope::WaveformRendererEnvelope(
        WaveformWidgetRenderer* waveformWidgetRenderer,
        ::WaveformRendererSignalBase::Options options)
        : WaveformRendererSignalBase(waveformWidgetRenderer, options),
          m_trace(options.testFlag(::WaveformRendererSignalBase::Option::HighDetail)) {
}

void WaveformRendererEnvelope::onSetup(const QDomNode&) {
}

void WaveformRendererEnvelope::draw(QPainter* painter, QPaintEvent*) {
    float allGain = 1.0f;
    float lowGain = 1.0f;
    float midGain = 1.0f;
    float highGain = 1.0f;
    getGains(&allGain, &lowGain, &midGain, &highGain);

    if (!m_trace.update(*m_pWaveformRenderer,
                m_pWaveformRenderer->getTrackInfo(),
                allGain,
                lowGain,
                midGain,
                highGain)) {
        return;
    }

    PainterScope painterScope(painter);

    const float devicePixelRatio =
            static_cast<float>(m_pWaveformRenderer->getDevicePixelRatio());
    painter->setRenderHints(QPainter::Antialiasing, false);
    painter->setWorldMatrixEnabled(false);
    painter->resetTransform();

    // Rotate if drawing vertical waveforms
    // and revert devicePixelRatio scaling in x direction, so there is one
    // column per device pixel.
    if (m_pWaveformRenderer->getOrientation() == Qt::Vertical) {
        painter->setTransform(QTransform(0, 1 / devicePixelRatio, 1, 0, 0, 0));
    } else {
        painter->setTransform(QTransform(1 / devicePixelRatio, 0, 0, 1, 0, 0));
    }

    const std::vector<WaveformEnvelopeTrace::Column>& columns = m_trace.columns();
    const int pixelLength = static_cast<int>(columns.size());
    for (int pos = 0; pos < pixelLength; ++pos) {
        const WaveformEnvelopeTrace::Column& column = columns[pos];
        painter->fillRect(QRectF(pos, column.top, 1, column.bottom - column.top),
                QColor::fromRgbF(column.color.x(), column.color.y(), column.color.z()));
    }
}
