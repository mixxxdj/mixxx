#include "soundio/soundmanagerconfig.h"

#include <gtest/gtest.h>

TEST(SoundManagerConfigTest, DurationBufferSizes) {
    const struct {
        unsigned int sampleRate;
        unsigned int frames[10];
    } cases[] = {
            {44100, {64, 128, 256, 512, 1024, 2048, 4096, 32, 16, 8}},
            {48000, {64, 128, 256, 512, 1024, 2048, 4096, 32, 16, 8}},
            {88200, {128, 256, 512, 1024, 2048, 4096, 8192, 64, 32, 16}},
            {96000, {128, 256, 512, 1024, 2048, 4096, 8192, 64, 32, 16}},
            {176400, {256, 512, 1024, 2048, 4096, 8192, 16384, 128, 64, 32}},
            {192000, {256, 512, 1024, 2048, 4096, 8192, 16384, 128, 64, 32}},
    };
    SoundManagerConfig config(nullptr);
    config.setAPI(SoundManagerConfig::kAPIAsio);
    for (const auto& testCase : cases) {
        const auto rate = mixxx::audio::SampleRate(testCase.sampleRate);
        config.setSampleRate(rate);
        for (unsigned int index = 1; index <= 10; ++index) {
            SCOPED_TRACE(::testing::Message() << "Rate: " << rate.value()
                                              << ", index: " << index);
            config.setAudioBufferSizeIndex(index);
            EXPECT_EQ(testCase.frames[index - 1], config.getFramesPerBuffer());
            EXPECT_EQ(testCase.frames[index - 1],
                    SoundManagerConfig::calculateFramesPerBuffer(rate, index));
        }
    }
}

TEST(SoundManagerConfigTest, StandardFallbackBufferDuration) {
    SoundManagerConfig config(nullptr);
    config.setAPI(SoundManagerConfig::kAPIAsio);
    config.setSampleRate(mixxx::audio::SampleRate(48000));
    config.setAudioBufferSizeIndex(
            static_cast<unsigned int>(SoundManagerConfig::AudioBufferSizeIndex::Size5xms));
    EXPECT_EQ(256u, config.getFramesPerBuffer());
    EXPECT_NEAR(5.333333333, config.getFramesPerBuffer() / 48000.0 * 1000.0, 1e-8);
}

TEST(SoundManagerConfigTest, FixedFrameBufferSizes) {
    SoundManagerConfig config(nullptr);
    for (const auto rate : {48000u, 192000u}) {
        config.setAPI(SoundManagerConfig::kAPIPipewire);
        config.setSampleRate(mixxx::audio::SampleRate(rate));
        for (unsigned int index = 1; index <= 7; ++index) {
            config.setAudioBufferSizeIndex(index);
            EXPECT_EQ(64u << (index - 1), config.getFramesPerBuffer());
        }
        config.setAPI(SoundManagerConfig::kAPIJack);
        config.setAudioBufferSizeIndex(5);
        EXPECT_EQ(1024u, config.getFramesPerBuffer());
        config.setAudioBufferSizeIndex(6);
        EXPECT_EQ(2048u, config.getFramesPerBuffer());
        config.setAudioBufferSizeIndex(7);
        EXPECT_EQ(4096u, config.getFramesPerBuffer());
    }
}

TEST(SoundManagerConfigTest, ExtendedSettingsRequireAsio) {
    SoundManagerConfig config(nullptr);
    for (const auto& api : {SoundManagerConfig::kAPIWasapi,
                 SoundManagerConfig::kAPIDirectSound,
                 SoundManagerConfig::kAPIAlsa,
                 SoundManagerConfig::kAPICoreAudio}) {
        config.setAPI(SoundManagerConfig::kAPIAsio);
        config.setSampleRate(mixxx::audio::SampleRate(192000));
        config.setAudioBufferSizeIndex(10);
        config.setAPI(api);
        EXPECT_EQ(48000u, config.getSampleRate().value());
        EXPECT_EQ(256u, config.getFramesPerBuffer());
        for (const auto rate : {88200u, 176400u, 192000u}) {
            config.setSampleRate(mixxx::audio::SampleRate(rate));
            EXPECT_EQ(48000u, config.getSampleRate().value());
        }
        for (unsigned int index = 8; index <= 10; ++index) {
            config.setAudioBufferSizeIndex(index);
            EXPECT_EQ(256u, config.getFramesPerBuffer());
        }
        config.setSampleRate(mixxx::audio::SampleRate(96000));
        config.setAudioBufferSizeIndex(1);
        EXPECT_EQ(128u, config.getFramesPerBuffer());
    }
}
