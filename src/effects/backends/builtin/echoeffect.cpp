#include "effects/backends/builtin/echoeffect.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "effects/backends/effectmanifest.h"
#include "engine/effects/engineeffectparameter.h"
#include "util/math.h"
#include "util/rampingvalue.h"
#include "util/sample.h"

constexpr int EchoGroupState::kMaxDelaySeconds;

namespace {

constexpr int kChannels = 2;
static_assert(mixxx::kEngineChannelOutputCount == mixxx::audio::ChannelCount::stereo());
constexpr double kMinGlideDelaySeconds = 0.008;
constexpr double kMinSlewLimit = 0.30;
constexpr double kMaxSlewLimit = 0.75;
constexpr double kFullLowPassStep = 0.5;
static_assert(kFullLowPassStep < kMaxSlewLimit && kMaxSlewLimit < 1);
constexpr double kSlewKneeSeconds = 0.15;
constexpr double kGlideResponseSeconds = 0.008;
constexpr double kGlideFadeSeconds = 0.010;

void incrementRing(int* pIndex, int increment, int length) {
    const int index = *pIndex + increment;
    *pIndex = index < length ? index : index - length;
}

void decrementRing(int* pIndex, int decrement, int length) {
    const int index = *pIndex - decrement;
    *pIndex = index >= 0 ? index : index + length;
}

std::pair<CSAMPLE, CSAMPLE> readFractionalDelay(
        const EchoGroupState& state, double frames, double delayStep) {
    const int whole = static_cast<int>(frames);
    const auto fraction = static_cast<CSAMPLE_GAIN>(frames - whole);
    const int size = state.delay_buf.size();
    int newer = state.write_position;
    decrementRing(&newer, kChannels * whole, size);
    int older = newer;
    decrementRing(&older, kChannels, size);
    const auto interpolate = [&](int first, int second, int channel) {
        return std::lerp(state.delay_buf[first + channel],
                state.delay_buf[second + channel],
                fraction);
    };
    const auto left = interpolate(newer, older, 0);
    const auto right = interpolate(newer, older, 1);
    if (delayStep >= 0 || whole < 2 || whole > size / kChannels - 2) {
        return {left, right};
    }

    // At 1.5x playback the filter reaches [1, 2, 1]/4. Above that, blend
    // towards [1, 4, 6, 4, 1]/16 by moving weight from the center to the
    // two outer taps. Fade each pair out near the ends of the delay line.
    // The weights remain nonnegative and sum to one, including in the feedback loop.
    int next = newer;
    incrementRing(&next, kChannels, size);
    int previous = older;
    decrementRing(&previous, kChannels, size);
    const double margin = std::min(frames - 2, size / kChannels - 1 - frames);
    const double edgeGain = std::min(1.0, margin);
    const double speedup = -delayStep;
    const auto weight = static_cast<CSAMPLE_GAIN>(
            std::min(1.0, speedup / kFullLowPassStep) * edgeGain / 4);
    const auto lowPass = [&](CSAMPLE center, int channel) {
        return center +
                weight *
                ((interpolate(next, newer, channel) - center) +
                        (interpolate(older, previous, channel) - center));
    };
    const auto filteredLeft = lowPass(left, 0);
    const auto filteredRight = lowPass(right, 1);
    if (speedup <= kFullLowPassStep || margin <= 1) {
        return {filteredLeft, filteredRight};
    }
    int afterNext = next;
    incrementRing(&afterNext, kChannels, size);
    int beforePrevious = previous;
    decrementRing(&beforePrevious, kChannels, size);
    const double blend = (speedup - kFullLowPassStep) / (kMaxSlewLimit - kFullLowPassStep);
    const auto outerWeight = static_cast<CSAMPLE_GAIN>(blend * std::min(1.0, margin - 1) / 16);
    const auto correction = [&](CSAMPLE center, int channel) {
        return outerWeight *
                ((interpolate(afterNext, next, channel) - center) +
                        (interpolate(previous, beforePrevious, channel) - center));
    };
    return {filteredLeft + correction(left, 0), filteredRight + correction(right, 1)};
}

} // anonymous namespace

// static
QString EchoEffect::getId() {
    return "org.mixxx.effects.echo";
}

// static
EffectManifestPointer EchoEffect::getManifest() {
    EffectManifestPointer pManifest(new EffectManifest());

    pManifest->setAddDryToWet(true);
    pManifest->setEffectRampsFromDry(true);

    pManifest->setId(getId());
    pManifest->setName(QObject::tr("Echo"));
    pManifest->setShortName(QObject::tr("Echo"));
    pManifest->setAuthor("The Mixxx Team");
    pManifest->setVersion("1.0");
    pManifest->setDescription(QObject::tr(
            "Stores the input signal in a temporary buffer and outputs it after a short time"));

    EffectManifestParameterPointer delay = pManifest->addParameter();
    delay->setId("delay_time");
    delay->setName(QObject::tr("Time"));
    delay->setShortName(QObject::tr("Time"));
    delay->setDescription(QObject::tr(
            "Delay time\n"
            "1/8 - 2 beats if tempo is detected\n"
            "1/8 - 2 seconds if no tempo is detected\n"
            "Glide lowers the minimum to 8 ms outside beat quantization."));
    delay->setValueScaler(EffectManifestParameter::ValueScaler::Linear);
    delay->setUnitsHint(EffectManifestParameter::UnitsHint::Beats);
    delay->setRange(0.0, 0.5, 2.0);

    EffectManifestParameterPointer feedback = pManifest->addParameter();
    feedback->setId("feedback_amount");
    feedback->setName(QObject::tr("Feedback"));
    feedback->setShortName(QObject::tr("Feedback"));
    feedback->setDescription(QObject::tr(
            "Amount the echo fades each time it loops"));
    feedback->setValueScaler(EffectManifestParameter::ValueScaler::Linear);
    feedback->setUnitsHint(EffectManifestParameter::UnitsHint::Unknown);
    feedback->setRange(0.00, db2ratio(-3.0), 1.00);

    EffectManifestParameterPointer pingpong = pManifest->addParameter();
    pingpong->setId("pingpong_amount");
    pingpong->setName(QObject::tr("Ping Pong"));
    pingpong->setShortName(QObject::tr("Ping Pong"));
    pingpong->setDescription(
            QObject::tr("How much the echoed sound bounces between the left "
                        "and right sides of the stereo field"));
    pingpong->setValueScaler(EffectManifestParameter::ValueScaler::Linear);
    pingpong->setUnitsHint(EffectManifestParameter::UnitsHint::Unknown);
    pingpong->setRange(0.0, 0.0, 1.0);

    EffectManifestParameterPointer send = pManifest->addParameter();
    send->setId("send_amount");
    send->setName(QObject::tr("Send"));
    send->setShortName(QObject::tr("Send"));
    send->setDescription(QObject::tr(
            "How much of the signal to send into the delay buffer"));
    send->setValueScaler(EffectManifestParameter::ValueScaler::Linear);
    send->setUnitsHint(EffectManifestParameter::UnitsHint::Unknown);
    send->setDefaultLinkType(EffectManifestParameter::LinkType::Linked);
    send->setRange(0.0, db2ratio(-3.0), 1.0);

    EffectManifestParameterPointer quantize = pManifest->addParameter();
    quantize->setId("quantize");
    quantize->setName(QObject::tr("Quantize"));
    quantize->setShortName(QObject::tr("Quantize"));
    quantize->setDescription(QObject::tr(
            "Round the Time parameter to the nearest 1/4 beat."));
    quantize->setValueScaler(EffectManifestParameter::ValueScaler::Toggle);
    quantize->setUnitsHint(EffectManifestParameter::UnitsHint::Unknown);
    quantize->setRange(0, 1, 1);

    EffectManifestParameterPointer triplet = pManifest->addParameter();
    triplet->setId("triplet");
    triplet->setName(QObject::tr("Triplets"));
    triplet->setShortName(QObject::tr("Triplets"));
    triplet->setDescription(
            QObject::tr("When the Quantize parameter is enabled, divide "
                        "rounded 1/4 beats of Time parameter by 3."));
    triplet->setValueScaler(EffectManifestParameter::ValueScaler::Toggle);
    triplet->setUnitsHint(EffectManifestParameter::UnitsHint::Unknown);
    triplet->setRange(0, 0, 1);

    auto glide = pManifest->addParameter();
    glide->setId("glide");
    glide->setName(QObject::tr("Glide"));
    glide->setShortName(QObject::tr("Glide"));
    glide->setDescription(QObject::tr(
            "Smooth delay changes with a pitch bend. Zero uses crossfading."));
    glide->setValueScaler(EffectManifestParameter::ValueScaler::Linear);
    glide->setUnitsHint(EffectManifestParameter::UnitsHint::Seconds);
    glide->setRange(0.0, 0.0, 1.0);

    return pManifest;
}

void EchoEffect::loadEngineEffectParameters(
        const QMap<QString, EngineEffectParameterPointer>& parameters) {
    m_pDelayParameter = parameters.value("delay_time");
    m_pSendParameter = parameters.value("send_amount");
    m_pFeedbackParameter = parameters.value("feedback_amount");
    m_pPingPongParameter = parameters.value("pingpong_amount");
    m_pQuantizeParameter = parameters.value("quantize");
    m_pTripletParameter = parameters.value("triplet");
    m_pGlideParameter = parameters.value("glide");
}

void EchoEffect::processChannel(
        EchoGroupState* pGroupState,
        const CSAMPLE* pInput,
        CSAMPLE* pOutput,
        const mixxx::EngineParameters& engineParameters,
        const EffectEnableState enableState,
        const GroupFeatureState& groupFeatures) {
    // The minimum of the parameter is zero so the exact center of the knob is 1 beat.
    double period = m_pDelayParameter->value();
    const auto send_current = static_cast<CSAMPLE_GAIN>(m_pSendParameter->value());
    const auto feedback_current = static_cast<CSAMPLE_GAIN>(m_pFeedbackParameter->value());
    const auto pingpong_frac = static_cast<CSAMPLE_GAIN>(m_pPingPongParameter->value());

    const double glide = m_pGlideParameter->value();
    const bool useGlide = glide > 0;
    const bool wasGliding = pGroupState->glide_frames > 0;
    const bool glideRunning = useGlide || wasGliding;
    const bool quantized = groupFeatures.beat_length && m_pQuantizeParameter->toBool();
    if (quantized) {
        period = std::max(roundToFraction(period, 4), 1 / 8.0);
        if (m_pTripletParameter->toBool()) {
            period /= 3.0;
        }
    }
    const double sampleRate = engineParameters.sampleRate();
    const int bufferSize = pGroupState->delay_buf.size();
    const auto delayFrames = [&](double time, double minimumSeconds) {
        const double seconds = groupFeatures.beat_length
                ? time * groupFeatures.beat_length->seconds
                : time;
        const double frames = std::max(minimumSeconds, seconds) * sampleRate;
        return std::clamp(frames, 1.0, static_cast<double>(bufferSize / kChannels));
    };
    const double legacyPeriod = quantized ? period : std::max(period, 1 / 8.0);
    const double legacyFrames = delayFrames(legacyPeriod, 1.0 / sampleRate);
    const int delay_samples = kChannels * static_cast<int>(legacyFrames);
    const double target = glideRunning && !quantized
            ? delayFrames(period, kMinGlideDelaySeconds)
            : legacyFrames;
    const double fadeStep = glideRunning ? 1.0 / (kGlideFadeSeconds * sampleRate) : 0.0;
    if (useGlide) {
        if (enableState == EffectEnableState::Enabling || !wasGliding) {
            const int previousDelay = pGroupState->prev_delay_samples;
            const bool startAtTarget = enableState == EffectEnableState::Enabling ||
                    previousDelay == 0;
            pGroupState->glide_frames = startAtTarget ? target : previousDelay / kChannels;
            pGroupState->glide_command_frames = pGroupState->glide_frames;
            pGroupState->glide_mix = 1;
            if (startAtTarget) {
                pGroupState->ping_pong = 0;
            }
        }
        pGroupState->glide_alpha = -std::expm1(-1.0 / (glide * sampleRate));
    }
    const double responseAlpha = glideRunning
            ? -std::expm1(-1.0 / (kGlideResponseSeconds * sampleRate))
            : 0.0;

    const int previousDelay = pGroupState->glide_mix == 1
            ? delay_samples
            : pGroupState->prev_delay_samples;
    int prev_read_position = pGroupState->write_position;
    decrementRing(&prev_read_position, previousDelay, bufferSize);
    int read_position = pGroupState->write_position;
    decrementRing(&read_position, delay_samples, bufferSize);
    // During a mode transition, keep coincident legacy taps coincident for the
    // whole callback. Echo's original crossfade advances its old tap only when read.
    const bool switchingLegacyTaps = prev_read_position != read_position;

    RampingValue<CSAMPLE_GAIN> send(pGroupState->prev_send,
            send_current,
            engineParameters.framesPerBuffer());
    // Feedback the delay buffer and then add the new input.

    RampingValue<CSAMPLE_GAIN> feedback(pGroupState->prev_feedback,
            feedback_current,
            engineParameters.framesPerBuffer());

    int rampIndex = 0;
    //TODO: rewrite to remove assumption of stereo buffer
    for (SINT i = 0;
            i < engineParameters.samplesPerBuffer();
            i += engineParameters.channelCount()) {
        CSAMPLE_GAIN send_ramped = send.getNth(rampIndex);
        CSAMPLE_GAIN feedback_ramped = feedback.getNth(rampIndex);
        ++rampIndex;

        CSAMPLE bufferedSampleLeft = 0;
        CSAMPLE bufferedSampleRight = 0;
        double& glideMix = pGroupState->glide_mix;
        if (glideMix < 1 || !useGlide) {
            bufferedSampleLeft = pGroupState->delay_buf[read_position];
            bufferedSampleRight = pGroupState->delay_buf[read_position + 1];
            if (glideRunning ? switchingLegacyTaps : read_position != prev_read_position) {
                const CSAMPLE_GAIN frac = static_cast<CSAMPLE_GAIN>(i) /
                        engineParameters.samplesPerBuffer();
                bufferedSampleLeft *= frac;
                bufferedSampleRight *= frac;
                bufferedSampleLeft += pGroupState->delay_buf[prev_read_position] * (1 - frac);
                bufferedSampleRight +=
                        pGroupState->delay_buf[prev_read_position + 1] * (1 - frac);
                incrementRing(&prev_read_position, kChannels, bufferSize);
            }
            incrementRing(&read_position, kChannels, bufferSize);
        }

        double cycle = delay_samples;
        if (glideMix > 0) {
            // Fast sweeps build a larger tracking error. Let the slew limit
            // grow with that error, without estimating knob speed from sparse
            // controller events. Bound the smoothed step too, since a sample
            // rate drop can abruptly increase responseAlpha.
            double& command = pGroupState->glide_command_frames;
            const double error = target - command;
            double step = pGroupState->glide_alpha * error;
            if (std::abs(step) > kMinSlewLimit) {
                const double distance = std::abs(error);
                const double limit = kMinSlewLimit +
                        (kMaxSlewLimit - kMinSlewLimit) * distance /
                                (distance + kSlewKneeSeconds * sampleRate);
                step = std::clamp(step, -limit, limit);
            }
            command += step;
            double& frames = pGroupState->glide_frames;
            const double oldFrames = frames;
            const double delayStep = std::clamp(responseAlpha * (command - frames),
                    -kMaxSlewLimit,
                    kMaxSlewLimit);
            frames += delayStep;
            const auto [left, right] = readFractionalDelay(*pGroupState, frames, delayStep);
            if (glideMix == 1) {
                bufferedSampleLeft = left;
                bufferedSampleRight = right;
            } else {
                const auto mix = static_cast<CSAMPLE_GAIN>(glideMix);
                const auto weight = mix * mix * (3 - 2 * mix);
                bufferedSampleLeft = std::lerp(bufferedSampleLeft, left, weight);
                bufferedSampleRight = std::lerp(bufferedSampleRight, right, weight);
            }
            pGroupState->ping_pong *= frames / oldFrames;
            cycle = kChannels * frames;
        }

        // Actual delays distort and saturate, so clamp the buffer here.
        pGroupState->delay_buf[pGroupState->write_position] = SampleUtil::clampSample(
                bufferedSampleLeft * feedback_ramped +
                pInput[i] * send_ramped);
        pGroupState->delay_buf[pGroupState->write_position + 1] = SampleUtil::clampSample(
                bufferedSampleRight * feedback_ramped +
                pInput[i + 1] * send_ramped);

        // Pingpong the output.  If the pingpong value is zero, all of the
        // math below should result in a simple copy of delay buf to pOutput.
        if (pGroupState->ping_pong < cycle / 2) {
            // Left sample plus a fraction of the right sample, normalized
            // by 1 + fraction.
            pOutput[i] =
                    (bufferedSampleLeft + bufferedSampleRight * pingpong_frac) /
                    (1 + pingpong_frac);
            // Right sample reduced by (1 - fraction)
            pOutput[i + 1] = bufferedSampleRight * (1 - pingpong_frac);
        } else {
            // Left sample reduced by (1 - fraction)
            pOutput[i] = bufferedSampleLeft * (1 - pingpong_frac);
            // Right sample plus fraction of left sample, normalized by
            // 1 + fraction
            pOutput[i + 1] =
                    (bufferedSampleRight + bufferedSampleLeft * pingpong_frac) /
                    (1 + pingpong_frac);
        }

        incrementRing(&pGroupState->write_position, kChannels, bufferSize);

        if (++pGroupState->ping_pong >= cycle) {
            pGroupState->ping_pong = glideMix > 0 ? pGroupState->ping_pong - cycle : 0;
        }
        if (useGlide && glideMix < 1) {
            glideMix = std::min(1.0, glideMix + fadeStep);
        } else if (!useGlide && glideMix > 0) {
            glideMix = std::max(0.0, glideMix - fadeStep);
            if (glideMix == 0) {
                const double mapped = std::floor(pGroupState->ping_pong * delay_samples / cycle);
                pGroupState->ping_pong = mapped < delay_samples ? mapped : 0;
                pGroupState->clearGlide();
            }
        }
    }

    // The ramping of the send parameter handles ramping when enabling, so
    // this effect must handle ramping to dry when disabling itself (instead
    // of being handled by EngineEffect::process).
    pGroupState->prev_delay_samples = delay_samples;
    if (enableState == EffectEnableState::Disabling) {
        SampleUtil::applyRampingGain(pOutput, 1.0, 0.0, engineParameters.samplesPerBuffer());
        pGroupState->delay_buf.clear();
        pGroupState->prev_send = 0;
        if (glideRunning) {
            pGroupState->clearGlide();
            pGroupState->ping_pong = 0;
            pGroupState->prev_delay_samples = 0;
        }
    } else {
        pGroupState->prev_send = send_current;
    }

    pGroupState->prev_feedback = feedback_current;
}
