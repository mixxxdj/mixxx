#include "waveform/renderers/allshader/waveformrenderersignalbase.h"

#include "control/controlproxy.h"

namespace allshader {

WaveformRendererSignalBase::WaveformRendererSignalBase(
        WaveformWidgetRenderer* waveformWidget)
        : ::WaveformRendererSignalBase(waveformWidget) {
}

bool WaveformRendererSignalBase::onInit() {
    if (m_ignoreEqGain) {
        // Without the EQ knob and kill switch proxies, they are not visualized
        m_pLowFilterControlObject.reset();
        m_pMidFilterControlObject.reset();
        m_pHighFilterControlObject.reset();
        m_pLowKillControlObject.reset();
        m_pMidKillControlObject.reset();
        m_pHighKillControlObject.reset();
    }
    return true;
}

void WaveformRendererSignalBase::draw(QPainter*, QPaintEvent*) {
    DEBUG_ASSERT(false);
}

} // namespace allshader
