#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "test/timecodedefinitions.h"
#include "util/types.h"

/// Synthesizes the signal of a timecode record or CD, so that tests can feed
/// the decoder with a needle at a known position and speed.
///
/// All timecodes consist of a stereo carrier, whose channels are 90° out of
/// phase to encode the direction, and of one bit per carrier cycle. The bit
/// sequence comes from a linear feedback shift register, so that any `bits`
/// consecutive bits identify the position on the record. How the bits are
/// modulated onto the carrier is up to the subclasses.
class TimecodeSynthesizer {
  public:
    /// Create the synthesizer for the modulation of the given timecode.
    static std::unique_ptr<TimecodeSynthesizer> create(
            const TimecodeDefinition& definition, double sampleRate);

    virtual ~TimecodeSynthesizer() = default;

    /// Drop the needle at `positionMs` from the start of the timecode.
    virtual void seek(double positionMs);

    /// Position of the needle in milliseconds from the start of the timecode.
    double positionMs() const;

    /// Number of milliseconds the decoder lags behind the needle while playing
    /// forwards, because it reports where the bits that it has collected so far
    /// started.
    double decoderLagMs() const;

    /// Render `frames` stereo frames with the record turning at `pitch` times
    /// the nominal speed. A negative pitch plays the record backwards.
    std::vector<CSAMPLE> render(std::size_t frames, double pitch = 1.0);

  protected:
    struct Frame {
        double primary;
        double secondary;
    };

    TimecodeSynthesizer(const TimecodeDefinition& definition, double sampleRate);

    /// The signal of both channels with the needle at `cycle`, counted in
    /// carrier cycles from the start of the timecode. The needle moves on by
    /// `cyclesPerFrame`, which is negative when the record plays backwards.
    /// Called once per frame in the order of the rendered frames.
    virtual Frame synthesize(double cycle, double cyclesPerFrame) = 0;

    /// The bits around `cycle` after shaping them with a root-raised-cosine
    /// filter to limit their bandwidth, like on a real record. The result is
    /// -1 for a 0 bit and 1 for a 1 bit, apart from the ripple of the filter.
    /// `center` is the position within its carrier cycle that a bit is
    /// centered on and `rollOff` the excess bandwidth of the filter.
    double shapedBits(double cycle, double center, double rollOff) const;

    double sampleRate() const {
        return m_sampleRate;
    }

  private:
    std::vector<std::uint8_t> m_bits;
    double m_cyclesPerSecond;
    double m_sampleRate;
    double m_cycle;
    double m_decoderLagCycles;
    bool m_leftIsPrimary;
};
