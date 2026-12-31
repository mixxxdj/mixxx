#include "effects/backends/builtin/echoeffect.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "effects/backends/effectmanifest.h"
#include "engine/effects/engineeffectparameter.h"
#include "util/fpclassify.h"

namespace {

class EchoEffectTest : public testing::Test {
  protected:
    static constexpr int kRate = 48000;
    static constexpr int kFrames = 256;
    const mixxx::EngineParameters engine{mixxx::audio::SampleRate(kRate), kFrames};
    EchoGroupState state{engine};
    EchoEffect effect;
    GroupFeatureState features;
    QMap<QString, EngineEffectParameterPointer> parameters;
    std::array<CSAMPLE, 2 * kFrames> input{};
    std::array<CSAMPLE, 2 * kFrames> output{};

    void SetUp() override {
        const auto manifest = EchoEffect::getManifest();
        for (const auto& parameter : manifest->parameters()) {
            parameters.insert(parameter->id(), EngineEffectParameterPointer::create(parameter));
        }
        effect.loadEngineEffectParameters(parameters);
    }

    void process(double time, EffectEnableState enable = EffectEnableState::Enabled) {
        parameters["delay_time"]->setValue(time);
        effect.processChannel(&state, input.data(), output.data(), engine, enable, features);
    }
};

TEST_F(EchoEffectTest, LegacyStartupAndTimeChangeTruncateAndCrossfade) {
    EXPECT_EQ(0, parameters["glide"]->value());
    const int end = state.delay_buf.size();
    for (int i = 0; i < 2 * kFrames; ++i) {
        state.delay_buf[i] = 0.25f;
        state.delay_buf[end - 12000 + i] = 0.75f;
        state.delay_buf[end - 12000 + 2 * kFrames + i] = -0.5f;
        state.delay_buf[end - 24000 + 2 * kFrames + i] = 0.5f;
    }
    process(6000.9 / kRate);
    EXPECT_EQ(12000, state.prev_delay_samples);
    for (int i = 0; i < kFrames; ++i) {
        EXPECT_EQ(0.25f + 0.5f * i / kFrames, output[2 * i]);
    }
    process(0.25);
    for (int i = 0; i < kFrames; ++i) {
        EXPECT_EQ(-0.5f + static_cast<float>(i) / kFrames, output[2 * i + 1]);
    }
}

TEST_F(EchoEffectTest, LegacyBeatDelayPlacesImpulseAtExactFrameBoundaries) {
    struct Case {
        int rate;
        int block;
        int bpm;
        double time;
        bool quantizedTriplets;
        int expectedFrame;
    };
    const std::array<Case, 4> cases{{
            {48000, 512, 71, 0.639, false, 25920},
            {48000, 512, 80, 1.25, true, 15000},
            {96000, 1024, 80, 1.25, true, 30000},
            {96000, 1024, 80, 1.219, true, 30000},
    }};
    parameters["send_amount"]->setValue(1);
    parameters["feedback_amount"]->setValue(0);
    parameters["pingpong_amount"]->setValue(0);
    for (const auto& test : cases) {
        SCOPED_TRACE(testing::Message() << test.rate << " Hz, " << test.bpm
                                        << " BPM, Time " << test.time);
        features.beat_length = GroupFeatureBeatLength{60.0 / test.bpm, 1};
        parameters["delay_time"]->setValue(test.time);
        parameters["quantize"]->setValue(test.quantizedTriplets);
        parameters["triplet"]->setValue(test.quantizedTriplets);
        const mixxx::EngineParameters config{mixxx::audio::SampleRate(test.rate), test.block};
        EchoGroupState local(config);
        std::vector<CSAMPLE> samples(2 * test.block);
        const auto processBlock = [&](EffectEnableState enable) {
            effect.processChannel(&local, samples.data(), samples.data(), config, enable, features);
        };
        processBlock(EffectEnableState::Enabling);
        EXPECT_EQ(2 * test.expectedFrame, local.prev_delay_samples);
        samples[0] = 0.25f;
        int firstFrame = -1;
        for (int start = 0; start <= test.expectedFrame && firstFrame < 0; start += test.block) {
            processBlock(EffectEnableState::Enabled);
            for (int i = 0; i < test.block; ++i) {
                if (samples[2 * i] != 0) {
                    firstFrame = start + i;
                    break;
                }
            }
            std::fill(samples.begin(), samples.end(), 0);
        }
        EXPECT_EQ(test.expectedFrame, firstFrame);
    }
}

TEST_F(EchoEffectTest, LegacyBeatDelayTruncatesAdjacentTimeValues) {
    features.beat_length = GroupFeatureBeatLength{60.0 / 71.0, 1};
    parameters["quantize"]->setValue(0);
    process(std::nextafter(0.639, 0.0));
    EXPECT_EQ(2 * 25919, state.prev_delay_samples);
    process(0.639);
    EXPECT_EQ(2 * 25920, state.prev_delay_samples);
    process(std::nextafter(0.639, 1.0));
    EXPECT_EQ(2 * 25920, state.prev_delay_samples);
    process(0.639025);
    EXPECT_EQ(2 * 25921, state.prev_delay_samples);
}

TEST_F(EchoEffectTest, FractionalStartupWrapsStereoAndFeedsBack) {
    parameters["glide"]->setValue(0.1);
    parameters["feedback_amount"]->setValue(1);
    state.prev_feedback = 1;
    state.write_position = 12000;
    const int size = state.delay_buf.size();
    for (int i = -1; i < kFrames; ++i) {
        const int index = (size + 2 * i) % size;
        state.delay_buf[index] = i / 512.0f;
        state.delay_buf[index + 1] = 0.25f - i / 256.0f;
    }
    process(6000.25 / kRate);
    EXPECT_DOUBLE_EQ(6000.25, state.glide_frames);
    for (int i = 0; i < kFrames; ++i) {
        ASSERT_EQ((i - 0.25f) / 512, output[2 * i]);
        ASSERT_EQ(0.25f - (i - 0.25f) / 256, output[2 * i + 1]);
        ASSERT_EQ(output[2 * i], state.delay_buf[12000 + 2 * i]);
        ASSERT_EQ(output[2 * i + 1], state.delay_buf[12000 + 2 * i + 1]);
    }
}

TEST_F(EchoEffectTest, FractionalImpulseRecirculatesInTheSameChannel) {
    parameters["glide"]->setValue(0.1);
    parameters["feedback_amount"]->setValue(0.5);
    parameters["send_amount"]->setValue(1);
    state.prev_send = 1;
    input[0] = 1;
    for (int block = 0; block < 48; ++block) {
        process(6000.5 / kRate);
        input[0] = 0;
        for (int i = 0; i < kFrames; ++i) {
            const int frame = block * kFrames + i;
            CSAMPLE expected = 0;
            if (frame == 6000 || frame == 6001) {
                expected = 0.5f;
            } else if (frame == 12000 || frame == 12002) {
                expected = 0.125f;
            } else if (frame == 12001) {
                expected = 0.25f;
            }
            ASSERT_EQ(expected, output[2 * i]);
            ASSERT_EQ(0, output[2 * i + 1]);
        }
    }
}

TEST_F(EchoEffectTest, MaximumDelayReadsBeforeWritingAcrossWrap) {
    parameters["glide"]->setValue(0.1);
    const int size = state.delay_buf.size();
    for (double offset : {0.0, 0.25}) {
        state.clear();
        features.beat_length = GroupFeatureBeatLength{(3.0 - offset / kRate) / 2, 1};
        state.write_position = size - 2;
        for (int i = 0; i <= kFrames; ++i) {
            const int index = (size - 2 + 2 * i) % size;
            state.delay_buf[index] = i / 512.0f;
            state.delay_buf[index + 1] = -i / 256.0f;
        }
        process(2);
        for (int i = 0; i < kFrames; ++i) {
            ASSERT_FLOAT_EQ((i + offset) / 512, output[2 * i]);
            ASSERT_FLOAT_EQ(-(i + offset) / 256, output[2 * i + 1]);
        }
        EXPECT_EQ(2 * (kFrames - 1), state.write_position);
    }
}

TEST_F(EchoEffectTest, TimeSweepBendsPitchWithoutReversing) {
    parameters["glide"]->setValue(0.01);
    for (int direction : {-1, 1}) {
        state.clear();
        process(0.5);
        for (int i = 0; i < state.delay_buf.size() / 2; ++i) {
            state.delay_buf[2 * i] = std::sin(2 * std::numbers::pi * i / 16);
            state.delay_buf[2 * i + 1] = static_cast<float>(i) / state.delay_buf.size();
        }
        const mixxx::EngineParameters firstFrame{mixxx::audio::SampleRate(kRate), 1};
        parameters["delay_time"]->setValue(0.5 + direction * 0.25);
        effect.processChannel(&state,
                input.data(),
                output.data(),
                firstFrame,
                EffectEnableState::Enabled,
                features);
        EXPECT_LT(std::abs(state.glide_frames - 0.5 * kRate), 0.002);
        double before = 0;
        for (int block = 0; block < 10; ++block) {
            before = state.glide_frames;
            process(0.5 + direction * 0.25);
        }
        int crossings = 0;
        for (int i = 1; i < kFrames; ++i) {
            crossings += output[2 * i - 2] <= 0 && output[2 * i] > 0;
            ASSERT_GT(output[2 * i + 1], output[2 * i - 1]);
        }
        const double step = (state.glide_frames - before) / kFrames;
        EXPECT_GT(direction * step, 0.5);
        EXPECT_NEAR(16 * (1 - step), crossings, 1);
    }
}

TEST_F(EchoEffectTest, FasterTimeSweepsProduceStrongerBendsInBothDirections) {
    features.beat_length = GroupFeatureBeatLength{0.5, 1};
    parameters["glide"]->setValue(0.05);
    for (int direction : {-1, 1}) {
        const double start = direction > 0 ? 0.5 : 1.5;
        const double end = start + direction;
        for (int updateBlocks : {1, 3, 9}) {
            const auto sweep = [&](int blocks) {
                SCOPED_TRACE(blocks);
                state.clear();
                process(start);
                double peak = 0;
                const double scale = parameters["triplet"]->toBool() ? 1.0 / 3 : 1.0;
                const double target = end * scale * 0.5 * kRate;
                int settled = 0;
                for (int block = 1; block <= blocks + 300; ++block) {
                    const double before = state.glide_frames;
                    const int elapsed = std::min(blocks, block / updateBlocks * updateBlocks);
                    process(start + direction * static_cast<double>(elapsed) / blocks);
                    const double step = direction * (state.glide_frames - before) / kFrames;
                    EXPECT_GE(step, 0);
                    EXPECT_LE(step, 0.75);
                    peak = std::max(peak, step);
                    if (settled == 0 &&
                            std::abs(target - state.glide_frames) < 0.005 * scale * kRate) {
                        settled = block;
                    }
                }
                EXPECT_NEAR(target, state.glide_frames, 0.01);
                EXPECT_GT(settled, 0);
                return std::pair{peak, settled};
            };
            for (bool quantize : {false, true}) {
                SCOPED_TRACE(testing::Message() << direction << " direction, "
                                                << updateBlocks << " blocks, quantize "
                                                << quantize);
                parameters["quantize"]->setValue(quantize);
                parameters["triplet"]->setValue(0);
                const auto [slow, slowBlocks] = sweep(540);
                const auto [medium, mediumBlocks] = sweep(90);
                const auto [fast, fastBlocks] = sweep(18);
                EXPECT_GT(medium, slow + 0.05);
                EXPECT_GT(fast, medium + 0.025);
                EXPECT_LT(fastBlocks, mediumBlocks);
                EXPECT_LT(mediumBlocks, slowBlocks);
            }
            parameters["triplet"]->setValue(1);
            parameters["quantize"]->setValue(1);
            const double slowTriplet = sweep(540).first;
            EXPECT_GT(sweep(18).first, slowTriplet + 0.08);
        }
    }
}

TEST_F(EchoEffectTest, ShortGlideDelayUsesSecondsOutsideTheBeatGrid) {
    parameters["glide"]->setValue(0.1);
    parameters["triplet"]->setValue(1);
    for (double time : {0.0, 0.007, 0.008, 0.009, 0.125}) {
        features.beat_length.reset();
        parameters["quantize"]->setValue(1);
        process(time, EffectEnableState::Enabling);
        EXPECT_DOUBLE_EQ(std::max(0.008, time) * kRate, state.glide_frames);
        features.beat_length = GroupFeatureBeatLength{0.5, 1};
        parameters["quantize"]->setValue(0);
        process(2 * time, EffectEnableState::Enabling);
        EXPECT_DOUBLE_EQ(std::max(0.008, time) * kRate, state.glide_frames);
    }
    parameters["quantize"]->setValue(1);
    features.beat_length = GroupFeatureBeatLength{0.18, 1};
    process(0, EffectEnableState::Enabling);
    EXPECT_NEAR(0.0075 * kRate, state.glide_frames, 1e-9);
}

TEST_F(EchoEffectTest, ShortStereoImpulseFeedsBackAcrossCallbackBoundaries) {
    parameters["glide"]->setValue(0.05);
    parameters["delay_time"]->setValue(0);
    parameters["send_amount"]->setValue(1);
    parameters["feedback_amount"]->setValue(0.5);
    for (int rate : {44100, 48000, 96000}) {
        const double frames = rate * 0.008;
        const int whole = static_cast<int>(frames);
        const double fraction = frames - whole;
        const double first = 1 - fraction;
        std::vector<double> expected(2 * whole + 3);
        expected[whole] = first;
        expected[whole + 1] = fraction;
        expected[2 * whole] = 0.5 * first * first;
        expected[2 * whole + 1] = first * fraction;
        expected[2 * whole + 2] = 0.5 * fraction * fraction;
        for (int block : {64, 1024}) {
            SCOPED_TRACE(testing::Message() << rate << " Hz, " << block << " frames");
            const mixxx::EngineParameters config{mixxx::audio::SampleRate(rate), block};
            EchoGroupState local(config);
            local.prev_send = 1;
            local.prev_feedback = 0.5;
            std::vector<CSAMPLE> samples(2 * block);
            samples[0] = 1;
            samples[1] = -0.5f;
            for (int start = 0; start < 2 * whole + 3; start += block) {
                effect.processChannel(&local,
                        samples.data(),
                        samples.data(),
                        config,
                        EffectEnableState::Enabled,
                        features);
                for (int i = 0; i < block && start + i < 2 * whole + 3; ++i) {
                    const int frame = start + i;
                    ASSERT_NEAR(expected[frame], samples[2 * i], 1e-6);
                    ASSERT_NEAR(-0.5 * expected[frame], samples[2 * i + 1], 1e-6);
                }
                std::fill(samples.begin(), samples.end(), 0);
            }
        }
    }
}

TEST_F(EchoEffectTest, ShortDelayFadeReversalsKeepTheLegacyTapAtItsOwnMinimum) {
    parameters["feedback_amount"]->setValue(1);
    parameters["glide"]->setValue(0.01);
    process(0);
    std::fill_n(state.delay_buf.data(), state.delay_buf.size(), 0.5f);
    const int tap = state.delay_buf.size() + state.write_position - 2 * 6000;
    std::fill_n(state.delay_buf.data() + tap, 2 * 12 * kFrames, -0.5f);
    float previous = 0.5f;
    for (int block = 0; block < 12; ++block) {
        parameters["glide"]->setValue(block < 10 && block % 2 ? 0.01 : 0);
        process(0);
        for (int i = 0; i < kFrames; ++i) {
            ASSERT_LT(std::abs(output[2 * i] - previous), 0.005f);
            ASSERT_EQ(output[2 * i], output[2 * i + 1]);
            previous = output[2 * i];
        }
    }
    EXPECT_EQ(-0.5f, previous);
    EXPECT_EQ(0, state.glide_frames);
    EXPECT_EQ(12000, state.prev_delay_samples);
}

TEST_F(EchoEffectTest, LegacyMinimumIsUnchangedWithGlideOffFromStartup) {
    process(0);
    EXPECT_EQ(12000, state.prev_delay_samples);
    features.beat_length = GroupFeatureBeatLength{0.5, 1};
    parameters["quantize"]->setValue(0);
    process(0);
    EXPECT_EQ(6000, state.prev_delay_samples);
    parameters["quantize"]->setValue(1);
    parameters["triplet"]->setValue(1);
    process(0);
    EXPECT_EQ(2000, state.prev_delay_samples);
    EXPECT_EQ(0, state.glide_mix);
}

TEST_F(EchoEffectTest, SwitchingModesKeepsFractionalTapForCrossfade) {
    process(0.125);
    parameters["glide"]->setValue(0.01);
    process(0.25);
    EXPECT_NEAR(6000 + 0.5 * kFrames, state.glide_command_frames, 2);
    EXPECT_GT(state.glide_frames, 6000);
    EXPECT_LT(state.glide_frames, state.glide_command_frames);
    process(0.25, EffectEnableState::Disabling);
    parameters["glide"]->setValue(0.1);
    process(6000.5 / kRate, EffectEnableState::Enabling);
    EXPECT_DOUBLE_EQ(6000.5, state.glide_frames);
    const int size = state.delay_buf.size();
    const int tap = (state.write_position + size - 12000) % size;
    constexpr int fadeFrames = 480;
    for (int i = -1; i < 2 * kFrames; ++i) {
        const int index = (tap + 2 * i + size) % size;
        state.delay_buf[index] = i / 512.0f;
        state.delay_buf[index + 1] = -i / 256.0f;
    }
    parameters["glide"]->setValue(0);
    for (int block = 0; block < 2; ++block) {
        process(6000.5 / kRate);
        for (int i = 0; i < kFrames; ++i) {
            const int frame = block * kFrames + i;
            const float mix = std::max(0.0f, 1.0f - static_cast<float>(frame) / fadeFrames);
            const float position = frame - 0.5f * mix * mix * (3 - 2 * mix);
            ASSERT_FLOAT_EQ(position / 512, output[2 * i]);
            ASSERT_FLOAT_EQ(-position / 256, output[2 * i + 1]);
        }
    }
    EXPECT_EQ(12000, state.prev_delay_samples);
    EXPECT_EQ(0, state.glide_frames);
}

TEST_F(EchoEffectTest, TempoQuantizationTripletsAndTempoChange) {
    features.beat_length = GroupFeatureBeatLength{0.5, 1};
    parameters["glide"]->setValue(0.1);
    parameters["triplet"]->setValue(1);
    process(0.71);
    EXPECT_DOUBLE_EQ(6000, state.glide_frames);
    features.beat_length->seconds = 0.6;
    process(0.71);
    EXPECT_NEAR(7200 - 1200 * std::exp(-kFrames / 4800.0), state.glide_command_frames, 1e-8);
    EXPECT_GT(state.glide_frames, 6000);
    EXPECT_LT(state.glide_frames, state.glide_command_frames);
    state.clear();
    parameters["quantize"]->setValue(0);
    process(0.71);
    EXPECT_DOUBLE_EQ(0.71 * 0.6 * kRate, state.glide_frames);
    process(0, EffectEnableState::Enabling);
    EXPECT_DOUBLE_EQ(0.008 * kRate, state.glide_frames);
    EXPECT_EQ(kFrames, state.ping_pong);
}

TEST_F(EchoEffectTest, PingPongKeepsCyclePositionDuringSweepAndModeChange) {
    parameters["pingpong_amount"]->setValue(1);
    process(0.25);
    state.ping_pong = 23999;
    std::fill_n(state.delay_buf.data(), state.delay_buf.size(), 0.5f);
    parameters["glide"]->setValue(0.01);
    process(0.125);
    EXPECT_EQ(0.5f, output[1]);
    EXPECT_EQ(0.5f, output[2]);
    EXPECT_NEAR(state.ping_pong, kFrames - 1, 2);
    parameters["glide"]->setValue(0);
    process(0.125);
    EXPECT_GT(state.glide_frames, 0);
    const double phase = state.ping_pong / (2 * state.glide_frames);
    process(0.125);
    EXPECT_EQ(0, state.glide_frames);
    EXPECT_NEAR(state.ping_pong / 12000.0, phase, 0.025);
}

TEST_F(EchoEffectTest, RoundedPingPongCycleWrapsBeforeFirstLegacyFrame) {
    parameters["pingpong_amount"]->setValue(1);
    state.glide_frames = 11967.37;
    state.glide_command_frames = state.glide_frames;
    state.glide_mix = 0.001;
    state.ping_pong = std::nextafter(2 * state.glide_frames, 0.0) - 1;
    state.prev_delay_samples = 12000;
    std::fill_n(state.delay_buf.data(), state.delay_buf.size(), 0.5f);
    process(0.125);
    EXPECT_EQ(kFrames - 1, state.ping_pong);
    for (int i = 1; i < kFrames; ++i) {
        ASSERT_EQ(0.5f, output[2 * i]);
        ASSERT_EQ(0, output[2 * i + 1]);
    }
}

TEST_F(EchoEffectTest, DisablingDuringModeChangeClearsGlideHistory) {
    for (bool startInGlide : {true, false}) {
        state.clear();
        parameters["glide"]->setValue(startInGlide ? 0.1 : 0);
        process(0.25);
        ASSERT_GT(state.ping_pong, 0);
        parameters["glide"]->setValue(startInGlide ? 0 : 0.1);
        process(0.25, EffectEnableState::Disabling);
        EXPECT_EQ(0, state.glide_frames);
        EXPECT_EQ(0, state.ping_pong);
        EXPECT_EQ(0, state.prev_delay_samples);
        process(0.5, EffectEnableState::Enabling);
        EXPECT_EQ(kFrames, state.ping_pong);
        EXPECT_EQ(startInGlide ? 0 : 24000, state.glide_frames);
    }
}

TEST_F(EchoEffectTest, LegacyDisableRetainsTimingAndRampsBothChannels) {
    parameters["pingpong_amount"]->setValue(0.5);
    parameters["send_amount"]->setValue(0.5);
    parameters["feedback_amount"]->setValue(0.5);
    for (int i = 0; i < state.delay_buf.size(); i += 2) {
        state.delay_buf[i] = 0.5f;
        state.delay_buf[i + 1] = 0.25f;
    }
    input.fill(0.25f);
    process(0.125, EffectEnableState::Enabling);
    for (int i = 0; i < kFrames; ++i) {
        const float gain = 0.5f * i / kFrames;
        ASSERT_FLOAT_EQ(0.625f / 1.5f, output[2 * i]);
        ASSERT_EQ(0.125f, output[2 * i + 1]);
        ASSERT_EQ(0.75f * gain, state.delay_buf[2 * i]);
        ASSERT_EQ(0.5f * gain, state.delay_buf[2 * i + 1]);
    }
    state.ping_pong = 6000 - kFrames / 2;
    process(0.125, EffectEnableState::Disabling);
    for (int i = 0; i < kFrames; ++i) {
        const float gain = 1.0f - (i + 1.0f) / kFrames;
        const bool left = i < kFrames / 2;
        ASSERT_FLOAT_EQ((left ? 0.625f / 1.5f : 0.25f) * gain, output[2 * i]);
        ASSERT_FLOAT_EQ((left ? 0.125f : 0.5f / 1.5f) * gain, output[2 * i + 1]);
    }
    EXPECT_EQ(6000 + kFrames / 2, state.ping_pong);
    EXPECT_EQ(12000, state.prev_delay_samples);
    EXPECT_EQ(0, state.prev_send);
    EXPECT_EQ(0.5, state.prev_feedback);
    process(0.25, EffectEnableState::Enabling);
    EXPECT_EQ(6000 + 3 * kFrames / 2, state.ping_pong);
    EXPECT_EQ(24000, state.prev_delay_samples);
    for (int i = 0; i < 2 * kFrames; ++i) {
        ASSERT_EQ(0, output[i]);
        ASSERT_EQ(0.125f * (i / 2) / kFrames, state.delay_buf[4 * kFrames + i]);
    }
}

TEST_F(EchoEffectTest, GlideConvergesAcrossSampleRatesAndBlockSizes) {
    constexpr double tau = 0.05;
    constexpr int maxBlock = 2048;
    parameters["glide"]->setValue(tau);
    parameters["send_amount"]->setValue(1);
    parameters["feedback_amount"]->setValue(0.5);
    parameters["pingpong_amount"]->setValue(0.25);
    for (int rate : {44100, 48000, 96000}) {
        const int frames = (3 * rate / maxBlock) * maxBlock;
        std::vector<CSAMPLE> signal(2 * frames);
        for (int i = 0; i < frames; ++i) {
            signal[2 * i] = (i % 31) / 64.0f;
            signal[2 * i + 1] = -(i % 47) / 128.0f;
        }
        for (double target : {0.27, 0.5, 0.125}) {
            std::vector<CSAMPLE> reference;
            for (int block : {64, 256, 1024, maxBlock}) {
                SCOPED_TRACE(testing::Message() << rate << " Hz, " << block
                                                << " frames, " << target << " s");
                const mixxx::EngineParameters config{mixxx::audio::SampleRate(rate), block};
                EchoGroupState local(config);
                std::vector<CSAMPLE> wet(2 * frames);
                parameters["delay_time"]->setValue(0.25);
                effect.processChannel(&local,
                        wet.data(),
                        wet.data(),
                        mixxx::EngineParameters(mixxx::audio::SampleRate(rate), maxBlock),
                        EffectEnableState::Enabling,
                        features);
                parameters["delay_time"]->setValue(target);
                double previous = 0.25 * rate;
                for (int i = 0; i < frames; i += block) {
                    effect.processChannel(&local,
                            signal.data() + 2 * i,
                            wet.data() + 2 * i,
                            config,
                            EffectEnableState::Enabled,
                            features);
                    const double current = local.glide_frames;
                    const double direction = std::copysign(1.0, target - 0.25);
                    ASSERT_GE(direction * (current - previous), 0);
                    ASSERT_LE(std::abs(current - previous), 0.75 * block);
                    ASSERT_GE(direction * (target * rate - current), 0);
                    previous = current;
                }
                EXPECT_NEAR(target, local.glide_frames / rate, 1e-11);
                if (reference.empty()) {
                    reference = std::move(wet);
                } else {
                    EXPECT_EQ(reference, wet);
                }
            }
        }
    }
}

TEST_F(EchoEffectTest, FastShorteningAttenuatesContentAboveOutputNyquist) {
    parameters["glide"]->setValue(0.01);
    parameters["send_amount"]->setValue(1);
    parameters["feedback_amount"]->setValue(0);
    double power = 0;
    constexpr int kMeasureBlocks = 8;
    for (int block = 0; block < 180 + 16 + kMeasureBlocks; ++block) {
        for (int i = 0; i < kFrames; ++i) {
            input[2 * i] = std::sin(2 * std::numbers::pi * 19'000 * (block * kFrames + i) / kRate);
        }
        process(block < 180 ? 0.75 : 0.25);
        if (block >= 180 + 16) {
            for (int i = 0; i < kFrames; ++i) {
                power += output[2 * i] * output[2 * i];
            }
        }
    }
    EXPECT_LT(std::sqrt(power / (kMeasureBlocks * kFrames)), 0.14);
    EXPECT_GT(state.glide_frames, 0.65 * kRate);
    EXPECT_LT(state.glide_frames, 0.75 * kRate);
}

TEST_F(EchoEffectTest, RepeatedModeReversalsAreContinuousAndKeepUnityFeedbackBounded) {
    parameters["send_amount"]->setValue(1);
    parameters["feedback_amount"]->setValue(1);
    parameters["glide"]->setValue(0.01);
    const mixxx::EngineParameters singleFrame{mixxx::audio::SampleRate(kRate), 1};
    const auto processFrame = [&] {
        effect.processChannel(&state,
                input.data(),
                output.data(),
                singleFrame,
                EffectEnableState::Enabled,
                features);
    };
    parameters["delay_time"]->setValue(0.125);
    processFrame();
    for (int i = 0; i < state.delay_buf.size(); i += 2) {
        state.delay_buf[i] = 0.25f;
        state.delay_buf[i + 1] = -0.5f;
    }
    for (int rate : {22050, 96000}) {
        const mixxx::EngineParameters otherRate{mixxx::audio::SampleRate(rate), kFrames};
        effect.processChannel(&state,
                input.data(),
                output.data(),
                otherRate,
                EffectEnableState::Enabled,
                features);
        for (int i = 0; i < kFrames; ++i) {
            ASSERT_FLOAT_EQ(0.25f, output[2 * i]);
            ASSERT_FLOAT_EQ(-0.5f, output[2 * i + 1]);
        }
    }
    for (int i = 0; i < kRate; ++i) {
        if (i % 97 == 0) {
            parameters["glide"]->setValue(i % 2 == 0 ? 0 : 0.01);
        }
        input[0] = 0;
        input[1] = 0;
        processFrame();
        ASSERT_FLOAT_EQ(0.25f, output[0]);
        ASSERT_FLOAT_EQ(-0.5f, output[1]);
    }
    for (int i = 0; i < 900; ++i) {
        parameters["glide"]->setValue(i % 3 == 0 ? 0 : 0.001);
        parameters["feedback_amount"]->setValue(i % 5 == 0 ? 0.99 : 1);
        input.fill(i % 7 == 0 ? 0 : 0.5f);
        features.beat_length = GroupFeatureBeatLength{60.0 / (30 + i % 150), 1};
        process(i % 2 == 0 ? 0.125 : 2.0);
        for (double sample : output) {
            ASSERT_TRUE(util_isfinite(sample));
            ASSERT_LE(std::abs(sample), 1);
        }
    }
}

TEST_F(EchoEffectTest, ModeCrossfadeSpansCallbacksAndCanReverse) {
    constexpr int kTotalFrames = 4096;
    constexpr int kGlideOff = 2560;
    constexpr int kGlideOn = kGlideOff + 128;
    std::vector<CSAMPLE> reference;
    for (int block : {16, 64, 128}) {
        const mixxx::EngineParameters config{mixxx::audio::SampleRate(kRate), block};
        EchoGroupState local(config);
        for (int i = 0; i < local.delay_buf.size() / 2; ++i) {
            local.delay_buf[2 * i] = std::sin(2 * std::numbers::pi * 440 * i / kRate);
            local.delay_buf[2 * i + 1] = -local.delay_buf[2 * i];
        }
        parameters["feedback_amount"]->setValue(0);
        std::vector<CSAMPLE> wet(2 * kTotalFrames);
        for (int frame = 0; frame < kTotalFrames; frame += block) {
            parameters["delay_time"]->setValue(frame < 512 ? 0.25 : 0.5);
            parameters["glide"]->setValue(frame >= kGlideOff && frame < kGlideOn ? 0 : 0.05);
            effect.processChannel(&local,
                    input.data(),
                    wet.data() + 2 * frame,
                    config,
                    EffectEnableState::Enabled,
                    features);
        }
        for (int i = kGlideOff; i < kGlideOn + 512; ++i) {
            ASSERT_LT(std::abs(wet[2 * i] - wet[2 * (i - 1)]), 0.08f);
        }
        if (reference.empty()) {
            reference = std::move(wet);
        } else {
            EXPECT_EQ(reference, wet);
        }
    }
}

TEST_F(EchoEffectTest, DelayClampsAtExtremeTemposAndResetsAfterSampleRateChange) {
    for (bool quantize : {false, true}) {
        parameters["quantize"]->setValue(quantize);
        for (double seconds : {0.0, -0.5, 0.000001}) {
            features.beat_length = GroupFeatureBeatLength{seconds, 1};
            process(2);
            EXPECT_EQ(2, state.prev_delay_samples);
            for (double sample : output) {
                ASSERT_TRUE(util_isfinite(sample));
            }
        }
        features.beat_length = GroupFeatureBeatLength{2, 1};
        process(2);
        EXPECT_EQ(state.delay_buf.size(), state.prev_delay_samples);
    }

    parameters["glide"]->setValue(0.1);
    process(2, EffectEnableState::Enabling);
    EXPECT_EQ(state.delay_buf.size() / 2, state.glide_frames);
    state.delay_buf[state.write_position] = 0.5f;
    const mixxx::EngineParameters fastEngine{mixxx::audio::SampleRate(192000), kFrames};
    state.audioParametersChanged(fastEngine);
    EXPECT_EQ(0, state.write_position);
    EXPECT_EQ(0, state.glide_frames);
    EXPECT_EQ(0, state.glide_mix);
    EXPECT_EQ(0, state.prev_delay_samples);
    features.beat_length = GroupFeatureBeatLength{0.000001, 1};
    effect.processChannel(&state,
            input.data(),
            output.data(),
            fastEngine,
            EffectEnableState::Enabling,
            features);
    EXPECT_EQ(1, state.glide_frames);
    EXPECT_TRUE(std::all_of(output.begin(), output.end(), [](CSAMPLE sample) {
        return sample == 0;
    }));
}

TEST_F(EchoEffectTest, ActiveSlewStaysBoundedAcrossSampleRateChanges) {
    const mixxx::EngineParameters fast{mixxx::audio::SampleRate(96000), kFrames};
    parameters["glide"]->setValue(0.01);
    parameters["feedback_amount"]->setValue(1);
    for (bool shortening : {false, true}) {
        SCOPED_TRACE(shortening);
        EchoGroupState local(fast);
        parameters["delay_time"]->setValue(shortening ? 1.5 : 0.25);
        effect.processChannel(&local,
                input.data(),
                output.data(),
                fast,
                EffectEnableState::Enabling,
                features);
        for (int i = 0; i < local.delay_buf.size() / 2; ++i) {
            const float sample = i % 4 < 2 ? 0.5f : -0.5f;
            local.delay_buf[2 * i] = sample;
            local.delay_buf[2 * i + 1] = -sample;
        }
        parameters["delay_time"]->setValue(shortening ? 0.125 : 2.0);
        for (int block = 0; block < 24; ++block) {
            effect.processChannel(&local,
                    input.data(),
                    output.data(),
                    fast,
                    EffectEnableState::Enabled,
                    features);
        }
        ASSERT_GT(std::abs(local.glide_command_frames - local.glide_frames), 380.0);
        for (int rate : {22050, 48000, 96000, 44100}) {
            SCOPED_TRACE(rate);
            const mixxx::EngineParameters single{mixxx::audio::SampleRate(rate), 1};
            for (int i = 0; i < 64; ++i) {
                const double previous = local.glide_frames;
                effect.processChannel(&local,
                        input.data(),
                        output.data(),
                        single,
                        EffectEnableState::Enabled,
                        features);
                ASSERT_GE((shortening ? -1 : 1) * (local.glide_frames - previous), 0);
                ASSERT_LE(std::abs(local.glide_frames - previous), 0.75000001);
                ASSERT_LE(std::abs(output[0]), 0.500001f);
                ASSERT_LE(std::abs(output[1]), 0.500001f);
            }
        }
    }
}

TEST_F(EchoEffectTest, DisablingGlideDuringLargeSweepContinuesTapUntilFadeEnds) {
    parameters["glide"]->setValue(0.02);
    parameters["feedback_amount"]->setValue(0);
    process(0.25, EffectEnableState::Enabling);
    for (int i = 0; i < state.delay_buf.size() / 2; ++i) {
        const float signal = std::sin(2 * std::numbers::pi * 440 * i / kRate);
        state.delay_buf[2 * i] = signal;
        state.delay_buf[2 * i + 1] = -signal;
    }
    for (int block = 0; block < 8; ++block) {
        process(1.75);
    }
    ASSERT_GT(state.glide_frames, 0.25 * kRate);
    ASSERT_LT(state.glide_frames, 0.3 * kRate);

    parameters["glide"]->setValue(0);
    const mixxx::EngineParameters single{mixxx::audio::SampleRate(kRate), 1};
    float previous = output[2 * (kFrames - 1)];
    for (int i = 0; i < 482; ++i) {
        const double previousDelay = state.glide_frames;
        effect.processChannel(&state,
                input.data(),
                output.data(),
                single,
                EffectEnableState::Enabled,
                features);
        ASSERT_LT(std::abs(output[0] - previous), 0.07f);
        ASSERT_FLOAT_EQ(output[0], -output[1]);
        if (i < 479) {
            ASSERT_GT(state.glide_frames, previousDelay);
        }
        previous = output[0];
    }
    EXPECT_EQ(0, state.glide_mix);
    EXPECT_EQ(0, state.glide_frames);
    EXPECT_EQ(2 * 84000, state.prev_delay_samples);
}

TEST_F(EchoEffectTest, DroppingBeatInformationRetargetsAnActiveGlideInSeconds) {
    features.beat_length = GroupFeatureBeatLength{0.6, 1};
    parameters["glide"]->setValue(0.025);
    parameters["triplet"]->setValue(1);
    process(0.75, EffectEnableState::Enabling);
    EXPECT_DOUBLE_EQ(0.15 * kRate, state.glide_frames);
    process(1.12);
    const double before = state.glide_frames;
    ASSERT_GT(before, 0.15 * kRate);
    ASSERT_LT(before, 0.20 * kRate);

    features.beat_length.reset();
    process(1.12);
    EXPECT_GT(state.glide_frames, before);
    EXPECT_LE(state.glide_frames - before, 0.75 * kFrames);
    EXPECT_EQ(2 * static_cast<int>(1.12 * kRate), state.prev_delay_samples);
    for (int i = 0; i < 520; ++i) {
        process(1.12);
    }
    EXPECT_NEAR(1.12, state.glide_frames / kRate, 1e-9);
}

TEST_F(EchoEffectTest, ShorteningAttenuatesNearNyquistFoldbackAtCommonRates) {
    constexpr double inputCyclesPerFrame = 11.0 / 32;
    constexpr double referenceCyclesPerFrame = 1.0 / 32;
    parameters["glide"]->setValue(0.01);
    parameters["send_amount"]->setValue(1);
    parameters["feedback_amount"]->setValue(0);
    for (int rate : {44100, 48000}) {
        SCOPED_TRACE(rate);
        const mixxx::EngineParameters config{mixxx::audio::SampleRate(rate), kFrames};
        EchoGroupState local(config);
        double highPower = 0;
        double lowPower = 0;
        for (int block = 0; block < 204; ++block) {
            for (int i = 0; i < kFrames; ++i) {
                const double phase = 2 * std::numbers::pi * inputCyclesPerFrame * i;
                input[2 * i] = std::sin(phase);
                input[2 * i + 1] = std::sin(2 * std::numbers::pi * referenceCyclesPerFrame * i);
            }
            const double before = local.glide_frames;
            parameters["delay_time"]->setValue(block < 180 ? 0.75 : 0.25);
            effect.processChannel(&local,
                    input.data(),
                    output.data(),
                    config,
                    EffectEnableState::Enabled,
                    features);
            if (block >= 196) {
                const double readRate = 1 + (before - local.glide_frames) / kFrames;
                ASSERT_GT(readRate * inputCyclesPerFrame, 0.5);
                for (int i = 0; i < kFrames; ++i) {
                    highPower += output[2 * i] * output[2 * i];
                    lowPower += output[2 * i + 1] * output[2 * i + 1];
                }
            }
        }
        EXPECT_GT(std::sqrt(lowPower / (8 * kFrames)), 0.67);
        EXPECT_LT(std::sqrt(highPower / (8 * kFrames)), 0.09);
    }
}

TEST_F(EchoEffectTest, QuantizedAndTripletTargetsRespectDelayBounds) {
    struct Case {
        double beatSeconds;
        double time;
        bool triplet;
        double expectedSeconds;
    };
    const std::array<Case, 8> cases{{
            {4.5, 2, false, 3},
            {4.5, 2, true, 3},
            {3, 2, true, 2},
            {0.3, 0, false, 0.0375},
            {0.3, 0, true, 0.0125},
            {0.3, 0.126, true, 0.025},
            {60.0 / 127.0, 0.5, true, 10.0 / 127.0},
            {0.00001, 0, true, 1.0 / kRate},
    }};
    parameters["glide"]->setValue(0.1);
    for (const auto& test : cases) {
        SCOPED_TRACE(testing::Message() << test.beatSeconds << " seconds/beat, Time "
                                        << test.time << ", triplet " << test.triplet);
        features.beat_length = GroupFeatureBeatLength{test.beatSeconds, 1};
        parameters["triplet"]->setValue(test.triplet);
        process(test.time, EffectEnableState::Enabling);
        EXPECT_NEAR(test.expectedSeconds * kRate, state.glide_frames, 1e-9);
    }
}

} // namespace
