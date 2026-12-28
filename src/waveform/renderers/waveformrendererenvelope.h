#pragma once

#include "util/class.h"
#include "waveform/renderers/waveformenvelopetrace.h"
#include "waveformrenderersignalbase.h"

/// Software (QPainter) version of allshader::WaveformRendererEnvelope, used
/// when waveform acceleration is disabled.
class WaveformRendererEnvelope : public WaveformRendererSignalBase {
  public:
    explicit WaveformRendererEnvelope(
            WaveformWidgetRenderer* waveformWidget, ::WaveformRendererSignalBase::Options options);

    void onSetup(const QDomNode& node) override;

    void draw(QPainter* painter, QPaintEvent* event) override;

  private:
    WaveformEnvelopeTrace m_trace;

    DISALLOW_COPY_AND_ASSIGN(WaveformRendererEnvelope);
};
