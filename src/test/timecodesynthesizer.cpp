#include "test/timecodesynthesizer.h"

#include <cmath>
#include <numbers>

#include "test/timecodesynthesizeramplitudemodulation.h"
#include "test/timecodesynthesizeroffsetmodulation.h"

namespace {

// Number of carrier cycles that the filter reaches to either side of a bit
constexpr int kFilterSpan = 4;

/// Impulse response of a root-raised-cosine filter with the roll-off factor β
/// and a symbol duration of one:
///
///            sin(π t (1 - β)) + 4 β t cos(π t (1 + β))
///     h(t) = -----------------------------------------
///                     π t (1 - (4 β t)²)
///
/// The fraction is 0/0 at two points, where the limits are used instead:
///
///     h(0)          = 1 - β + 4 β / π
///     h(± 1 / (4β)) = β / √2 ((1 + 2/π) sin(π / (4β)) + (1 - 2/π) cos(π / (4β)))
///
/// The result is divided by h(0), so that the peak of the response is one.
///
/// See https://en.wikipedia.org/wiki/Root-raised-cosine_filter
double rootRaisedCosine(double t, double beta) {
    using namespace std;
    using numbers::pi;
    using numbers::sqrt2;

    constexpr double kEpsilon = 1e-9;

    const double peak = 1 - beta + 4 * beta / pi;

    if (abs(t) < kEpsilon) {
        return 1;
    }

    if (abs(abs(t) - 1 / (4 * beta)) < kEpsilon) {
        const double x = pi / (4 * beta);
        const double limit = beta / sqrt2 * ((1 + 2 / pi) * sin(x) + (1 - 2 / pi) * cos(x));

        return limit / peak;
    }

    const double numerator = sin(pi * t * (1 - beta)) + 4 * beta * t * cos(pi * t * (1 + beta));
    const double denominator = pi * t * (1 - pow(4 * beta * t, 2));

    return numerator / denominator / peak;
}

/// Bit `index` of a shift register value that is split into two halves.
bool registerBit(std::uint64_t low, std::uint64_t high, int index) {
    const std::uint64_t half = index < 64 ? low : high;

    return (half >> (index % 64)) & 0x1;
}

/// The bit sequence of the timecode in the order it is cut into the record,
/// one bit per carrier cycle.
std::vector<std::uint8_t> bitSequence(const TimecodeDefinition& definition) {
    // The shift register of xwax holds the `bits` bits that follow a position,
    // starting at its least significant bit. Moving on by one cycle shifts in
    // the parity of the tapped bits at the top. So the record starts with the
    // seed and each further bit is the parity of the tapped bits out of the
    // `bits` bits before it. The lowest bit is always tapped.
    std::vector<std::size_t> taps{0};

    for (int i = 1; i < definition.bits; ++i) {
        if (registerBit(definition.taps, definition.tapsHigh, i)) {
            taps.push_back(i);
        }
    }

    std::vector<std::uint8_t> bits(definition.length + definition.bits);

    for (int i = 0; i < definition.bits; ++i) {
        bits[i] = registerBit(definition.seed, definition.seedHigh, i);
    }

    for (std::size_t i = 0; i < definition.length; ++i) {
        std::uint8_t parity = 0;

        for (const std::size_t tap : taps) {
            parity ^= bits[i + tap];
        }

        bits[i + definition.bits] = parity;
    }

    return bits;
}

} // namespace

// static
std::unique_ptr<TimecodeSynthesizer> TimecodeSynthesizer::create(
        const TimecodeDefinition& definition, double sampleRate) {
    if (definition.offsetModulation) {
        return std::make_unique<TimecodeSynthesizerOffsetModulation>(definition, sampleRate);
    }

    return std::make_unique<TimecodeSynthesizerAmplitudeModulation>(definition, sampleRate);
}

TimecodeSynthesizer::TimecodeSynthesizer(const TimecodeDefinition& definition, double sampleRate)
        : m_bits(bitSequence(definition)),
          m_cyclesPerSecond(definition.resolution),
          m_sampleRate(sampleRate),
          m_cycle(0.0),
          m_decoderLagCycles(definition.bits - 1),
          m_leftIsPrimary(definition.leftIsPrimary) {
}

void TimecodeSynthesizer::seek(double positionMs) {
    m_cycle = positionMs / 1000.0 * m_cyclesPerSecond;
}

double TimecodeSynthesizer::positionMs() const {
    return m_cycle / m_cyclesPerSecond * 1000.0;
}

double TimecodeSynthesizer::decoderLagMs() const {
    return m_decoderLagCycles / m_cyclesPerSecond * 1000.0;
}

double TimecodeSynthesizer::shapedBits(double cycle, double center, double rollOff) const {
    // Each bit is an impulse within its carrier cycle, positive for a 1 and
    // negative for a 0, which the filter spreads over its neighbours.
    const auto current = static_cast<std::ptrdiff_t>(std::floor(cycle));
    const auto size = static_cast<std::ptrdiff_t>(m_bits.size());

    double shaped = 0.0;

    for (std::ptrdiff_t i = current - kFilterSpan; i <= current + kFilterSpan; ++i) {
        // The lead-in and the run-out carry no bits, only the carrier
        if (i < 0 || i >= size) {
            continue;
        }

        const double symbol = m_bits[i] ? 1.0 : -1.0;
        const double bitCenter = static_cast<double>(i) + center;

        shaped += symbol * rootRaisedCosine(cycle - bitCenter, rollOff);
    }

    return shaped;
}

std::vector<CSAMPLE> TimecodeSynthesizer::render(std::size_t frames, double pitch) {
    const double cyclesPerFrame = pitch * m_cyclesPerSecond / m_sampleRate;

    std::vector<CSAMPLE> samples;
    samples.reserve(frames * 2);

    for (std::size_t i = 0; i < frames; ++i) {
        const Frame frame = synthesize(m_cycle, cyclesPerFrame);
        const double left = m_leftIsPrimary ? frame.primary : frame.secondary;
        const double right = m_leftIsPrimary ? frame.secondary : frame.primary;

        samples.push_back(static_cast<CSAMPLE>(left));
        samples.push_back(static_cast<CSAMPLE>(right));

        m_cycle += cyclesPerFrame;
    }

    return samples;
}
