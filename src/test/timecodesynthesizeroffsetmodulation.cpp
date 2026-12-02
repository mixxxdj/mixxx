#include "test/timecodesynthesizeroffsetmodulation.h"

#include <cmath>
#include <numbers>

namespace {

// Amplitude of the carrier relative to full scale and the offset of a bit in
// relation to it, which is larger on the records than on the CD.
constexpr double kCarrierLevel = 0.4;
constexpr double kOffsetRatioVinyl = 0.6;
constexpr double kOffsetRatioCd = 0.5;

// Time constant in seconds with which the offset decays
constexpr double kDecayVinyl = 0.0015;
constexpr double kDecayCd = 0.02;

// Excess bandwidth of the filter that shapes the offset
constexpr double kRollOff = 0.5;

// A bit is centered on the middle of its carrier cycle, where the primary
// channel has its positive peak. The offset lags the carrier by this time in
// seconds though, in the recordings of the records as well as of the CD.
constexpr double kBitCenter = 0.5;
constexpr double kOffsetDelay = 0.0001;

} // namespace

TimecodeSynthesizerOffsetModulation::TimecodeSynthesizerOffsetModulation(
        const TimecodeDefinition& definition, double sampleRate)
        : TimecodeSynthesizer(definition, sampleRate),
          m_offsetLevel(kCarrierLevel * (definition.cd ? kOffsetRatioCd : kOffsetRatioVinyl)),
          m_decayPerFrame(std::exp(
                  -1.0 / ((definition.cd ? kDecayCd : kDecayVinyl) * sampleRate))),
          m_decayedOffset(0.0),
          m_previousOffset(0.0) {
}

void TimecodeSynthesizerOffsetModulation::seek(double positionMs) {
    TimecodeSynthesizer::seek(positionMs);

    // The needle is lifted, so it starts from its rest position
    m_decayedOffset = 0.0;
    m_previousOffset = 0.0;
}

double TimecodeSynthesizerOffsetModulation::decay(double offset) {
    m_decayedOffset = m_decayPerFrame * (m_decayedOffset + offset - m_previousOffset);
    m_previousOffset = offset;

    return m_decayedOffset;
}

TimecodeSynthesizer::Frame TimecodeSynthesizerOffsetModulation::synthesize(
        double cycle, double cyclesPerFrame) {
    using namespace std;
    using numbers::pi;

    // The delay is a time, so the bits move within the carrier cycle with the
    // speed and the direction of the record.
    const double delayedCycles = kOffsetDelay * sampleRate() * cyclesPerFrame;
    const double bits = shapedBits(cycle, kBitCenter + delayedCycles, kRollOff);
    const double offset = decay(m_offsetLevel * bits);

    // The secondary channel lags the primary channel by 90° when the record
    // plays forwards.
    const double phase = 2.0 * pi * (cycle - kBitCenter);
    const double primary = kCarrierLevel * cos(phase) + offset;
    const double secondary = kCarrierLevel * sin(phase) + offset;

    return Frame{primary, secondary};
}
