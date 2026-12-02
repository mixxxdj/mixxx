#pragma once

#include "test/timecodesynthesizer.h"

/// Synthesizes the timecodes that encode the bits in the amplitude of the
/// carrier: Serato, Traktor MK1, MixVibes, Pioneer and Algoriddim. A carrier
/// cycle with a 1 bit is louder than one with a 0 bit.
class TimecodeSynthesizerAmplitudeModulation : public TimecodeSynthesizer {
  public:
    TimecodeSynthesizerAmplitudeModulation(
            const TimecodeDefinition& definition, double sampleRate);

  protected:
    Frame synthesize(double cycle, double cyclesPerFrame) override;

  private:
    bool m_negativePolarity;
    bool m_reversedPhase;
};
