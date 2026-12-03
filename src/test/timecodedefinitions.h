#pragma once

#include <cstddef>
#include <cstdint>

/// Describes a timecode for the synthesizer. This intentionally duplicates
/// the definitions of xwax in timecoder.c instead of reading them, so that an
/// accidental change of a definition there makes the tests fail.
struct TimecodeDefinition {
    /// Name of the definition in xwax
    const char* name;
    /// Carrier cycles per second at nominal speed
    int resolution;
    /// Number of bits in the shift register
    int bits;
    /// Shift register value at the start of the timecode
    std::uint64_t seed;
    /// Central taps of the shift register, excluding the end taps
    std::uint64_t taps;
    /// Length of the timecode in carrier cycles
    std::size_t length;
    /// The left instead of the right channel is the primary channel, which
    /// carries the bits (SWITCH_PRIMARY in xwax).
    bool leftIsPrimary{false};
    /// The secondary channel leads the primary channel by 90° instead of
    /// lagging it when the record plays forwards (SWITCH_PHASE in xwax).
    bool reversedPhase{false};
    /// The bits sit on the negative instead of the positive peaks of the
    /// primary channel (SWITCH_POLARITY in xwax).
    bool negativePolarity{false};
    /// Bits 64 and above of the seed and the taps, for shift registers that
    /// don't fit into 64 bits
    std::uint64_t seedHigh{0};
    std::uint64_t tapsHigh{0};
    /// The bits are an offset that is added to the carrier instead of
    /// changing its amplitude (TRAKTOR_MK2 in xwax).
    bool offsetModulation{false};
    /// The timecode is played from a CD instead of a record
    bool cd{false};
};

// Copies of the timecode definitions of xwax in lib/xwax/timecoder.c

inline constexpr TimecodeDefinition kSerato2aTimecode{
        .name = "serato_2a",
        .resolution = 1000,
        .bits = 20,
        .seed = 0x59017,
        .taps = 0x361e4,
        .length = 712000,
};

inline constexpr TimecodeDefinition kSerato2bTimecode{
        .name = "serato_2b",
        .resolution = 1000,
        .bits = 20,
        .seed = 0x8f3c6,
        .taps = 0x4f0d8,
        .length = 922000,
};

inline constexpr TimecodeDefinition kSeratoCdTimecode{
        .name = "serato_cd",
        .resolution = 1000,
        .bits = 20,
        .seed = 0xd8b40,
        .taps = 0x34d54,
        .length = 950000,
};

inline constexpr TimecodeDefinition kTraktorMk1ATimecode{
        .name = "traktor_a",
        .resolution = 2000,
        .bits = 23,
        .seed = 0x134503,
        .taps = 0x041040,
        .length = 1500000,
        .leftIsPrimary = true,
        .reversedPhase = true,
        .negativePolarity = true,
};

inline constexpr TimecodeDefinition kTraktorMk1BTimecode{
        .name = "traktor_b",
        .resolution = 2000,
        .bits = 23,
        .seed = 0x32066c,
        .taps = 0x041040,
        .length = 2110000,
        .leftIsPrimary = true,
        .reversedPhase = true,
        .negativePolarity = true,
};

inline constexpr TimecodeDefinition kMixvibesV2Timecode{
        .name = "mixvibes_v2",
        .resolution = 1300,
        .bits = 20,
        .seed = 0x22c90,
        .taps = 0x00008,
        .length = 950000,
        .reversedPhase = true,
};

inline constexpr TimecodeDefinition kMixvibes7InchTimecode{
        .name = "mixvibes_7inch",
        .resolution = 1300,
        .bits = 20,
        .seed = 0x22c90,
        .taps = 0x00008,
        .length = 312000,
        .reversedPhase = true,
};

inline constexpr TimecodeDefinition kPioneerATimecode{
        .name = "pioneer_a",
        .resolution = 1000,
        .bits = 20,
        .seed = 0x78370,
        .taps = 0x7933a,
        .length = 635000,
        .negativePolarity = true,
};

inline constexpr TimecodeDefinition kPioneerBTimecode{
        .name = "pioneer_b",
        .resolution = 1000,
        .bits = 20,
        .seed = 0xf7012,
        .taps = 0x2ef1c,
        .length = 918500,
        .negativePolarity = true,
};

inline constexpr TimecodeDefinition kAlgoriddimATimecode{
        .name = "algoriddim_a",
        .resolution = 1000,
        .bits = 20,
        .seed = 0x1ba77,
        .taps = 0x1a0f1b,
        .length = 600000,
};

inline constexpr TimecodeDefinition kAlgoriddimBTimecode{
        .name = "algoriddim_b",
        .resolution = 1000,
        .bits = 20,
        .seed = 0xe4606,
        .taps = 0x1f1e7b,
        .length = 900000,
};

inline constexpr TimecodeDefinition kTraktorMk2ATimecode{
        .name = "traktor_mk2_a",
        .resolution = 2500,
        .bits = 110,
        .seed = 0x3fc00c60f8c1f00,
        .taps = 0x0000010800000001,
        .length = 1845000,
        .seedHigh = 0xc6007c63e,
        .tapsHigh = 0x400000000040,
        .offsetModulation = true,
};

inline constexpr TimecodeDefinition kTraktorMk2BTimecode{
        .name = "traktor_mk2_b",
        .resolution = 2500,
        .bits = 110,
        .seed = 0xe73ff00f9fe0c7c1,
        .taps = 0x0000010800000001,
        .length = 2590000,
        .seedHigh = 0x1ff9f00003,
        .tapsHigh = 0x400000000040,
        .offsetModulation = true,
};

inline constexpr TimecodeDefinition kTraktorMk2CdTimecode{
        .name = "traktor_mk2_cd",
        .resolution = 3000,
        .bits = 110,
        .seed = 0xe0e0fff1fc1cf8c1,
        .taps = 0x1000010800000001,
        .length = 4500000,
        .seedHigh = 0x7ce73,
        .tapsHigh = 0x400000000000,
        .offsetModulation = true,
        .cd = true,
};
