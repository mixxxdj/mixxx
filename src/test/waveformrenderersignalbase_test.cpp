#include "waveform/renderers/allshader/waveformrenderersignalbase.h"

#include <gtest/gtest.h>

#include "control/controlobject.h"
#include "test/mixxxtest.h"
#include "waveform/renderers/waveformwidgetrenderer.h"

namespace {

const QString kGroup = QStringLiteral("[Channel1]");
const QString kEffectGroup = QStringLiteral("[EqualizerRack1_[Channel1]_Effect1]");

class TestSignalRenderer : public allshader::WaveformRendererSignalBase {
  public:
    using allshader::WaveformRendererSignalBase::getGains;
    using allshader::WaveformRendererSignalBase::WaveformRendererSignalBase;

    void onSetup(const QDomNode&) override {
    }
};

class WaveformRendererSignalBaseTest : public MixxxTest {
  protected:
    void expectGains(bool ignoreEqGain,
            float low,
            float mid,
            float high) {
        TestSignalRenderer renderer(&m_waveformWidgetRenderer);
        renderer.setIgnoreEqGain(ignoreEqGain);
        ASSERT_TRUE(renderer.init());
        renderer.setLowVisualGain(2.0);
        renderer.setMidVisualGain(3.0);
        renderer.setHighVisualGain(0.5);
        float gains[3] = {};
        renderer.getGains(nullptr, &gains[0], &gains[1], &gains[2]);
        EXPECT_FLOAT_EQ(low, gains[0]);
        EXPECT_FLOAT_EQ(mid, gains[1]);
        EXPECT_FLOAT_EQ(high, gains[2]);
    }

    ControlObject m_eqEnabled{ConfigKey(kGroup, QStringLiteral("filterWaveformEnable"))};
    ControlObject m_lowEq{ConfigKey(kEffectGroup, QStringLiteral("parameter1"))};
    ControlObject m_midEq{ConfigKey(kEffectGroup, QStringLiteral("parameter2"))};
    ControlObject m_highEq{ConfigKey(kEffectGroup, QStringLiteral("parameter3"))};
    ControlObject m_lowKill{ConfigKey(kEffectGroup, QStringLiteral("button_parameter1"))};
    ControlObject m_midKill{ConfigKey(kEffectGroup, QStringLiteral("button_parameter2"))};
    ControlObject m_highKill{ConfigKey(kEffectGroup, QStringLiteral("button_parameter3"))};
    WaveformWidgetRenderer m_waveformWidgetRenderer{kGroup};
};

TEST_F(WaveformRendererSignalBaseTest, IgnoreEqGain) {
    m_eqEnabled.set(1.0);
    m_lowEq.set(0.5);
    m_midEq.set(1.0);
    m_highEq.set(4.0);
    m_midKill.set(1.0);

    // EQ knobs, kill switches and visual gains
    expectGains(false, 1.0f, 0.0f, 2.0f);
    m_lowKill.set(1.0);
    m_highKill.set(1.0);
    // Only the visual gains
    expectGains(true, 2.0f, 3.0f, 0.5f);

    // No per-band gain at all if EQs are disabled
    m_eqEnabled.set(0.0);
    expectGains(false, 1.0f, 1.0f, 1.0f);
    expectGains(true, 1.0f, 1.0f, 1.0f);
}

} // namespace
