#pragma once

#include <cstddef>
#include <cstdint>

namespace mixxx {

namespace audio {

/// 32-bit single precision floating-point sample data
/// normalized within the range [-1.0, 1.0] with a peak
/// amplitude of 1.0.
///
/// This must remain a plain float to allow compiler
/// auto-vectorization of operations on sample buffers.
using FloatSample = float;
static_assert(sizeof(FloatSample) == 4); // 32 bits == 4 bytes

/// 16-bit integer sample data within the asymmetric
/// range [INT16_MIN, INT16_MAX].
using Int16Sample = std::int16_t;

/// Gain factor for weighted calculations of FloatSample data.
///
/// Usually in the range [0.0, 1.0], but may exceed 1.0 for
/// amplification, e.g. pregain. Same data type as FloatSample
/// to avoid type conversions in calculations.
using Gain = FloatSample;

/// Signed integer types for indices into and sizes of sample
/// buffers. Their size (32-/64-bit) depends on the CPU architecture.
/// They are fast and allow compiler auto-vectorization.
///
/// A sample is a single value of one channel. A frame contains
/// one sample per channel, i.e. a stereo frame contains 2 samples.
using SampleIndex = std::ptrdiff_t;
using SampleCount = std::ptrdiff_t;
using FrameIndex = std::ptrdiff_t;
using FrameCount = std::ptrdiff_t;

} // namespace audio

} // namespace mixxx
