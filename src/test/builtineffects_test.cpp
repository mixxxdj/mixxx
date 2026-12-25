#include <gtest/gtest.h>

#include <QMap>
#include <QSet>
#include <cmath>

#include "effects/backends/builtin/autopaneffect.h"
#include "effects/backends/builtin/echoeffect.h"
#include "effects/backends/builtin/flangereffect.h"
#include "effects/backends/builtin/glitcheffect.h"
#include "effects/backends/builtin/phasereffect.h"
#include "engine/channelhandle.h"
#include "engine/effects/engineeffectparameter.h"
#include "engine/effects/groupfeaturestate.h"
#include "engine/engine.h"
#include "test/mixxxtest.h"
#include "util/samplebuffer.h"

namespace {

template <typename EffectType>
void verifyZeroBeatLengthProducesFiniteOutput() {
    EffectType effect;
    EffectManifestPointer pManifest = EffectType::getManifest();
    QMap<QString, EngineEffectParameterPointer> parameters;
    for (const auto& pParamManifest : pManifest->parameters()) {
        parameters.insert(pParamManifest->id(),
                EngineEffectParameterPointer::create(pParamManifest));
    }
    effect.loadEngineEffectParameters(parameters);

    const mixxx::EngineParameters engineParameters(
            mixxx::audio::SampleRate(44100),
            1024);

    ChannelHandleFactory factory;
    const QString group = QStringLiteral("[Channel1]");
    const ChannelHandle channel = factory.getOrCreateHandle(group);
    const QSet<ChannelHandleAndGroup> channels{ChannelHandleAndGroup(channel, group)};
    effect.initialize(channels, channels, engineParameters);

    mixxx::SampleBuffer input(engineParameters.samplesPerBuffer());
    mixxx::SampleBuffer output(engineParameters.samplesPerBuffer());
    for (SINT i = 0; i < input.size(); ++i) {
        input[i] = 0.25f * std::sin(static_cast<float>(i) * 0.1f);
    }

    GroupFeatureState groupFeatures;
    groupFeatures.beat_length = GroupFeatureBeatLength{0.0, 1.0};
    groupFeatures.beat_fraction_buffer_end = 0.0;

    // Run multiple buffers so state dependent on previous period is also exercised.
    for (int iter = 0; iter < 3; ++iter) {
        const EffectEnableState enableState =
                iter == 0 ? EffectEnableState::Enabling : EffectEnableState::Enabled;
        effect.process(
                channel,
                channel,
                input.data(),
                output.data(),
                engineParameters,
                enableState,
                groupFeatures);
        for (SINT i = 0; i < output.size(); ++i) {
            ASSERT_TRUE(std::isfinite(output[i]))
                    << "Non-finite sample at iter=" << iter << " index=" << i;
        }
    }
}

class BuiltinEffectsTest : public MixxxTest {};

TEST_F(BuiltinEffectsTest, ZeroBeatLengthDoesNotCrashOrProduceNaN) {
    verifyZeroBeatLengthProducesFiniteOutput<AutoPanEffect>();
    verifyZeroBeatLengthProducesFiniteOutput<EchoEffect>();
    verifyZeroBeatLengthProducesFiniteOutput<FlangerEffect>();
    verifyZeroBeatLengthProducesFiniteOutput<GlitchEffect>();
    verifyZeroBeatLengthProducesFiniteOutput<PhaserEffect>();
}

} // namespace
