#pragma once

#include "engine/engine.h"
#include "engine/engineobject.h"
#include "util/assert.h"
#include "util/defs.h"
#include "util/ringdelaybuffer.h"
#include "util/samplebuffer.h"
#include "util/types.h"

namespace {
static constexpr int kMaxDelayFrames =
        mixxx::audio::SampleRate::kValueMax - 1;
// Large enough to read a whole engine buffer with the maximum delay.
static constexpr int kDelayBufferSize =
        (kMaxDelayFrames + kMaxEngineFrames) *
        mixxx::kEngineChannelOutputCount;
} // anonymous namespace

/// The effect can produce the output signal with a specific delay caused
/// by the inner effect processing. Based on that the signal on the input
/// of the effect does not overlap with the signal on the effect output.
/// For using the effect in the Dry/Wet or Dry+Wet mode the dry signal
/// and wet signal do not overlap and the effect latency is recognizable.
///
/// The EngineEffectsDelay offers a solution to this situation by delaying
/// the input dry signal by a specific amount of delay. The signal delaying
/// handles the class method EngineEffectsDelay::process. The method
/// can be used for the one specific effect same as the effect chain if
/// the set delay is the delay of the whole effect chain (sum of the delay
/// of all effects in the effect chain).
///
/// After delaying the non-delayed signal, both signals (delayed
/// and non-delayed) can be mixed and used together.
class EngineEffectsDelay final : public EngineObject {
    Q_OBJECT
  public:
    EngineEffectsDelay();

    /// Called from the audio thread

    /// The method sets the number of frames of which will
    /// the EngineEffectsDelay::process method delays the input signal.
    /// By default, the EngineEffectsDelay::process method works with
    /// a zero delay. When is the delay set, the EngineEffectsDelay::process
    /// method works with this set delay value until the value is changed.
    void setDelayFrames(SINT delayFrames) {
        VERIFY_OR_DEBUG_ASSERT(delayFrames >= 0) {
            delayFrames = 0;
        }
        VERIFY_OR_DEBUG_ASSERT(delayFrames <= kMaxDelayFrames) {
            delayFrames = kMaxDelayFrames;
        }

        // Delay is reported from the effect chain by a number of frames
        // to aware problems with a number of channels. The inner
        // EngineEffectsDelay structure works with delay samples, so the value
        // is recalculated for the EngineEffectsDelay usage.
        m_currentDelaySamples = delayFrames * mixxx::kEngineChannelOutputCount;
    }

    /// The method delays the signal in place by the set number of frames. With
    /// a zero delay, the signal is left unchanged.
    ///
    /// If the delay has changed since the previous call, the output is
    /// crossfaded from the signal with the previous delay to the signal
    /// with the new delay.
    void process(CSAMPLE* pInOut, const std::size_t bufferSize) override;

  private:
    SINT m_currentDelaySamples;
    SINT m_prevDelaySamples;
    // Holds the signal with the new delay while crossfading.
    mixxx::SampleBuffer m_crossfadeBuffer;
    RingDelayBuffer m_delayBuffer;
};
