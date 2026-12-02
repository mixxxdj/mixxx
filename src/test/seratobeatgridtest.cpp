#include <gtest/gtest.h>
#include <textidentificationframe.h>
#include <tstring.h>

#include <QDir>
#include <QtDebug>
#include <memory>

#include "test/muxxxtest.h"
#include "track/beats.h"
#include "track/serato/beatgrid.h"
#include "track/serato/beatsimporter.h"

namespace {

// Maximum allowed frame position inaccuracy after reimport
constexpr double kEpsilon = 1;

} // namespace

namespace muxxx {

class SeratoBeatGridTest : public testing::Test {
  protected:
    bool parseBeatGridData(const QByteArray& inputValue,
            bool valid,
            muxxx::taglib::FileType fileType,
            QByteArray* output = nullptr) {
        muxxx::SeratoBeatGrid seratoBeatGrid;
        bool parseOk = muxxx::SeratoBeatGrid::parse(
                &seratoBeatGrid, inputValue, fileType);
        EXPECT_EQ(valid, parseOk);
        if (!parseOk) {
            return false;
        }
        QByteArray outputValue = seratoBeatGrid.dump(fileType);
        EXPECT_EQ(inputValue, outputValue);
        if (inputValue != outputValue) {
            if (output) {
                output->clear();
                output->append(outputValue);
            }
            return false;
        }
        return true;
    }

    void parseBeatGridDataInDirectory(
            QDir dir, muxxx::taglib::FileType fileType) {
        EXPECT_TRUE(dir.exists());
        dir.setFilter(QDir::Files);
        dir.setNameFilters(QStringList() << "*.octet-stream");

        const QFileInfoList fileList = dir.entryInfoList();
        EXPECT_FALSE(fileList.isEmpty());
        for (const QFileInfo& fileInfo : fileList) {
            qDebug() << "--- File:" << fileInfo.fileName();
            QFile file(dir.filePath(fileInfo.fileName()));
            bool openOk = file.open(QIODevice::ReadOnly);
            EXPECT_TRUE(openOk);
            if (!openOk) {
                continue;
            }
            QByteArray data = file.readAll();
            QByteArray actualData;
            if (!parseBeatGridData(data, true, fileType, &actualData)) {
                QFile outfile(file.fileName() + QStringLiteral(".actual"));
                openOk = outfile.open(QIODevice::WriteOnly);
                EXPECT_TRUE(openOk);
                if (!openOk) {
                    continue;
                }
                EXPECT_EQ(actualData.size(), outfile.write(actualData));
            }
        }
    }

    void parseEmptyBeatGridData(muxxx::taglib::FileType fileType) {
        QByteArray inputValue;
        muxxx::SeratoBeatGrid seratoBeatGrid;
        muxxx::SeratoBeatGrid::parse(&seratoBeatGrid, inputValue, fileType);
        QByteArray outputValue = seratoBeatGrid.dump(fileType);
        EXPECT_EQ(inputValue, outputValue);
    }
};

TEST_F(SeratoBeatGridTest, ParseBeatGridDataMP3) {
    parseBeatGridDataInDirectory(
            QDir(MuxxxTest::getOrInitTestDir().filePath(
                    QStringLiteral("serato/data/mp3/beatgrid"))),
            muxxx::taglib::FileType::MPEG);
}

TEST_F(SeratoBeatGridTest, ParseEmptyDataMP3) {
    parseEmptyBeatGridData(muxxx::taglib::FileType::MPEG);
}

TEST_F(SeratoBeatGridTest, ParseBeatGridDataMP4) {
    parseBeatGridDataInDirectory(
            QDir(MuxxxTest::getOrInitTestDir().filePath(
                    QStringLiteral("serato/data/mp4/beatgrid"))),
            muxxx::taglib::FileType::MP4);
}

TEST_F(SeratoBeatGridTest, ParseEmptyDataMP4) {
    parseEmptyBeatGridData(muxxx::taglib::FileType::MP4);
}

TEST_F(SeratoBeatGridTest, ParseBeatGridDataFLAC) {
    parseBeatGridDataInDirectory(QDir(MuxxxTest::getOrInitTestDir().filePath(
                                         "serato/data/flac/beatgrid")),
            muxxx::taglib::FileType::FLAC);
}

TEST_F(SeratoBeatGridTest, ParseEmptyDataFLAC) {
    parseEmptyBeatGridData(muxxx::taglib::FileType::FLAC);
}

TEST_F(SeratoBeatGridTest, SerializeBeatgrid) {
    // Create a const beatgrid at 120 BPM
    constexpr muxxx::Bpm bpm(120.0);
    const auto sampleRate = muxxx::audio::SampleRate(44100);
    EXPECT_EQ(sampleRate.isValid(), true);
    const auto pBeats = muxxx::Beats::fromConstTempo(
            sampleRate, muxxx::audio::kStartFramePos, bpm);
    const auto signalInfo = muxxx::audio::SignalInfo(muxxx::audio::ChannelCount(2), sampleRate);
    const auto duration = muxxx::Duration::fromSeconds<int>(300);

    // Serialize that beatgrid into Serato BeatGrid data and check if it's correct
    muxxx::SeratoBeatGrid seratoBeatGrid;
    seratoBeatGrid.setBeats(pBeats, signalInfo, duration, 0);
    EXPECT_EQ(seratoBeatGrid.nonTerminalMarkers().size(), 0);
    EXPECT_NE(seratoBeatGrid.terminalMarker(), nullptr);
    EXPECT_FLOAT_EQ(seratoBeatGrid.terminalMarker()->bpm(), static_cast<float>(bpm.value()));
}

TEST_F(SeratoBeatGridTest, SerializeBeatMap) {
    // Create a non-const beatmap
    constexpr double timingOffsetMillis = -10;
    constexpr muxxx::Bpm bpm(120);
    const auto sampleRate = muxxx::audio::SampleRate(44100);
    const auto signalInfo = muxxx::audio::SignalInfo(muxxx::audio::ChannelCount(2), sampleRate);
    const auto duration = muxxx::Duration::fromSeconds<int>(300);
    const muxxx::audio::FrameDiff_t framesPerMinute = signalInfo.getSampleRate() * 60;
    const muxxx::audio::FrameDiff_t framesPerBeat = framesPerMinute / bpm.value();
    const muxxx::audio::FrameDiff_t initialFrameOffset = framesPerBeat / 2;

    QVector<muxxx::audio::FramePos> beatPositionsFrames;
    muxxx::audio::FramePos beatPositionFrames = muxxx::audio::FramePos(initialFrameOffset);

    constexpr int kNumBeats120BPM = 4;
    qInfo() << "Step 1: Add" << kNumBeats120BPM << "beats at 100 bpm to the beatgrid";
    for (int i = 0; i < kNumBeats120BPM; i++) {
        beatPositionsFrames.append(beatPositionFrames);
        beatPositionFrames += framesPerBeat;
    }
    ASSERT_EQ(beatPositionsFrames.size(), kNumBeats120BPM);

    // Check the const beatmap
    {
        const auto pBeats = muxxx::Beats::fromBeatPositions(sampleRate, beatPositionsFrames);
        // Check that the first section's BPM is 100
        EXPECT_EQ(pBeats->getBpmAroundPosition(
                          muxxx::audio::FramePos(initialFrameOffset +
                                  framesPerBeat * kNumBeats120BPM / 2),
                          1),
                bpm);

        muxxx::SeratoBeatGrid seratoBeatGrid;
        seratoBeatGrid.setBeats(pBeats, signalInfo, duration, timingOffsetMillis);
        EXPECT_EQ(seratoBeatGrid.nonTerminalMarkers().size(), 0);
        EXPECT_NE(seratoBeatGrid.terminalMarker(), nullptr);
        EXPECT_FLOAT_EQ(seratoBeatGrid.terminalMarker()->bpm(), static_cast<float>(bpm.value()));

        // Check if the beats can be re-imported losslessly
        muxxx::SeratoBeatsImporter beatsImporter(
                seratoBeatGrid.nonTerminalMarkers(),
                seratoBeatGrid.terminalMarker());
        const auto pImportedBeats =
                beatsImporter.importBeatsAndApplyTimingOffset(
                        timingOffsetMillis, signalInfo);
        auto it = pImportedBeats->iteratorFrom(beatPositionsFrames.first() - 1000);
        for (int i = 0; i < beatPositionsFrames.size(); i++) {
            const auto importedPosition = *it;
            EXPECT_NEAR(beatPositionsFrames[i].value(),
                    importedPosition.value(),
                    kEpsilon);
            it++;
        }
        ASSERT_TRUE(*it >= beatPositionsFrames.last() + 1000);
    }

    constexpr int kNumBeats60BPM = 4;
    qInfo() << "Step 2: Add" << kNumBeats60BPM << "beats at 50 bpm to the beatgrid";
    for (int i = 0; i < kNumBeats60BPM; i++) {
        beatPositionsFrames.append(beatPositionFrames);
        beatPositionFrames += framesPerBeat * 2;
    }
    ASSERT_EQ(beatPositionsFrames.size(), kNumBeats120BPM + kNumBeats60BPM);

    {
        const auto pBeats = muxxx::Beats::fromBeatPositions(sampleRate, beatPositionsFrames);
        // Check that the first section'd BPM is 100
        EXPECT_EQ(pBeats->getBpmAroundPosition(
                          muxxx::audio::FramePos(initialFrameOffset +
                                  framesPerBeat * kNumBeats120BPM / 2),
                          1),
                bpm);
        // Check that the second section'd BPM is 50
        EXPECT_EQ(pBeats->getBpmAroundPosition(
                          muxxx::audio::FramePos(initialFrameOffset +
                                  framesPerBeat * kNumBeats120BPM +
                                  framesPerBeat * kNumBeats60BPM / 2),
                          1),
                bpm / 2);

        muxxx::SeratoBeatGrid seratoBeatGrid;
        seratoBeatGrid.setBeats(pBeats, signalInfo, duration, timingOffsetMillis);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers().size(), 2);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers()[0]->beatsTillNextMarker(), kNumBeats120BPM);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers()[1]->beatsTillNextMarker(),
                kNumBeats60BPM - 1);
        EXPECT_NE(seratoBeatGrid.terminalMarker(), nullptr);
        EXPECT_FLOAT_EQ(seratoBeatGrid.terminalMarker()->bpm(),
                static_cast<float>(bpm.value() / 2));

        // Check if the beats can be re-imported losslessly
        muxxx::SeratoBeatsImporter beatsImporter(
                seratoBeatGrid.nonTerminalMarkers(),
                seratoBeatGrid.terminalMarker());
        const auto pImportedBeats =
                beatsImporter.importBeatsAndApplyTimingOffset(
                        timingOffsetMillis, signalInfo);
        auto it = pImportedBeats->iteratorFrom(beatPositionsFrames.first() - 1000);
        for (int i = 0; i < beatPositionsFrames.size(); i++) {
            const auto importedPosition = *it;
            EXPECT_NEAR(beatPositionsFrames[i].value(),
                    importedPosition.value(),
                    kEpsilon);
            it++;
        }
        ASSERT_TRUE(*it >= beatPositionsFrames.last() + 1000);
    }

    qInfo() << "Step 3: Add" << kNumBeats120BPM << "beats at 100 bpm to the beatgrid";
    for (int i = 0; i < kNumBeats120BPM; i++) {
        beatPositionsFrames.append(beatPositionFrames);
        beatPositionFrames += framesPerBeat;
    }
    ASSERT_EQ(beatPositionsFrames.size(), 2 * kNumBeats120BPM + kNumBeats60BPM);

    // Add the last beat
    beatPositionsFrames.append(beatPositionFrames);

    {
        const auto pBeats = muxxx::Beats::fromBeatPositions(sampleRate, beatPositionsFrames);
        // Check that the first section's BPM is 100
        EXPECT_EQ(pBeats->getBpmAroundPosition(
                          muxxx::audio::FramePos(initialFrameOffset +
                                  framesPerBeat * kNumBeats120BPM / 2),
                          1),
                bpm);
        // Check that the second section's BPM is 50
        EXPECT_EQ(pBeats->getBpmAroundPosition(
                          muxxx::audio::FramePos(initialFrameOffset +
                                  framesPerBeat * kNumBeats120BPM +
                                  framesPerBeat * kNumBeats60BPM / 2),
                          1),
                bpm / 2);
        // Check that the third section's BPM is 100
        EXPECT_EQ(pBeats->getBpmAroundPosition(
                          muxxx::audio::FramePos(initialFrameOffset +
                                  framesPerBeat * kNumBeats120BPM * 1.5 +
                                  framesPerBeat * kNumBeats60BPM),
                          1),
                bpm / 2);

        muxxx::SeratoBeatGrid seratoBeatGrid;
        seratoBeatGrid.setBeats(pBeats, signalInfo, duration, timingOffsetMillis);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers().size(), 3);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers()[0]->beatsTillNextMarker(), kNumBeats120BPM);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers()[1]->beatsTillNextMarker(), kNumBeats60BPM);
        ASSERT_EQ(seratoBeatGrid.nonTerminalMarkers()[2]->beatsTillNextMarker(), kNumBeats60BPM);
        EXPECT_NE(seratoBeatGrid.terminalMarker(), nullptr);
        EXPECT_FLOAT_EQ(seratoBeatGrid.terminalMarker()->bpm(), static_cast<float>(bpm.value()));

        // Check if the beats can be re-imported losslessly
        muxxx::SeratoBeatsImporter beatsImporter(
                seratoBeatGrid.nonTerminalMarkers(),
                seratoBeatGrid.terminalMarker());
        const auto pImportedBeats =
                beatsImporter.importBeatsAndApplyTimingOffset(
                        timingOffsetMillis, signalInfo);
        auto it = pImportedBeats->iteratorFrom(beatPositionsFrames.first() - 1000);
        for (int i = 0; i < beatPositionsFrames.size(); i++) {
            const auto importedPosition = *it;
            EXPECT_NEAR(beatPositionsFrames[i].value(),
                    importedPosition.value(),
                    kEpsilon);
            it++;
        }
        ASSERT_TRUE(*it >= beatPositionsFrames.last() + 1000);
    }
}

} // namespace muxxx
