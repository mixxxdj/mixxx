#include <gtest/gtest.h>
#include <textidentificationframe.h>
#include <tstring.h>

#include <QtDebug>
#include <memory>

#include "track/bpm.h"
#include "track/taglib/trackmetadata.h"
#include "track/taglib/trackmetadata_common.h"

namespace {

class MetadataTest : public testing::Test {
  protected:
    double parseBpm(const QString& inputValue, bool expectedResult, double expectedValue) {
        //qDebug() << "parseBpm" << inputValue << expectedResult << expectedValue;

        bool actualResult;
        const double actualValue = muxxx::Bpm::valueFromString(inputValue, &actualResult);

        EXPECT_EQ(expectedResult, actualResult);
        EXPECT_DOUBLE_EQ(expectedValue, actualValue);

//        if (actualResult) {
//            qDebug() << "BPM:" << inputValue << "->" << muxxx::Bpm::valueToString(actualValue);
//        }

        return actualResult;
    }

    void normalizeBpm(double normalizedValue) {
        // Expected: Re-normalization does not change the value
        // that should already be normalized.
        EXPECT_EQ(normalizedValue, muxxx::Bpm::normalizeValue(normalizedValue));
    }

    void readBPMFromId3(const char* inputValue, double expectedValue) {
        TagLib::ID3v2::Tag tag;
        tag.header()->setMajorVersion(3);
        auto pFrame =
            std::make_unique<TagLib::ID3v2::TextIdentificationFrame>("TBPM", TagLib::String::Latin1);

        pFrame->setText(TagLib::String(inputValue, TagLib::String::UTF8));
        tag.addFrame(pFrame.get());
        // Now that the plain pointer in pFrame is owned and managed by
        // pTag we need to release the ownership to avoid double deletion!
        pFrame.release();

        muxxx::TrackMetadata trackMetadata;
        // Both resetMissingTagMetadata = false/true have the same effect
        constexpr auto resetMissingTagMetadata = false;
        muxxx::taglib::id3v2::importTrackMetadataFromTag(
                &trackMetadata, tag, resetMissingTagMetadata);

        EXPECT_DOUBLE_EQ(expectedValue, trackMetadata.getTrackInfo().getBpm().value());
    }
};

TEST_F(MetadataTest, ParseBpmPrecision) {
    parseBpm("128.1234", true, 128.1234); // 4 fractional digits

    //Test special case where BPM value represents cents of a BPM (like 1240 instead of 124)
    const char* bpmchar[] = {
        "200",
        "600",
        "1256",
        "14525"
    };
    double bpmdouble[] = {
        200.0,
        60.0,
        125.6,
        145.25
    };
    for (size_t i = 0; i < sizeof(bpmchar) / sizeof(bpmchar[0]); ++i) {
        readBPMFromId3(bpmchar[i], bpmdouble[i]);
    }
}

TEST_F(MetadataTest, ParseBpmValidRange) {
    for (int bpm100 = int(muxxx::Bpm::kValueMin) * 100; muxxx::Bpm::kValueMax * 100 >= bpm100; ++bpm100) {
        const double expectedValue = bpm100 / 100.0;
        const QString inputValues[] = {
                QString("%1").arg(expectedValue),
                QString("  %1 ").arg(expectedValue),
        };
        for (size_t i = 0; i < sizeof(inputValues) / sizeof(inputValues[0]); ++i) {
            parseBpm(inputValues[i], true, expectedValue);
        }
    }
}

TEST_F(MetadataTest, ParseBpmInvalid) {
    parseBpm("", false, muxxx::Bpm::kValueUndefined);
    parseBpm("abcde", false, muxxx::Bpm::kValueUndefined);
    parseBpm("0 dBA", false, muxxx::Bpm::kValueUndefined);
}

TEST_F(MetadataTest, NormalizeBpm) {
    normalizeBpm(muxxx::Bpm::kValueUndefined);
    normalizeBpm(muxxx::Bpm::kValueMin);
    normalizeBpm(muxxx::Bpm::kValueMin - 1.0);
    normalizeBpm(muxxx::Bpm::kValueMin + 1.0);
    normalizeBpm(-muxxx::Bpm::kValueMin);
    normalizeBpm(muxxx::Bpm::kValueMax);
    normalizeBpm(muxxx::Bpm::kValueMax - 1.0);
    normalizeBpm(muxxx::Bpm::kValueMax + 1.0);
    normalizeBpm(-muxxx::Bpm::kValueMax);
}

TEST_F(MetadataTest, ID3v2Year) {
    const char* kYears[] = {
            " 1987  ",
            " 2001-01-01",
            "1997-12", // yyyy-MM
            "1977-W43", // year + week
            "2002 -12 - 31 ",
            "2015 -02 - 04T 18:43",
            "2015 -02 - 04  18:43",
            "2015 -02 - 04  18:43 followed by arbitrary text"
    };
    // Only ID3v2.3.0 and ID3v2.4.0 are supported for writing
    for (int majorVersion = 3; 4 >= majorVersion; ++majorVersion) {
        qDebug() << "majorVersion" << majorVersion;
        for (size_t i = 0; i < sizeof(kYears) / sizeof(kYears[0]); ++i) {
            const QString year(kYears[i]);
            TagLib::ID3v2::Tag tag;
            tag.header()->setMajorVersion(majorVersion);
            {
                muxxx::TrackMetadata trackMetadata;
                trackMetadata.refTrackInfo().setYear(year);
                muxxx::taglib::id3v2::exportTrackMetadataIntoTag(&tag, trackMetadata);
            }
            muxxx::TrackMetadata trackMetadata;
            // Both resetMissingTagMetadata = false/true have the same effect
            constexpr auto resetMissingTagMetadata = false;
            muxxx::taglib::id3v2::importTrackMetadataFromTag(
                    &trackMetadata, tag, resetMissingTagMetadata);
            if (4 > majorVersion) {
                // ID3v2.3.0: parsed + formatted
                const QString actualYear(trackMetadata.getTrackInfo().getYear());
                const QDate expectedDate(muxxx::TrackMetadata::parseDate(year));
                if (expectedDate.isValid()) {
                    // Only the date part can be stored in an ID3v2.3.0 tag
                    EXPECT_EQ(muxxx::TrackMetadata::formatDate(expectedDate), actualYear);
                } else {
                    // numeric year (without month/day)
                    EXPECT_EQ(muxxx::TrackMetadata::reformatYear(year), actualYear);
                }
            } else {
                // ID3v2.4.0: currently unverified/unmodified
                EXPECT_EQ(year, trackMetadata.getTrackInfo().getYear());
            }
        }
    }
}

TEST_F(MetadataTest, CalendarYear) {
    // Parsing
    EXPECT_EQ(2014, muxxx::TrackMetadata::parseCalendarYear("2014-04-29T07:00:00Z"));
    EXPECT_EQ(2014, muxxx::TrackMetadata::parseCalendarYear("2014-04-29"));
    EXPECT_EQ(2014, muxxx::TrackMetadata::parseCalendarYear("2014"));
    EXPECT_EQ(2015, muxxx::TrackMetadata::parseCalendarYear("2015-02"));
    EXPECT_EQ(1997, muxxx::TrackMetadata::parseCalendarYear("1997-W43"));
    EXPECT_EQ(1, muxxx::TrackMetadata::parseCalendarYear("1"));
    EXPECT_EQ(muxxx::TrackMetadata::kCalendarYearInvalid, muxxx::TrackMetadata::parseCalendarYear("0"));
    EXPECT_EQ(muxxx::TrackMetadata::kCalendarYearInvalid, muxxx::TrackMetadata::parseCalendarYear("-1"));
    EXPECT_EQ(muxxx::TrackMetadata::kCalendarYearInvalid, muxxx::TrackMetadata::parseCalendarYear("year"));

    // Formatting
    EXPECT_EQ("2014", muxxx::TrackMetadata::formatCalendarYear("2014-04-29T07:00:00Z"));
    EXPECT_EQ("2014", muxxx::TrackMetadata::formatCalendarYear("2014-04-29"));
    EXPECT_EQ("2014", muxxx::TrackMetadata::formatCalendarYear("2014"));
    EXPECT_EQ("2015", muxxx::TrackMetadata::formatCalendarYear("2015-02"));
    EXPECT_EQ("1997", muxxx::TrackMetadata::formatCalendarYear("1997-W43"));
    EXPECT_EQ("", muxxx::TrackMetadata::formatCalendarYear("0"));
    EXPECT_EQ("", muxxx::TrackMetadata::formatCalendarYear("-1"));
    EXPECT_EQ("", muxxx::TrackMetadata::formatCalendarYear("year"));
}

}  // namespace
