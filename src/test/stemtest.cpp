#include <gtest/gtest.h>

#include <QtDebug>
#include <tuple>

#include "sources/metadatasourcetaglib.h"
#include "sources/soundsourceffmpeg.h"
#include "sources/soundsourceproxy.cpp"
#include "test/mixxxtest.h"
#include "track/steminfoimporter.h"
#include "track/taglib/trackmetadata_common.h"
#include "track/taglib/trackmetadata_file.h"
#include "track/taglib/trackmetadata_mp4.h"
#include "track/track.h"
#include "track/trackmetadata.h"
#include "util/samplebuffer.h"

using namespace mixxx;

namespace {

const std::vector<std::string> supportedCodecs = {
        "AAC_256kbps_VBR",
        "ALAC_24bit"};

const QList<QString> kStemFiles = {
        "01-drum.wav",
        "02-bass.wav",
        "03-melody.wav",
        "04-vocal.wav",
};

// This could probably also be done with test Params like supportedCodecs
struct StemFileInfo {
    QString dir;
    QString title;
};

static const std::array<StemFileInfo, 2> kStemFileInfos = {
        StemFileInfo{QStringLiteral("stem01"), QStringLiteral("sin")},
        StemFileInfo{QStringLiteral("stem02"), QStringLiteral("trance")}};

// must be a std::tuple for std::combine in INSTANTIATE_TEST_SUITE_P
using StemParam = std::tuple<std::string, StemFileInfo>;

class StemFixture : public MixxxTest, public ::testing::WithParamInterface<StemParam> {
  protected:
    void SetUp() override {
        ASSERT_TRUE(SoundSourceProxy::isFileTypeSupported("stem.mp4") ||
                SoundSourceProxy::registerProviders());
    }

    QString GetStemFilePath() {
        const auto& [codec, info] = GetParam();
        return getTestDir().filePath(getTestDir()
                        .filePath("stems/%1/%2_%3.stem.mp4")
                        .arg(info.dir,
                                info.title,
                                QString::fromStdString(codec)));
    }
};

using ShortStemTest = MixxxTest;

TEST_F(ShortStemTest, StemFileExtensionIsCaseInsensitive) {
    EXPECT_TRUE(StemInfoImporter::hasStemFileExtension("track.STEM.MP4"));
    EXPECT_TRUE(StemInfoImporter::hasStemFileExtension("track.Stem.M4a"));
    EXPECT_FALSE(StemInfoImporter::hasStemFileExtension("track.mp4"));
}

TEST_P(StemFixture, StemFileDetectionChecksStreams) {
    EXPECT_TRUE(StemInfoImporter::maybeStemFile(GetStemFilePath(), true));
    const auto& [codec, info] = GetParam();
    const QString mainMixPath = getTestDir().filePath(
                                                    "stems/%1/%2_mainmix.wav")
                                        .arg(info.dir, info.title);
    EXPECT_FALSE(StemInfoImporter::maybeStemFile(mainMixPath, true));
    // An ordinary M4A passes the MIME type check, but has no stem streams
    const QString m4aPath = getTestDir().filePath(QStringLiteral(
            "id3-test-data/"
            "cover-test-\u00f8\u00e9~\u0142\u20ac\u02da-ffmpeg-aac.m4a"));
    EXPECT_TRUE(StemInfoImporter::maybeStemFile(m4aPath));
    EXPECT_FALSE(StemInfoImporter::maybeStemFile(m4aPath, true));
}

TEST_F(ShortStemTest, PadShortStemWithSilence) {
    constexpr SINT kShortStemEnd = 4410;
    const QUrl url = QUrl::fromLocalFile(
            getTestDir().filePath("stems/short-second-stem.stem.mp4"));
    for (const auto channels : {audio::ChannelCount::stereo(), audio::ChannelCount::stem()}) {
        SoundSourceSTEM source(url);
        AudioSource::OpenParams config;
        config.setChannelCount(channels);
        ASSERT_EQ(source.open(AudioSource::OpenMode::Strict, config),
                AudioSource::OpenResult::Succeeded);

        for (const SINT start : {kShortStemEnd - 4, kShortStemEnd + 4}) {
            constexpr SINT kFrames = 8;
            SampleBuffer buffer(kFrames * channels);
            const auto range = IndexRange::forward(start, kFrames);
            const auto decoded = source.readSampleFrames(WritableSampleFrames(
                    range, SampleBuffer::WritableSlice(buffer)));
            ASSERT_EQ(decoded.frameIndexRange(), range);
            ASSERT_EQ(decoded.readableLength(), buffer.size());

            for (SINT frame = 0; frame < kFrames; ++frame) {
                const auto* samples = decoded.readableData(frame * channels);
                const float secondStem = start + frame < kShortStemEnd ? 0.125f : 0.0f;
                if (channels == audio::ChannelCount::stereo()) {
                    EXPECT_FLOAT_EQ(samples[0], 0.625f + secondStem);
                    EXPECT_FLOAT_EQ(samples[1], 0.625f + secondStem);
                } else {
                    EXPECT_FLOAT_EQ(samples[0], 0.25f);
                    EXPECT_FLOAT_EQ(samples[1], 0.25f);
                    EXPECT_FLOAT_EQ(samples[2], secondStem);
                    EXPECT_FLOAT_EQ(samples[3], secondStem);
                    EXPECT_FLOAT_EQ(samples[4], 0.125f);
                    EXPECT_FLOAT_EQ(samples[5], 0.125f);
                    EXPECT_FLOAT_EQ(samples[6], 0.25f);
                    EXPECT_FLOAT_EQ(samples[7], 0.25f);
                }
            }
        }
    }
}

TEST_P(StemFixture, FetchStemInfo) {
    auto sourceStemPath = GetStemFilePath();
    TrackPointer pTrack(Track::newTemporary(sourceStemPath));

    TrackMetadata trackMetadata;
    SoundSourceProxy(pTrack).importTrackMetadataAndCoverImage(&trackMetadata, nullptr, false);

    auto stemInfo = trackMetadata.getStemInfo();
    ASSERT_TRUE(stemInfo.has_value());
    ASSERT_EQ((*stemInfo)[0], Stem("Drums", QColor(0xfd, 0x4a, 0x4a)));  // #fd4a4a
    ASSERT_EQ((*stemInfo)[1], Stem("Bass", QColor(0xff, 0xff, 0x00)));   // #ffff00
    ASSERT_EQ((*stemInfo)[2], Stem("Synths", QColor(0x00, 0xe8, 0xe8))); // #00e8e8
    ASSERT_EQ((*stemInfo)[3], Stem("Vox", QColor(0xad, 0x65, 0xff)));    // #ad65ff
}

TEST_P(StemFixture, FetchStemEmptyInfo) {
    TrackPointer pTrack(Track::newTemporary(
            getTestDir().filePath("stems/stem01/test_missing_stem_details.stem.mp4")));

    TrackMetadata trackMetadata;
    SoundSourceProxy(pTrack).importTrackMetadataAndCoverImage(&trackMetadata, nullptr, false);

    auto stemInfo = trackMetadata.getStemInfo();
    ASSERT_TRUE(stemInfo.has_value());
    ASSERT_EQ((*stemInfo)[0], Stem("Stem #1", QColor(0x00, 0x9E, 0x73)));
    ASSERT_EQ((*stemInfo)[1], Stem("Stem #2", QColor(0xD5, 0x5E, 0x00)));
    ASSERT_EQ((*stemInfo)[2], Stem("Stem #3", QColor(0xCC, 0x79, 0xA7)));
    ASSERT_EQ((*stemInfo)[3], Stem("Stem #4", QColor(0x56, 0xB4, 0xE9)));
}

TEST_P(StemFixture, ExportWritesStemInfoIntoFile) {
    const QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString filePath = tempDir.filePath("export.stem.mp4");
    mixxxtest::copyFile(GetStemFilePath(), filePath);
    const MetadataSourceTagLib metadataSource(filePath, "m4a");

    TrackMetadata trackMetadata;
    metadataSource.importTrackMetadataAndCoverImage(&trackMetadata, nullptr, false);
    std::optional<StemInfo> stemInfo = trackMetadata.getStemInfo();
    ASSERT_TRUE(stemInfo.has_value());
    (*stemInfo)[0].setLabel("Changed label");
    (*stemInfo)[0].setColor(QColor(0x12, 0x34, 0x56));
    trackMetadata.setStemInfo(stemInfo);
    ASSERT_EQ(metadataSource.exportTrackMetadata(trackMetadata).first,
            MetadataSource::ExportResult::Succeeded);

    TrackMetadata reimportedMetadata;
    metadataSource.importTrackMetadataAndCoverImage(&reimportedMetadata, nullptr, false);
    EXPECT_EQ(reimportedMetadata.getStemInfo(), stemInfo);
}

TEST_P(StemFixture, ExportKeepsStemInfoOfFileIfMixxxHasNone) {
    const QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString filePath = tempDir.filePath("export.stem.mp4");
    mixxxtest::copyFile(GetStemFilePath(), filePath);
    const MetadataSourceTagLib metadataSource(filePath, "m4a");

    TrackMetadata trackMetadata;
    metadataSource.importTrackMetadataAndCoverImage(&trackMetadata, nullptr, false);
    const std::optional<StemInfo> originalStemInfo = trackMetadata.getStemInfo();
    ASSERT_TRUE(originalStemInfo.has_value());

    trackMetadata.setStemInfo(std::optional<StemInfo>());
    ASSERT_EQ(metadataSource.exportTrackMetadata(trackMetadata).first,
            MetadataSource::ExportResult::Succeeded);

    TrackMetadata reimportedMetadata;
    metadataSource.importTrackMetadataAndCoverImage(&reimportedMetadata, nullptr, false);
    EXPECT_EQ(reimportedMetadata.getStemInfo(), originalStemInfo);
}

TEST_P(StemFixture, ImportSkipsUnsupportedStemInfo) {
    const QString filePath = GetStemFilePath();
    // The file is never saved, only the tag in memory is modified
    TagLib::MP4::File file(TAGLIB_FILENAME_FROM_QSTRING(filePath));
    ASSERT_TRUE(file.isValid());

    TrackMetadata trackMetadata;
    taglib::mp4::importStemInfo(&trackMetadata, *file.tag(), filePath);
    const std::optional<StemInfo> originalStemInfo = trackMetadata.getStemInfo();
    ASSERT_TRUE(originalStemInfo.has_value());

    for (const QByteArray& manifest : {
                 QByteArray(R"({"version":2,"stems":[{},{},{},{}]})"),
                 QByteArray(R"({"version":1,"stems":[{},{},{}]})"),
                 QByteArray(R"({"version":1,"stems":[{},{},{},{},{}]})")}) {
        file.tag()->setComplexProperties("stem",
                TagLib::List<TagLib::VariantMap>({{{"manifest",
                        taglib::toTByteVector(manifest)}}}));
        taglib::mp4::importStemInfo(&trackMetadata, *file.tag(), filePath);
        EXPECT_EQ(trackMetadata.getStemInfo(), originalStemInfo);
    }
}

TEST_P(StemFixture, ReadMainMix) {
    const auto& [codec, info] = GetParam();
    SoundSourceFFmpeg sourceMainMix(QUrl::fromLocalFile(getTestDir()
                    .filePath("stems/%1/%2_mainmix.wav")
                    .arg(info.dir, info.title)));
    auto sourceStemPath = GetStemFilePath();
    SoundSourceSTEM sourceStem(QUrl::fromLocalFile(sourceStemPath));

    mixxx::AudioSource::OpenParams config;
    config.setChannelCount(mixxx::audio::ChannelCount(2));

    ASSERT_EQ(sourceMainMix.open(AudioSource::OpenMode::Strict, config),
            AudioSource::OpenResult::Succeeded);
    ASSERT_EQ(sourceStem.open(AudioSource::OpenMode::Strict, config),
            AudioSource::OpenResult::Succeeded);

    ASSERT_EQ(sourceMainMix.getSignalInfo(), sourceStem.getSignalInfo());

    SampleBuffer buffer1(1024), buffer2(1024);
    ASSERT_EQ(sourceMainMix.readSampleFrames(WritableSampleFrames(
                                                     IndexRange::between(
                                                             0,
                                                             512),
                                                     SampleBuffer::WritableSlice(
                                                             buffer1.data(),
                                                             buffer1.size())))
                      .readableLength(),
            buffer1.size());
    ASSERT_EQ(sourceStem.readSampleFrames(WritableSampleFrames(
                                                  IndexRange::between(
                                                          0,
                                                          512),
                                                  SampleBuffer::WritableSlice(
                                                          buffer2.data(),
                                                          buffer2.size())))
                      .readableLength(),
            buffer2.size());
    EXPECT_TRUE(0 == std::memcmp(buffer1.data(), buffer1.data(), sizeof(buffer1)));
}

TEST_P(StemFixture, ReadEachStem) {
    int stemIdx = 0;
    const auto& [codec, info] = GetParam();
    for (const auto& stem : kStemFiles) {
        SoundSourceFFmpeg sourceStandaloneStem(
                QUrl::fromLocalFile(getTestDir().filePath("stems/%1/" + stem).arg(info.dir)));

        auto sourceStemPath = GetStemFilePath();
        SoundSourceFFmpeg sourceStem(QUrl::fromLocalFile(sourceStemPath), stemIdx++);

        mixxx::AudioSource::OpenParams config;
        config.setChannelCount(mixxx::audio::ChannelCount(2));

        ASSERT_EQ(sourceStandaloneStem.open(AudioSource::OpenMode::Strict, config),
                AudioSource::OpenResult::Succeeded);
        ASSERT_EQ(sourceStem.open(AudioSource::OpenMode::Strict, config),
                AudioSource::OpenResult::Succeeded);

        ASSERT_EQ(sourceStandaloneStem.getSignalInfo(), sourceStem.getSignalInfo());

        SampleBuffer buffer1(1024), buffer2(1024);
        ASSERT_EQ(sourceStandaloneStem.readSampleFrames(WritableSampleFrames(
                                                                IndexRange::between(
                                                                        0,
                                                                        512),
                                                                SampleBuffer::WritableSlice(
                                                                        buffer1.data(),
                                                                        buffer1.size())))
                          .readableLength(),
                buffer1.size());
        ASSERT_EQ(sourceStem.readSampleFrames(WritableSampleFrames(
                                                      IndexRange::between(
                                                              0,
                                                              512),
                                                      SampleBuffer::WritableSlice(
                                                              buffer2.data(),
                                                              buffer2.size())))
                          .readableLength(),
                buffer2.size());
        EXPECT_TRUE(0 == std::memcmp(buffer1.data(), buffer1.data(), sizeof(buffer1)));
    }
}

TEST_P(StemFixture, OpenStem) {
    auto sourceStemPath = GetStemFilePath();
    SoundSourceSTEM sourceStem(QUrl::fromLocalFile(sourceStemPath));

    mixxx::AudioSource::OpenParams config;
    config.setChannelCount(mixxx::audio::ChannelCount(8));
    ASSERT_EQ(sourceStem.open(AudioSource::OpenMode::Strict, config),
            AudioSource::OpenResult::Succeeded);

    ASSERT_EQ(mixxx::audio::SignalInfo(mixxx::audio::ChannelCount::stem(),
                      mixxx::audio::SampleRate(44100)),
            sourceStem.getSignalInfo());
}

INSTANTIATE_TEST_SUITE_P(
        StemTest,
        StemFixture,
        ::testing::Combine(
                ::testing::ValuesIn(supportedCodecs),
                ::testing::ValuesIn(kStemFileInfos)),
        [](const testing::TestParamInfo<StemFixture::ParamType>& info) {
            return std::get<0>(info.param) + "_" +
                    std::get<1>(info.param).title.toStdString();
        });

} // namespace
