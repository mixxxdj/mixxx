#pragma once

#include <algorithm>
#include <climits>
#include <cstddef>

#include "audio/sampletypes.h"

// Legacy type names, kept only for compatibility with code that has
// not been migrated yet. Use the types from audio/sampletypes.h instead:
//  - SINT         -> mixxx::audio::{Sample,Frame}{Index,Count}
//  - SAMPLE       -> mixxx::audio::Int16Sample
//  - CSAMPLE      -> mixxx::audio::FloatSample
//  - CSAMPLE_GAIN -> mixxx::audio::Gain
using SINT = std::ptrdiff_t;
using SAMPLE = mixxx::audio::Int16Sample;
using CSAMPLE = mixxx::audio::FloatSample;
using CSAMPLE_GAIN = mixxx::audio::Gain;

constexpr mixxx::audio::Int16Sample SAMPLE_ZERO = 0;
constexpr mixxx::audio::Int16Sample SAMPLE_MINIMUM = SHRT_MIN;
constexpr mixxx::audio::Int16Sample SAMPLE_MAXIMUM = SHRT_MAX;

// No min/max constants for FloatSample to emphasize the
// symmetric value range of FloatSample data!
constexpr mixxx::audio::FloatSample CSAMPLE_ZERO = 0.0f;
constexpr mixxx::audio::FloatSample CSAMPLE_ONE = 1.0f;
constexpr mixxx::audio::FloatSample CSAMPLE_PEAK = CSAMPLE_ONE;

// Limits the range of a FloatSample value to [-CSAMPLE_PEAK, CSAMPLE_PEAK].
constexpr mixxx::audio::FloatSample CSAMPLE_clamp(mixxx::audio::FloatSample in) {
    static_assert(-CSAMPLE_PEAK <= CSAMPLE_PEAK);
    return std::clamp(in, -CSAMPLE_PEAK, CSAMPLE_PEAK);
}

constexpr mixxx::audio::Gain CSAMPLE_GAIN_ZERO = CSAMPLE_ZERO;
constexpr mixxx::audio::Gain CSAMPLE_GAIN_ONE = CSAMPLE_ONE;
constexpr mixxx::audio::Gain CSAMPLE_GAIN_MIN = CSAMPLE_GAIN_ZERO;
constexpr mixxx::audio::Gain CSAMPLE_GAIN_MAX = CSAMPLE_GAIN_ONE;

// Limits the range of a Gain value to [CSAMPLE_GAIN_MIN, CSAMPLE_GAIN_MAX].
constexpr mixxx::audio::Gain CSAMPLE_GAIN_clamp(mixxx::audio::Gain in) {
    static_assert(CSAMPLE_GAIN_MIN <= CSAMPLE_GAIN_MAX);
    return std::clamp(in, CSAMPLE_GAIN_MIN, CSAMPLE_GAIN_MAX);
}
