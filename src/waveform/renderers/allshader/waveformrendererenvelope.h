#pragma once

#include "rendergraph/geometrynode.h"
#include "util/class.h"
#include "waveform/renderers/allshader/waveformrenderersignalbase.h"
#include "waveform/renderers/waveformenvelopetrace.h"

namespace allshader {
class WaveformRendererEnvelope;
} // namespace allshader

/// Draws the actual (signed) wave shape of the decoded audio, see
/// WaveformEnvelopeTrace.
class allshader::WaveformRendererEnvelope final
        : public allshader::WaveformRendererSignalBase,
          public rendergraph::GeometryNode {
  public:
    explicit WaveformRendererEnvelope(WaveformWidgetRenderer* waveformWidget,
            ::WaveformRendererSignalBase::Options options);

    // Pure virtual from WaveformRendererSignalBase, not used
    void onSetup(const QDomNode& node) override;

    // Virtuals for rendergraph::Node
    void preprocess() override;

  private:
    bool preprocessInner();

    WaveformEnvelopeTrace m_trace;

    DISALLOW_COPY_AND_ASSIGN(WaveformRendererEnvelope);
};
