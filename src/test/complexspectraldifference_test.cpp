#include <dsp/onsets/DetectionFunction.h>
#include <maths/MathUtilities.h>

// qm-dsp's headers come first, as in analyzerqueenmarybeats.cpp.
#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

#include "analyzer/plugins/complexspectraldifference.h"

namespace {

constexpr int kFrames = 120;

/// The window and step sizes that AnalyzerQueenMaryBeats uses at a sample rate.
int windowSize(int sampleRate) {
    return MathUtilities::nextPowerOfTwo(sampleRate / 50);
}

int stepSize(int sampleRate) {
    return static_cast<int>(sampleRate * 0.01161f);
}

/// qm-dsp's DetectionFunction with DF_COMPLEXSD without adaptive whitening, as
/// computed by ComplexSpectralDifference.
DFConfig referenceConfig(int sampleRate) {
    DFConfig config;
    config.DFType = DF_COMPLEXSD;
    config.stepSize = stepSize(sampleRate);
    config.frameLength = windowSize(sampleRate);
    config.dbRise = 3;
    config.adaptiveWhitening = false;
    config.whiteningRelaxCoeff = -1;
    config.whiteningFloor = -1;

    return config;
}

/// Decaying tones, noise bursts and a stretch of digital silence.
std::vector<double> testSignal(int sampleRate) {
    std::mt19937 generator(1);
    std::normal_distribution<double> noise(0, 0.05);
    std::vector<double> signal(kFrames * stepSize(sampleRate) + windowSize(sampleRate));

    for (std::size_t i = 0; i < signal.size(); ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        signal[i] = 0.3 * std::sin(2 * std::numbers::pi * 110 * t) *
                        std::exp(-8 * std::fmod(t, 0.1)) +
                0.2 * std::sin(2 * std::numbers::pi * 1234.5 * t) +
                noise(generator) * std::exp(-30 * std::fmod(t, 0.05));
    }

    std::fill(signal.begin() + signal.size() / 3,
            signal.begin() + signal.size() / 3 + 10 * stepSize(sampleRate),
            0.0);

    return signal;
}

class ComplexSpectralDifferenceTest : public testing::TestWithParam<int> {
};

TEST_P(ComplexSpectralDifferenceTest, MatchesQmDsp) {
    const int sampleRate = GetParam();
    const std::vector<double> signal = testSignal(sampleRate);
    mixxx::ComplexSpectralDifference detectionFunction(windowSize(sampleRate));
    DetectionFunction reference(referenceConfig(sampleRate));
    double sum = 0;
    double differenceSum = 0;

    for (int frame = 0; frame < kFrames; ++frame) {
        const double* pWindow = signal.data() + frame * stepSize(sampleRate);
        const double expected = reference.processTimeDomain(pWindow);
        const double actual = detectionFunction.process(pWindow);

        // Single precision FFT
        EXPECT_NEAR(actual, expected, 1e-3 * expected + 1e-6) << "frame " << frame;
        sum += expected;
        differenceSum += std::abs(actual - expected);
    }

    EXPECT_GT(sum, 0);
    EXPECT_LT(differenceSum, 1e-5 * sum);
}

TEST_P(ComplexSpectralDifferenceTest, SilenceIsZero) {
    const int sampleRate = GetParam();
    const std::vector<double> silence(windowSize(sampleRate), 0.0);
    mixxx::ComplexSpectralDifference detectionFunction(windowSize(sampleRate));

    for (int frame = 0; frame < 3; ++frame) {
        EXPECT_EQ(detectionFunction.process(silence.data()), 0.0);
    }
}

INSTANTIATE_TEST_SUITE_P(SampleRates,
        ComplexSpectralDifferenceTest,
        testing::Values(44100, 48000, 96000));

} // namespace
