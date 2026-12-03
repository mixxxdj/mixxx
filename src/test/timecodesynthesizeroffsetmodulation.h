#pragma once

#include "test/timecodesynthesizer.h"

/// Synthesizes the Traktor MK2 timecodes, which keep the amplitude of the
/// carrier constant and add the bits as an offset to both channels instead: a
/// 1 bit shifts the carrier up and a 0 bit shifts it down.
///
/// A needle can't hold such an offset and returns to its rest position, so
/// that the offset decays back to zero after each bit change when the
/// timecode is played from vinyl. The signal of the CD does so too, but far
/// slower.
class TimecodeSynthesizerOffsetModulation : public TimecodeSynthesizer {
  public:
    TimecodeSynthesizerOffsetModulation(
            const TimecodeDefinition& definition, double sampleRate);

    void seek(double positionMs) override;

  protected:
    Frame synthesize(double cycle, double cyclesPerFrame) override;

  private:
    /// Let the offset decay with a first order high-pass filter.
    double decay(double offset);

    double m_offsetLevel;
    double m_decayPerFrame;
    double m_decayedOffset;
    double m_previousOffset;
};
