#include "analyzer/plugins/analyzerqueenmarybeats.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

#include "analyzer/constants.h"

namespace {

constexpr int kSignalSeconds = 30;
constexpr double kTempoBpm = 128.0;

/// A stereo signal with a kick drum on every beat, a hi-hat on every off-beat
/// and some background noise.
std::vector<CSAMPLE> drumPattern(int sampleRate) {
    const SINT frameCount = static_cast<SINT>(kSignalSeconds) * sampleRate;
    const double framesPerBeat = sampleRate * 60.0 / kTempoBpm;
    std::mt19937 generator(42);
    std::uniform_real_distribution<double> noise(-1.0, 1.0);
    std::vector<CSAMPLE> samples(
            static_cast<std::size_t>(frameCount) * mixxx::kAnalysisChannels);

    for (SINT frame = 0; frame < frameCount; ++frame) {
        const double secondsSinceBeat = std::fmod(frame, framesPerBeat) / sampleRate;
        const double secondsSinceOffBeat =
                std::fmod(frame + framesPerBeat / 2, framesPerBeat) / sampleRate;
        const double kick = 0.8 * std::exp(-secondsSinceBeat / 0.08) *
                std::sin(2 * std::numbers::pi * 60.0 * secondsSinceBeat);
        const double hiHat = 0.2 * std::exp(-secondsSinceOffBeat / 0.01) *
                noise(generator);
        const double value = kick + hiHat + 0.02 * noise(generator);

        for (int channel = 0; channel < mixxx::kAnalysisChannels; ++channel) {
            samples[static_cast<std::size_t>(frame) * mixxx::kAnalysisChannels +
                    channel] = static_cast<CSAMPLE>(value);
        }
    }

    return samples;
}

/// Analyzes the signal in chunks, like the analyzer thread.
std::vector<double> analyze(const std::vector<CSAMPLE>& samples, int sampleRate) {
    mixxx::AnalyzerQueenMaryBeats analyzer;
    EXPECT_TRUE(analyzer.initialize(mixxx::audio::SampleRate(sampleRate)));
    constexpr std::size_t kChunkSamples =
            mixxx::kAnalysisFramesPerChunk * mixxx::kAnalysisChannels;

    for (std::size_t offset = 0; offset < samples.size(); offset += kChunkSamples) {
        const std::size_t count = std::min(kChunkSamples, samples.size() - offset);
        analyzer.processSamples(&samples[offset], static_cast<SINT>(count));
    }

    analyzer.finalize();

    const QVector<mixxx::audio::FramePos> framePositions = analyzer.getBeats();
    std::vector<double> beats;
    for (const auto& beat : framePositions) {
        beats.push_back(beat.value());
    }

    return beats;
}

struct Expected {
    int sampleRate;
    std::vector<double> beats;
};

class AnalyzerQueenMaryBeatsTest : public testing::TestWithParam<Expected> {
};

/// The frame positions of the beats in drumPattern().
// clang-format off
const std::vector<double> kBeats44100 = {
        9984, 30976, 51456, 71936, 92928, 113408, 133888, 154880,
        175360, 196352, 216832, 237312, 258304, 278784, 299264, 320256,
        340736, 361216, 382208, 402688, 423680, 444160, 464640, 485632,
        506112, 527104, 547584, 568064, 589056, 609536, 630528, 651008,
        671488, 692480, 712960, 733440, 754432, 774912, 795392, 816384,
        836864, 857856, 878336, 898816, 919808, 940288, 960768, 981760,
        1002240, 1023232, 1043712, 1064192, 1085184, 1105664, 1126144, 1147136,
        1167616, 1188608, 1209088, 1229568, 1250560, 1271040, 1292032, 1312512,
};

const std::vector<double> kBeats48000 = {
        10861, 33698, 55978, 78258, 101095, 123375, 146212, 168492,
        190772, 213609, 235889, 258726, 281006, 303286, 326123, 348403,
        371240, 393520, 415800, 438637, 460917, 483754, 506034, 528314,
        551151, 573431, 596268, 618548, 640828, 663665, 685945, 708782,
        731062, 753342, 776179, 798459, 820739, 843576, 865856, 888693,
        910973, 933253, 956090, 978370, 1001207, 1023487, 1045767, 1068604,
        1090884, 1113721, 1136001, 1158281, 1181118, 1203398, 1226235, 1248515,
        1270795, 1293632, 1315912, 1338749, 1361029, 1383309, 1406146, 1428426,
};

const std::vector<double> kBeats96000 = {
        21723, 67397, 111957, 156517, 202191, 246751, 292425, 336985,
        381545, 427219, 471779, 517453, 562013, 606573, 652247, 696807,
        742481, 787041, 831601, 877275, 921835, 967509, 1012069, 1056629,
        1102303, 1146863, 1191423, 1237097, 1281657, 1327331, 1371891, 1417565,
        1462125, 1506685, 1552359, 1596919, 1641479, 1687153, 1731713, 1777387,
        1821947, 1866507, 1912181, 1956741, 2002415, 2046975, 2091535, 2137209,
        2181769, 2227443, 2272003, 2316563, 2362237, 2406797, 2452471, 2497031,
        2541591, 2587265, 2631825, 2677499, 2722059, 2766619, 2812293, 2856853,
};
// clang-format on

TEST_P(AnalyzerQueenMaryBeatsTest, DrumPattern) {
    const Expected& expected = GetParam();
    const std::vector<double> beats =
            analyze(drumPattern(expected.sampleRate), expected.sampleRate);

    EXPECT_EQ(beats, expected.beats);
}

INSTANTIATE_TEST_SUITE_P(SampleRates,
        AnalyzerQueenMaryBeatsTest,
        testing::Values(Expected{44100, kBeats44100},
                Expected{48000, kBeats48000},
                Expected{96000, kBeats96000}));

} // namespace
