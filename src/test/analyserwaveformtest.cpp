#include <gtest/gtest.h>

#include <QDir>
#include <QtDebug>
#include <cmath>
#include <random>
#include <vector>

#include "analyzer/analyzertrack.h"
#include "analyzer/analyzerwaveform.h"
#include "engine/filters/enginefilterbessel4.h"
#include "library/dao/analysisdao.h"
#include "test/mixxxtest.h"
#include "track/track.h"
#include "util/sample.h"

namespace {

constexpr std::size_t kBigBufSize = 2 * 1920; // Matches the WaveformSummary
constexpr std::size_t kCanarySize = 1024 * 4;
constexpr float kMagicFloat = 1234.567890f;
constexpr float kCanaryFloat = 0.0f;
constexpr int kChannelCount = 2;
const QString kReferenceBuffersPath = QStringLiteral("reference_buffers/");

class AnalyzerWaveformTest : public MixxxTest {
  protected:
    AnalyzerWaveformTest()
            : m_aw(config(), QSqlDatabase()) {
    }

    void SetUp() override {
        m_pTrack = Track::newTemporary();
        m_pTrack->setAudioProperties(
                mixxx::audio::ChannelCount(kChannelCount),
                mixxx::audio::SampleRate(44100),
                mixxx::audio::Bitrate(),
                mixxx::Duration::fromMillis(1000));

        // Memory layout for m_canaryBigBuf looks like
        //   [ canary | big buf | canary ]

        m_canaryBigBuf.resize(kBigBufSize + 2 * kCanarySize);
        for (std::size_t i = 0; i < kCanarySize; i++) {
            m_canaryBigBuf[i] = kCanaryFloat;
        }
        for (std::size_t i = kCanarySize; i < kCanarySize + kBigBufSize; i++) {
            m_canaryBigBuf[i] = kMagicFloat;
        }
        for (std::size_t i = kCanarySize + kBigBufSize; i < 2 * kCanarySize + kBigBufSize; i++) {
            m_canaryBigBuf[i] = kCanaryFloat;
        }
    }

    void assertWaveformReference(
            ConstWaveformPointer pWaveform,
            const QString& reference_title) {
        pWaveform->dump();

        QFile f(getTestDir().filePath(kReferenceBuffersPath + reference_title));
        bool pass = true;
        // If the file is not there, we will fail and write out the .actual
        // reference file.
        const QByteArray actual = pWaveform->toByteArray();

        ASSERT_TRUE(f.open(QFile::ReadOnly));
        const QByteArray reference = f.readAll();

        if (actual.size() == reference.size()) {
            for (int i = 0; i < actual.size(); ++i) {
                if (actual.at(i) != reference.at(i)) {
                    qDebug() << "#" << i << QString::number(actual[i], 16)
                             << QString::number(reference[i], 16);
                    pass = false;
                }
            }
        } else {
            qDebug() << "##" << actual.size() << reference.size();
            pass = false;
        }

        // Fail if either we didn't pass, or the comparison file was empty.
        if (!pass) {
            QString fname_actual = reference_title + ".actual";
            qWarning() << "Buffer does not match" << reference_title
                       << ", actual buffer written to "
                       << "reference_buffers/" + fname_actual;
            QFile actualFile(getTestDir().filePath(kReferenceBuffersPath + fname_actual));
            ASSERT_TRUE(actualFile.open(QFile::WriteOnly));
            actualFile.write(actual);
            actualFile.close();
            EXPECT_TRUE(false);
        }
        f.close();
    }

    void TearDown() override {
    }

  protected:
    AnalyzerWaveform m_aw;
    TrackPointer m_pTrack;
    std::vector<CSAMPLE> m_canaryBigBuf;
};

// Basic test to make sure we don't alter the input buffer and don't step out of bounds.
TEST_F(AnalyzerWaveformTest, canary) {
    m_aw.initialize(AnalyzerTrack(m_pTrack),
            m_pTrack->getSampleRate(),
            m_pTrack->getChannels(),
            kBigBufSize / kChannelCount);
    m_aw.processSamples(&m_canaryBigBuf[kCanarySize], kBigBufSize);
    m_aw.storeResults(m_pTrack);
    m_aw.cleanup();
    std::size_t i = 0;
    for (; i < kCanarySize; i++) {
        EXPECT_FLOAT_EQ(m_canaryBigBuf[i], kCanaryFloat);
    }
    for (; i < kCanarySize + kBigBufSize; i++) {
        EXPECT_FLOAT_EQ(m_canaryBigBuf[i], kMagicFloat);
    }
    for (; i < 2 * kCanarySize + kBigBufSize; i++) {
        EXPECT_FLOAT_EQ(m_canaryBigBuf[i], kCanaryFloat);
    }

    // Small reference, compare bitwise
    assertWaveformReference(m_pTrack->getWaveform(), "AnalyzerWaveformsTest");

    // The summary is always big, so we check only the metadata
    ConstWaveformPointer pWaveformSummary = m_pTrack->getWaveformSummary();
    ASSERT_NE(pWaveformSummary, nullptr);
    EXPECT_EQ(pWaveformSummary->getDataSize(), 3842);
    EXPECT_EQ(pWaveformSummary->getCompletion(), 3842);
    EXPECT_DOUBLE_EQ(pWaveformSummary->getAudioVisualRatio(), 1.0);
}

// The stride ends must be the positions, where the original implementation
// stored a stride: fmod(position, length) < 1
TEST(WaveformStrideEndsTest, matchesFmod) {
    const double lengths[] = {0.5,
            1.0,
            1.5,
            100.0,
            22050.0 / 441,
            48000.0 / 441,
            96000.0 / 441,
            127.99999999,
            128.0,
            12345678.0 / 1920,
            987654.0 / 1920};
    for (double length : lengths) {
        WaveformStrideEnds ends(length);
        for (int position = 1; position < 100000; ++position) {
            const bool expected = std::fmod(position, length) < 1;
            const bool actual = position == ends.next();
            ASSERT_EQ(expected, actual) << "length " << length << " position " << position;
            if (actual) {
                ends.advance();
            }
        }
    }
}

// Reference implementation of the waveform analysis with the engine filters
// and a stride check per sample.
void referenceWaveform(const std::vector<CSAMPLE>& samples,
        mixxx::audio::SampleRate sampleRate,
        int channelCount,
        Waveform* pWaveform,
        Waveform* pSummary) {
    EngineFilterBessel4Low low(sampleRate, 600);
    EngineFilterBessel4Band mid(sampleRate, 600, 4000);
    EngineFilterBessel4High high(sampleRate, 4000);
    low.assumeSettled();
    mid.assumeSettled();
    high.assumeSettled();

    const int stemCount = channelCount == 2 ? 0 : channelCount / 2;
    WaveformStride stride(pWaveform->getAudioVisualRatio(),
            pSummary->getAudioVisualRatio(),
            stemCount);
    int currentStride = 0;
    int currentSummaryStride = 0;

    const SINT chunkFrames = mixxx::kAnalysisFramesPerChunk;
    std::vector<CSAMPLE> stereo(2 * chunkFrames);
    std::vector<CSAMPLE> lowBuf(2 * chunkFrames);
    std::vector<CSAMPLE> midBuf(2 * chunkFrames);
    std::vector<CSAMPLE> highBuf(2 * chunkFrames);
    const SINT totalFrames = static_cast<SINT>(samples.size()) / channelCount;

    for (SINT chunkStart = 0; chunkStart < totalFrames; chunkStart += chunkFrames) {
        const SINT frames = std::min(chunkFrames, totalFrames - chunkStart);
        const CSAMPLE* pChunk = &samples[chunkStart * channelCount];
        const CSAMPLE* pIn = pChunk;
        if (channelCount > 2) {
            SampleUtil::mixMultichannelToStereo(stereo.data(),
                    pChunk,
                    frames,
                    mixxx::audio::ChannelCount(channelCount));
            pIn = stereo.data();
        }

        low.process(pIn, lowBuf.data(), 2 * frames);
        mid.process(pIn, midBuf.data(), 2 * frames);
        high.process(pIn, highBuf.data(), 2 * frames);

        for (SINT frame = 0; frame < frames; ++frame) {
            for (int ch = 0; ch < 2; ++ch) {
                const SINT i = 2 * frame + ch;
                stride.m_overallData[ch] = std::max(
                        stride.m_overallData[ch], std::fabs(pIn[i]));
                stride.m_filteredData[ch][Low] = std::max(
                        stride.m_filteredData[ch][Low], std::fabs(lowBuf[i]));
                stride.m_filteredData[ch][Mid] = std::max(
                        stride.m_filteredData[ch][Mid], std::fabs(midBuf[i]));
                stride.m_filteredData[ch][High] = std::max(
                        stride.m_filteredData[ch][High], std::fabs(highBuf[i]));
                for (int s = 0; s < stemCount; ++s) {
                    stride.m_stemData[ch][s] = std::max(stride.m_stemData[ch][s],
                            std::fabs(pChunk[frame * channelCount + 2 * s + ch]));
                }
            }

            stride.m_position++;
            if (std::fmod(stride.m_position, stride.m_length) < 1) {
                ASSERT_LE(currentStride + 2, pWaveform->getDataSize());
                stride.store(pWaveform->data() + currentStride);
                currentStride += 2;
            }
            if (std::fmod(stride.m_position, stride.m_averageLength) < 1) {
                ASSERT_LE(currentSummaryStride + 2, pSummary->getDataSize());
                stride.averageStore(pSummary->data() + currentSummaryStride);
                currentSummaryStride += 2;
            }
        }
    }
}

void expectSameData(const Waveform& expected, const Waveform& actual, int stemCount) {
    ASSERT_EQ(expected.getDataSize(), actual.getDataSize());
    for (int i = 0; i < expected.getDataSize(); ++i) {
        const WaveformData& e = expected.data()[i];
        const WaveformData& a = actual.data()[i];
        ASSERT_EQ(e.filtered.all, a.filtered.all) << i;
        ASSERT_EQ(e.filtered.low, a.filtered.low) << i;
        ASSERT_EQ(e.filtered.mid, a.filtered.mid) << i;
        ASSERT_EQ(e.filtered.high, a.filtered.high) << i;
        for (int s = 0; s < stemCount; ++s) {
            ASSERT_EQ(e.stems[s], a.stems[s]) << i << " stem " << s;
        }
    }
}

TEST_F(AnalyzerWaveformTest, matchesReference) {
    struct Case {
        int sampleRate;
        int channelCount;
        SINT frames;
        SINT chunkFrames;
    };
    // Some seconds with a partial chunk, 4 stereo stems, and a track shorter
    // than the waveform summary, with different chunk sizes
    const Case cases[] = {
            {22050, 2, 3 * 22050 + 1234, mixxx::kAnalysisFramesPerChunk},
            {44100, 2, 3 * 44100 + 1234, 777},
            {48000, 2, 3 * 48000 + 1234, mixxx::kAnalysisFramesPerChunk},
            {96000, 2, 3 * 96000 + 1234, 4097},
            {44100, 8, 3 * 44100 + 1234, 1000},
            {44100, 2, 1000, 1},
    };
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    // One analyzer for all tracks, like the analyzer thread
    AnalyzerWaveform analyzer(config(), QSqlDatabase());

    for (const Case& c : cases) {
        SCOPED_TRACE(testing::Message() << c.sampleRate << " Hz, "
                                        << c.channelCount << " channels, "
                                        << c.frames << " frames");

        // Noise with changing levels, inverse in the right channels
        std::vector<CSAMPLE> samples(c.channelCount * c.frames);
        for (SINT frame = 0; frame < c.frames; ++frame) {
            const float level = 0.5f + 0.5f * std::sin(frame * 6.0f / c.sampleRate);
            for (int ch = 0; ch < c.channelCount; ++ch) {
                samples[frame * c.channelCount + ch] =
                        (ch % 2 == 0 ? level : 1.0f - level) * noise(rng);
            }
        }

        auto pTrack = Track::newTemporary();
        ASSERT_TRUE(analyzer.initialize(AnalyzerTrack(pTrack),
                mixxx::audio::SampleRate(c.sampleRate),
                mixxx::audio::ChannelCount(c.channelCount),
                c.frames));
        for (SINT frame = 0; frame < c.frames; frame += c.chunkFrames) {
            const SINT count = std::min<SINT>(c.chunkFrames, c.frames - frame);
            ASSERT_TRUE(analyzer.processSamples(
                    &samples[c.channelCount * frame], c.channelCount * count));
        }
        analyzer.storeResults(pTrack);
        analyzer.cleanup();

        const int stemCount = c.channelCount == 2 ? 0 : c.channelCount / 2;
        Waveform waveform(c.sampleRate,
                c.frames,
                AnalyzerWaveform::kMainWaveformSampleRate,
                -1,
                stemCount);
        Waveform summary(c.sampleRate,
                c.frames,
                AnalyzerWaveform::kMainWaveformSampleRate,
                AnalyzerWaveform::kSummaryWaveformSamples,
                stemCount);
        referenceWaveform(samples,
                mixxx::audio::SampleRate(c.sampleRate),
                c.channelCount,
                &waveform,
                &summary);
        expectSameData(waveform, *pTrack->getWaveform(), stemCount);
        expectSameData(summary, *pTrack->getWaveformSummary(), stemCount);
    }
}

} // namespace
