#include <gtest/gtest.h>

#include <QDir>
#include <QFile>

#include "test/muxxxtest.h"
#include "track/serato/tags.h"
#include "util/color/predefinedcolorpalettes.h"

namespace {

bool dumpToFile(const QString& filename, const QByteArray& data) {
    QFile outfile(filename);
    const bool openOk = outfile.open(QIODevice::WriteOnly);
    if (!openOk) {
        return false;
    }
    return data.size() == outfile.write(data);
}

} // namespace

class SeratoTagsTest : public testing::Test {
  protected:
    void trackColorRoundtrip(const muxxx::RgbColor::optional_t& displayedColor) {
        muxxx::SeratoStoredTrackColor storedColor =
                muxxx::SeratoStoredTrackColor::fromDisplayedColor(displayedColor);
        muxxx::RgbColor::optional_t actualDisplayedColor = storedColor.toDisplayedColor();
        EXPECT_EQ(displayedColor, actualDisplayedColor);
    }
    void trackColorRoundtripWithKnownStoredColor(
            const muxxx::RgbColor::optional_t& displayedColor,
            muxxx::SeratoStoredTrackColor storedColor) {
        muxxx::SeratoStoredTrackColor actualStoredColor =
                muxxx::SeratoStoredTrackColor::fromDisplayedColor(displayedColor);
        EXPECT_EQ(actualStoredColor, storedColor);

        muxxx::RgbColor::optional_t actualDisplayedColor =
                storedColor.toDisplayedColor();
        EXPECT_EQ(displayedColor, actualDisplayedColor);
    }
};

TEST_F(SeratoTagsTest, TrackColorConversionRoundtripWithKnownStoredColor) {
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x993399), muxxx::SeratoStoredTrackColor(0xFF99FF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x993377), muxxx::SeratoStoredTrackColor(0xFF99DD));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x993355), muxxx::SeratoStoredTrackColor(0xFF99BB));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x993333), muxxx::SeratoStoredTrackColor(0xFF9999));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x995533), muxxx::SeratoStoredTrackColor(0xFFBB99));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x997733), muxxx::SeratoStoredTrackColor(0xFFDD99));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x999933), muxxx::SeratoStoredTrackColor(0xFFFF99));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x779933), muxxx::SeratoStoredTrackColor(0xDDFF99));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x559933), muxxx::SeratoStoredTrackColor(0xBBFF99));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x339933), muxxx::SeratoStoredTrackColor(0x99FF99));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x339955), muxxx::SeratoStoredTrackColor(0x99FFBB));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x339977), muxxx::SeratoStoredTrackColor(0x99FFDD));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x339999), muxxx::SeratoStoredTrackColor(0x99FFFF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x337799), muxxx::SeratoStoredTrackColor(0x99DDFF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x335599), muxxx::SeratoStoredTrackColor(0x99BBFF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x333399), muxxx::SeratoStoredTrackColor(0x9999FF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x553399), muxxx::SeratoStoredTrackColor(0xBB99FF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x773399), muxxx::SeratoStoredTrackColor(0xDD99FF));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x333333), muxxx::SeratoStoredTrackColor(0x000000));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x555555), muxxx::SeratoStoredTrackColor(0xBBBBBB));
    trackColorRoundtripWithKnownStoredColor(
            muxxx::RgbColor::optional(0x090909), muxxx::SeratoStoredTrackColor(0x999999));
    trackColorRoundtripWithKnownStoredColor(
            std::nullopt, muxxx::SeratoStoredTrackColor(0xFFFFFF));
}

TEST_F(SeratoTagsTest, TrackColorConversionRoundtrip) {
    trackColorRoundtrip(muxxx::RgbColor::optional(0xFF0000));
    trackColorRoundtrip(muxxx::RgbColor::optional(0x00FF00));
    trackColorRoundtrip(muxxx::RgbColor::optional(0x0000FF));
    trackColorRoundtrip(muxxx::RgbColor::optional(0xFFFF00));
    trackColorRoundtrip(muxxx::RgbColor::optional(0x00FFFF));
    trackColorRoundtrip(muxxx::RgbColor::optional(0xFF00FF));
    trackColorRoundtrip(muxxx::RgbColor::optional(0xFFFFFF));
    trackColorRoundtrip(muxxx::RgbColor::optional(0x000000));
}

TEST_F(SeratoTagsTest, SetTrackColor) {
    muxxx::SeratoTags seratoTags;
    EXPECT_EQ(seratoTags.getTrackColor(), std::nullopt);

    constexpr muxxx::RgbColor color1(0xFF8800);
    seratoTags.setTrackColor(color1);
    EXPECT_EQ(seratoTags.getTrackColor(), color1);

    constexpr muxxx::RgbColor color2(0x123456);
    seratoTags.setTrackColor(color2);
    EXPECT_EQ(seratoTags.getTrackColor(), color2);
}

TEST_F(SeratoTagsTest, SetBpmLocked) {
    muxxx::SeratoTags seratoTags;
    EXPECT_EQ(seratoTags.isBpmLocked(), false);

    seratoTags.setBpmLocked(true);
    EXPECT_EQ(seratoTags.isBpmLocked(), true);

    seratoTags.setBpmLocked(false);
    EXPECT_EQ(seratoTags.isBpmLocked(), false);
}

TEST_F(SeratoTagsTest, SetCueInfos) {
    muxxx::SeratoTags seratoTags;
    EXPECT_TRUE(seratoTags.getCueInfos().isEmpty());

    // To be able to compare the whole list easily, the reference CueInfo list
    // needs to be in a specific order:
    //
    //    0. Cue 0
    //    2. Cue 2
    //    3. Cue 3
    //    7. Cue 7
    //    8. Loop 1
    //   14. Loop 9
    const QList<muxxx::CueInfo> cueInfos = {
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    0,
                    std::nullopt,
                    0,
                    QString(),
                    muxxx::RgbColor(0xFF0000)),
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    1337,
                    std::nullopt,
                    2,
                    QStringLiteral("Hello World!"),
                    muxxx::RgbColor(0x123456)),
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    2500,
                    std::nullopt,
                    3,
                    QStringLiteral("Foo"),
                    muxxx::RgbColor(0x123456)),
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    100,
                    std::nullopt,
                    7,
                    QStringLiteral("Bar"),
                    muxxx::RgbColor(0x123456)),
            muxxx::CueInfo(muxxx::CueType::Loop,
                    1000,
                    2000,
                    8,
                    QString(),
                    std::nullopt),
            muxxx::CueInfo(muxxx::CueType::Loop,
                    4000,
                    2000,
                    11,
                    QStringLiteral("Some Loop"),
                    std::nullopt),
    };

    seratoTags.setCueInfos(cueInfos);
    EXPECT_EQ(seratoTags.getCueInfos().size(), cueInfos.size());
    EXPECT_EQ(seratoTags.getCueInfos(), cueInfos);
}

TEST_F(SeratoTagsTest, SetIncompatibleCueInfos) {
    muxxx::SeratoTags seratoTags;
    EXPECT_TRUE(seratoTags.getCueInfos().isEmpty());

    // These are invalid entries or entries not expressible in Serato
    const QList<muxxx::CueInfo> cueInfos = {
            // Invalid Loop Index
            muxxx::CueInfo(muxxx::CueType::Loop,
                    4444,
                    5555,
                    -2,
                    QStringLiteral("Hello World!"),
                    muxxx::RgbColor(0x123456)),
            // Invalid HotCue Index
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    100,
                    std::nullopt,
                    -1,
                    QStringLiteral("Bar"),
                    muxxx::RgbColor(0x123456)),
            // Hotcue without a start position
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    std::nullopt,
                    std::nullopt,
                    0,
                    QString(),
                    muxxx::RgbColor(0xFF0000)),
            // Incompatible cue type
            muxxx::CueInfo(muxxx::CueType::MainCue,
                    100,
                    std::nullopt,
                    -1,
                    QStringLiteral("Bar"),
                    muxxx::RgbColor(0x123456)),
            // Loop at in the HotCue bank
            muxxx::CueInfo(muxxx::CueType::Loop,
                    1337,
                    2222,
                    2,
                    QStringLiteral("Hello World!"),
                    muxxx::RgbColor(0x123456)),
            // HotCue in the Loop bank
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    2500,
                    std::nullopt,
                    8,
                    QStringLiteral("Foo"),
                    muxxx::RgbColor(0x123456)),
            // Hotcue with out of range Index
            muxxx::CueInfo(muxxx::CueType::Loop,
                    4000,
                    2000,
                    16,
                    QStringLiteral("Some Loop"),
                    std::nullopt),
            // Hotcue with out of range Index
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    100,
                    std::nullopt,
                    17,
                    QStringLiteral("Bar"),
                    muxxx::RgbColor(0x123456)),
            // Hotcue without an index
            muxxx::CueInfo(muxxx::CueType::HotCue,
                    1,
                    std::nullopt,
                    std::nullopt,
                    QString(),
                    muxxx::RgbColor(0xFF0000)),
    };

    seratoTags.setCueInfos(cueInfos);
    EXPECT_EQ(seratoTags.getCueInfos().size(), 0);
}

TEST_F(SeratoTagsTest, CueColorConversionRoundtrip) {
    for (const auto color : muxxx::PredefinedColorPalettes::
                    kSeratoTrackMetadataHotcueColorPalette) {
        const auto displayedColor = muxxx::SeratoStoredHotcueColor(color).toDisplayedColor();
        const auto storedColor = muxxx::SeratoStoredHotcueColor::fromDisplayedColor(displayedColor);
        EXPECT_EQ(color, storedColor.toQRgb());
    }

    for (const auto color : muxxx::PredefinedColorPalettes::kSeratoDJProHotcueColorPalette) {
        const auto storedColor = muxxx::SeratoStoredHotcueColor::fromDisplayedColor(color);
        const auto displayedColor = storedColor.toDisplayedColor();
        EXPECT_EQ(color, displayedColor);
    }
}

TEST_F(SeratoTagsTest, MarkersParseDumpRoundtrip) {
    const auto filetype = muxxx::taglib::FileType::MPEG;
    QDir dir(MuxxxTest::getOrInitTestDir().filePath(QStringLiteral("/serato/data/mp3/markers_/")));
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << "*.octet-stream");
    const QFileInfoList fileList = dir.entryInfoList();
    for (const QFileInfo& fileInfo : fileList) {
        muxxx::SeratoTags seratoTags;
        EXPECT_TRUE(seratoTags.getCueInfos().isEmpty());

        auto file = QFile(fileInfo.filePath());
        const bool openOk = file.open(QIODevice::ReadOnly);
        EXPECT_TRUE(openOk);
        const QByteArray inputData = file.readAll();
        const bool parseOk = seratoTags.parseMarkers(inputData, filetype);
        EXPECT_TRUE(parseOk);

        const auto trackColor = seratoTags.getTrackColor();
        const auto cueInfos = seratoTags.getCueInfos();
        if (trackColor) {
            seratoTags.setTrackColor(*trackColor);
        }
        seratoTags.setCueInfos(cueInfos);

        const QByteArray outputData = seratoTags.dumpMarkers(filetype);
        EXPECT_EQ(inputData, outputData);
        if (inputData != outputData) {
            qWarning() << "parsed" << cueInfos;
            EXPECT_TRUE(dumpToFile(
                    file.fileName() + QStringLiteral(".seratotagstest.actual"),
                    outputData));
        }
    }
}

TEST_F(SeratoTagsTest, Markers2RoundTrip) {
    const auto filetype = muxxx::taglib::FileType::MPEG;
    QDir dir(MuxxxTest::getOrInitTestDir().filePath(QStringLiteral("serato/data/mp3/markers2/")));
    dir.setFilter(QDir::Files);
    dir.setNameFilters(QStringList() << "*.octet-stream");
    const QFileInfoList fileList = dir.entryInfoList();
    for (const QFileInfo& fileInfo : fileList) {
        muxxx::SeratoTags seratoTags;
        EXPECT_TRUE(seratoTags.getCueInfos().isEmpty());

        auto file = QFile(fileInfo.filePath());
        const bool openOk = file.open(QIODevice::ReadOnly);
        EXPECT_TRUE(openOk);
        const QByteArray inputData = file.readAll();
        const bool parseOk = seratoTags.parseMarkers2(inputData, filetype);
        EXPECT_TRUE(parseOk);

        const auto bpmLocked = seratoTags.isBpmLocked();
        const auto trackColor = seratoTags.getTrackColor();
        const auto cueInfos = seratoTags.getCueInfos();
        seratoTags.setBpmLocked(bpmLocked);
        if (trackColor) {
            seratoTags.setTrackColor(*trackColor);
        }
        seratoTags.setCueInfos(cueInfos);

        const QByteArray outputData = seratoTags.dumpMarkers2(filetype);
        EXPECT_EQ(inputData, outputData);
        if (inputData != outputData) {
            qWarning() << "parsed" << cueInfos;
            EXPECT_TRUE(dumpToFile(
                    file.fileName() + QStringLiteral(".seratotagstest.actual"),
                    outputData));
        }
    }
}
