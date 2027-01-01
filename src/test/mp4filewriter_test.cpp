#include "encoder/mp4filewriter.h"

#include <gtest/gtest.h>

#include <QFileInfo>
#include <QImage>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
}

#include "sources/soundsourceffmpeg.h"
#include "sources/soundsourceproxy.h"
#include "track/track.h"
#include "util/samplebuffer.h"

namespace {

constexpr int kSampleRate = 44100;
constexpr SINT kFrameCount = 5003;
constexpr SINT kChunkFrames = 413;

mixxx::Mp4FileWriter::Encoding alacEncoding(int bitsPerSample) {
    mixxx::Mp4FileWriter::Encoding encoding;
    encoding.pCodec = avcodec_find_encoder(AV_CODEC_ID_ALAC);
    encoding.bitsPerRawSample = bitsPerSample;
    encoding.sampleFormat = bitsPerSample == 24 ? AV_SAMPLE_FMT_S32P : AV_SAMPLE_FMT_S16P;
    return encoding;
}

mixxx::Mp4FileWriter::Encoding aacEncoding(int bitRate) {
    mixxx::Mp4FileWriter::Encoding encoding;
    encoding.pCodec = avcodec_find_encoder_by_name("aac");
    encoding.bitRate = bitRate;
    return encoding;
}

void checkAudio(const mixxx::Mp4FileWriter::Encoding& encoding, int streamCount, float tolerance) {
    using namespace mixxx;
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("test.mp4"));
    auto writer = Mp4FileWriter::create(
            path, audio::SampleRate(kSampleRate), streamCount, encoding);
    ASSERT_TRUE(writer);
    ASSERT_TRUE(encoding.pCodec);

    std::vector<std::vector<CSAMPLE>> samplesByStream(
            streamCount, std::vector<CSAMPLE>(kFrameCount * 2));
    for (int streamIdx = 0; streamIdx < streamCount; ++streamIdx) {
        for (SINT frameIdx = 0; frameIdx < kFrameCount; ++frameIdx) {
            const auto value = static_cast<CSAMPLE>(0.2 * (streamIdx + 1) *
                    std::sin(2.0 * 3.141592653589793 * 440.0 * frameIdx / kSampleRate));
            samplesByStream[streamIdx][frameIdx * 2] = value;
            samplesByStream[streamIdx][frameIdx * 2 + 1] = -0.5f * value;
        }
    }
    for (SINT frameIdx = 0; frameIdx < kFrameCount; frameIdx += kChunkFrames) {
        const SINT frames = std::min(kChunkFrames, kFrameCount - frameIdx);
        for (int streamIdx = 0; streamIdx < streamCount; ++streamIdx) {
            ASSERT_TRUE(writer->write(
                    streamIdx, samplesByStream[streamIdx].data() + frameIdx * 2, frames));
        }
    }
    ASSERT_TRUE(writer->finish());
    writer.reset();

    AVFormatContext* pFormat = nullptr;
    const auto closeFormat = qScopeGuard([&] { avformat_close_input(&pFormat); });
    ASSERT_GE(avformat_open_input(&pFormat, path.toUtf8().constData(), nullptr, nullptr), 0);
    ASSERT_GE(avformat_find_stream_info(pFormat, nullptr), 0);
    ASSERT_EQ(streamCount, pFormat->nb_streams);
    for (int streamIdx = 0; streamIdx < streamCount; ++streamIdx) {
        EXPECT_EQ(encoding.pCodec->id, pFormat->streams[streamIdx]->codecpar->codec_id);
        EXPECT_EQ(kSampleRate, pFormat->streams[streamIdx]->codecpar->sample_rate);
        if (encoding.bitsPerRawSample > 0) {
            EXPECT_EQ(encoding.bitsPerRawSample,
                    pFormat->streams[streamIdx]->codecpar->bits_per_raw_sample);
        }
        SoundSourceFFmpeg source(QUrl::fromLocalFile(path), streamIdx);
        AudioSource::OpenParams params;
        params.setChannelCount(audio::ChannelCount::stereo());
        ASSERT_EQ(AudioSource::OpenResult::Succeeded,
                source.open(AudioSource::OpenMode::Strict, params));
        ASSERT_EQ(source.frameIndexRange().length(), kFrameCount);
        SampleBuffer output(kFrameCount * 2);
        const auto read = source.readSampleFrames(WritableSampleFrames(
                IndexRange::forward(source.frameIndexRange().start(), kFrameCount),
                SampleBuffer::WritableSlice(output)));
        ASSERT_EQ(kFrameCount, read.frameLength());
        float maxError = 0;
        SINT maxErrorSampleIdx = 0;
        const SINT firstFrame = encoding.pCodec->id == AV_CODEC_ID_AAC ? 1024 : 0;
        const SINT endFrame = encoding.pCodec->id == AV_CODEC_ID_AAC
                ? kFrameCount - 128
                : kFrameCount;
        for (SINT frameIdx = firstFrame; frameIdx < endFrame; ++frameIdx) {
            for (int chIdx = 0; chIdx < 2; ++chIdx) {
                const SINT sampleIdx = frameIdx * 2 + chIdx;
                const float error =
                        std::abs(samplesByStream[streamIdx][sampleIdx] -
                                output[sampleIdx]);
                if (error > maxError) {
                    maxError = error;
                    maxErrorSampleIdx = sampleIdx;
                }
            }
        }
        EXPECT_LE(maxError, tolerance)
                << "stream " << streamIdx << ", sample " << maxErrorSampleIdx
                << ", expected "
                << samplesByStream[streamIdx][maxErrorSampleIdx] << ", actual "
                << output[maxErrorSampleIdx];
    }
}

TEST(Mp4FileWriterTest, WritesStereoAlac) {
    if (!avcodec_find_encoder(AV_CODEC_ID_ALAC)) {
        GTEST_SKIP() << "ALAC encoder unavailable";
    }
    ASSERT_NO_FATAL_FAILURE(checkAudio(alacEncoding(24), 1, 1e-4f));
    ASSERT_NO_FATAL_FAILURE(checkAudio(alacEncoding(16), 1, 1e-4f));
}

TEST(Mp4FileWriterTest, WritesCoverArt) {
    using namespace mixxx;
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("cover.mp4"));
    auto writer = Mp4FileWriter::create(path, audio::SampleRate(kSampleRate), 1, alacEncoding(24));
    ASSERT_TRUE(writer);
    const std::vector<CSAMPLE> samples(100 * 2, 0.1f);
    ASSERT_TRUE(writer->write(0, samples.data(), 100));
    ASSERT_TRUE(writer->finish());
    writer.reset();
    QImage cover(3, 2, QImage::Format_RGB32);
    cover.fill(QColor(12, 34, 56));
    ASSERT_TRUE(Mp4FileWriter::writeCoverArt(path, cover));
    ASSERT_TRUE(SoundSourceProxy::isFileTypeSupported("mp4") ||
            SoundSourceProxy::registerProviders());
    QImage imported;
    EXPECT_EQ(MetadataSource::ImportResult::Succeeded,
            SoundSourceProxy(Track::newTemporary(path))
                    .importTrackMetadataAndCoverImage(nullptr, &imported, false)
                    .first);
    ASSERT_FALSE(imported.isNull());
    EXPECT_EQ(cover.pixelColor(0, 0), imported.pixelColor(0, 0));
}

TEST(Mp4FileWriterTest, WritesMultipleAacStreams) {
    if (!avcodec_find_encoder_by_name("aac")) {
        GTEST_SKIP() << "AAC encoder unavailable";
    }
    AVFormatContext* format = nullptr;
    ASSERT_GE(avformat_alloc_output_context2(&format, nullptr, "mp4", nullptr), 0);
    ASSERT_TRUE(format);
    const bool hasMovieTimescale =
            av_opt_find(format->priv_data, "movie_timescale", nullptr, 0, 0) != nullptr;
    avformat_free_context(format);
    if (!hasMovieTimescale) {
        GTEST_SKIP() << "MP4 muxer cannot preserve AAC duration";
    }
    ASSERT_NO_FATAL_FAILURE(checkAudio(aacEncoding(256000), 2, 0.04f));
}

void checkAacBitrate(int targetBitrate) {
    using namespace mixxx;
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("aac.mp4"));
    auto writer = Mp4FileWriter::create(
            path, audio::SampleRate(kSampleRate), 1, aacEncoding(targetBitrate));
    ASSERT_TRUE(writer);
    constexpr int kSeconds = 12;
    std::vector<CSAMPLE> samples(kSampleRate * kSeconds * 2);
    uint32_t random = 12345;
    for (auto& sample : samples) {
        random = random * 1664525u + 1013904223u;
        sample = static_cast<float>(static_cast<int>(random >> 16) - 32768) / 65536.0f;
    }
    ASSERT_TRUE(writer->write(0, samples.data(), kSampleRate * kSeconds));
    ASSERT_TRUE(writer->finish());
    writer.reset();

    AVFormatContext* pFormat = nullptr;
    const auto closeFormat = qScopeGuard([&] { avformat_close_input(&pFormat); });
    ASSERT_GE(avformat_open_input(&pFormat, path.toUtf8().constData(), nullptr, nullptr), 0);
    AVPacket* pPacket = av_packet_alloc();
    ASSERT_TRUE(pPacket);
    const auto freePacket = qScopeGuard([&] { av_packet_free(&pPacket); });
    std::vector<int> packetSizes;
    int64_t totalBytes = 0;
    while (av_read_frame(pFormat, pPacket) >= 0) {
        packetSizes.push_back(pPacket->size);
        totalBytes += pPacket->size;
        av_packet_unref(pPacket);
    }
    ASSERT_GT(packetSizes.size(), 4);
    const auto [minSize, maxSize] = std::minmax_element(
            packetSizes.begin() + 2, packetSizes.end() - 2);
    EXPECT_LT(*minSize, *maxSize);
    const auto bitrate = totalBytes * 8 / kSeconds;
    EXPECT_GE(bitrate, targetBitrate * 85 / 100);
    EXPECT_LE(bitrate, targetBitrate * 115 / 100);
}

TEST(Mp4FileWriterTest, AacUsesVariablePacketsAtTargetBitrate) {
    ASSERT_NO_FATAL_FAILURE(checkAacBitrate(128000));
    ASSERT_NO_FATAL_FAILURE(checkAacBitrate(256000));
}

TEST(Mp4FileWriterTest, AacStreamsKeepImpulseAligned) {
    using namespace mixxx;
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("alignment.mp4"));
    auto writer = Mp4FileWriter::create(
            path, audio::SampleRate(kSampleRate), 5, aacEncoding(256000));
    ASSERT_TRUE(writer);
    constexpr SINT kImpulseFrame = 3000;
    std::vector<CSAMPLE> input(kFrameCount * 2, 0);
    input[kImpulseFrame * 2] = 0.8f;
    input[kImpulseFrame * 2 + 1] = 0.8f;
    for (int streamIdx = 0; streamIdx < 5; ++streamIdx) {
        ASSERT_TRUE(writer->write(streamIdx, input.data(), kFrameCount));
    }
    ASSERT_TRUE(writer->finish());
    writer.reset();
    for (int streamIdx = 0; streamIdx < 5; ++streamIdx) {
        SoundSourceFFmpeg source(QUrl::fromLocalFile(path), streamIdx);
        AudioSource::OpenParams params;
        params.setChannelCount(audio::ChannelCount::stereo());
        ASSERT_EQ(AudioSource::OpenResult::Succeeded,
                source.open(AudioSource::OpenMode::Strict, params));
        SampleBuffer output(kFrameCount * 2);
        const auto read = source.readSampleFrames(WritableSampleFrames(
                IndexRange::forward(source.frameIndexRange().start(), kFrameCount),
                SampleBuffer::WritableSlice(output)));
        ASSERT_EQ(kFrameCount, read.frameLength());
        SINT peakFrame = 0;
        float peak = 0;
        for (SINT frameIdx = 0; frameIdx < kFrameCount; ++frameIdx) {
            if (std::abs(output[frameIdx * 2]) > peak) {
                peak = std::abs(output[frameIdx * 2]);
                peakFrame = frameIdx;
            }
        }
        EXPECT_GT(peak, 0.1f);
        EXPECT_EQ(kImpulseFrame, peakFrame) << "stream " << streamIdx;
    }
}

TEST(Mp4FileWriterTest, RejectsNonAudioCodec) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("test.mp4"));
    mixxx::Mp4FileWriter::Encoding encoding;
    encoding.pCodec = avcodec_find_encoder(AV_CODEC_ID_RAWVIDEO);
    if (!encoding.pCodec) {
        GTEST_SKIP() << "Raw video encoder unavailable";
    }
    EXPECT_FALSE(mixxx::Mp4FileWriter::create(
            path, mixxx::audio::SampleRate(kSampleRate), 1, encoding));
    EXPECT_FALSE(QFileInfo::exists(path));
}

TEST(Mp4FileWriterTest, RejectsIncompatibleEncodingOptions) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("test.mp4"));
    auto encoding = aacEncoding(128000);
    encoding.sampleFormat = AV_SAMPLE_FMT_U8P;
    EXPECT_FALSE(mixxx::Mp4FileWriter::create(
            path, mixxx::audio::SampleRate(kSampleRate), 1, encoding));
    EXPECT_FALSE(QFileInfo::exists(path));
}

TEST(Mp4FileWriterTest, RejectsMissingEncoder) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("test.mp4"));
    mixxx::Mp4FileWriter::Encoding encoding;
    EXPECT_FALSE(mixxx::Mp4FileWriter::create(
            path, mixxx::audio::SampleRate(kSampleRate), 1, encoding));
    EXPECT_FALSE(QFileInfo::exists(path));
}

TEST(Mp4FileWriterTest, RejectsDecoder) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const auto path = dir.filePath(QStringLiteral("test.mp4"));
    mixxx::Mp4FileWriter::Encoding encoding;
    encoding.pCodec = avcodec_find_decoder(AV_CODEC_ID_AAC);
    if (!encoding.pCodec) {
        GTEST_SKIP() << "AAC decoder unavailable";
    }
    ASSERT_FALSE(av_codec_is_encoder(encoding.pCodec));
    EXPECT_FALSE(mixxx::Mp4FileWriter::create(
            path, mixxx::audio::SampleRate(kSampleRate), 1, encoding));
    EXPECT_FALSE(QFileInfo::exists(path));
}

} // namespace
