#include "test/timecodesynthesizeramplitudemodulation.h"

#include <cmath>
#include <numbers>

namespace {

// Carrier amplitudes of a 0 and a 1 bit, relative to full scale. The ratio
// matches the Serato control CD. The ripple of the filter overshoots the high
// level, so leave some headroom.
constexpr double kLowLevel = 0.375;
constexpr double kHighLevel = 0.5;

// Excess bandwidth of the filter that shapes the envelope
constexpr double kRollOff = 1.0;

// A bit is centered on the middle of its carrier cycle
constexpr double kBitCenter = 0.5;

} // namespace

TimecodeSynthesizerAmplitudeModulation::TimecodeSynthesizerAmplitudeModulation(
        const TimecodeDefinition& definition, double sampleRate)
        : TimecodeSynthesizer(definition, sampleRate),
          m_negativePolarity(definition.negativePolarity),
          m_reversedPhase(definition.reversedPhase) {
}

TimecodeSynthesizer::Frame TimecodeSynthesizerAmplitudeModulation::synthesize(
        double cycle, double /* cyclesPerFrame */) {
    using namespace std;
    using numbers::pi;

    constexpr double kMean = (kHighLevel + kLowLevel) / 2.0;
    constexpr double kDeviation = (kHighLevel - kLowLevel) / 2.0;

    // The decoder reads a bit from the amplitude of the primary channel when
    // the secondary channel crosses zero, i.e. on a peak of the primary
    // channel. Put the peak with the polarity that the decoder reads into the
    // middle of the cycle, where the envelope has settled on the level of the
    // bit.
    const double cycleMiddle = floor(cycle) + kBitCenter;
    const double phase = 2.0 * pi * (cycle - cycleMiddle) + (m_negativePolarity ? pi : 0.0);
    const double amplitude = kMean + kDeviation * shapedBits(cycle, kBitCenter, kRollOff);

    // The secondary channel lags the primary channel by 90° when the record
    // plays forwards, unless the phase is reversed.
    const double primary = amplitude * cos(phase);
    const double secondary = amplitude * sin(phase) * (m_reversedPhase ? -1.0 : 1.0);

    return Frame{primary, secondary};
}
