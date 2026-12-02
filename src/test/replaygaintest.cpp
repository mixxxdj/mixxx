#include <gtest/gtest.h>

#include <QtDebug>

#include "test/mockedenginebackendtest.h"
#include "track/replaygain.h"

namespace {

class ReplayGainTest : public testing::Test {
  protected:
    double ratioFromString(const QString& inputValue, bool expectedResult, double expectedValue) {
        //qDebug() << "ratioFromString" << inputValue << expectedResult << expectedValue;

        bool actualResult;
        const double actualValue = muxxx::ReplayGain::ratioFromString(inputValue, &actualResult);

        EXPECT_EQ(expectedResult, actualResult);
        EXPECT_NEAR(expectedValue, actualValue, 0.005);

        return actualResult;
    }

    void normalizeRatio(double expectedResult) {
        const double actualResult = muxxx::ReplayGain::normalizeRatio(expectedResult);
        if (muxxx::ReplayGain::isValidRatio(expectedResult)) {
            EXPECT_EQ(expectedResult, actualResult);
        } else {
            EXPECT_EQ(muxxx::ReplayGain::kRatioUndefined, actualResult);
        }
    }

    CSAMPLE peakFromString(const QString& inputValue, bool expectedResult, CSAMPLE expectedValue) {
        //qDebug() << "peakFromString" << inputValue << expectedResult << expectedValue;

        bool actualResult;
        const CSAMPLE actualValue = muxxx::ReplayGain::peakFromString(inputValue, &actualResult);

        EXPECT_EQ(expectedResult, actualResult);
        EXPECT_FLOAT_EQ(expectedValue, actualValue);

        return actualResult;
    }

    void normalizePeak(CSAMPLE expectedResult) {
        const CSAMPLE actualResult = muxxx::ReplayGain::normalizePeak(expectedResult);
        if (muxxx::ReplayGain::isValidPeak(expectedResult)) {
            EXPECT_EQ(expectedResult, actualResult);
        } else {
            EXPECT_EQ(muxxx::ReplayGain::kPeakUndefined, actualResult);
        }
    }
};

TEST_F(ReplayGainTest, hasRatio) {
    muxxx::ReplayGain replayGain;
    EXPECT_FALSE(replayGain.hasRatio());
    replayGain.setRatio(muxxx::ReplayGain::kRatioUndefined);
    EXPECT_FALSE(replayGain.hasRatio());
    replayGain.setRatio(muxxx::ReplayGain::kRatioMin); // exclusive
    EXPECT_FALSE(replayGain.hasRatio());
    replayGain.setRatio(muxxx::ReplayGain::kRatio0dB);
    EXPECT_TRUE(replayGain.hasRatio());
    replayGain.resetRatio();
    EXPECT_FALSE(replayGain.hasRatio());
}

TEST_F(ReplayGainTest, hasPeak) {
    muxxx::ReplayGain replayGain;
    EXPECT_FALSE(replayGain.hasPeak());
    replayGain.setPeak(muxxx::ReplayGain::kPeakUndefined);
    EXPECT_FALSE(replayGain.hasPeak());
    replayGain.setPeak(muxxx::ReplayGain::kPeakMin);
    EXPECT_TRUE(replayGain.hasPeak());
    replayGain.setPeak(muxxx::ReplayGain::kPeakClip);
    EXPECT_TRUE(replayGain.hasPeak());
    replayGain.resetPeak();
    EXPECT_FALSE(replayGain.hasPeak());
}

TEST_F(ReplayGainTest, RatioFromString0dB) {
    ratioFromString("0 dB", true, muxxx::ReplayGain::kRatio0dB);
    ratioFromString("0.0dB", true, muxxx::ReplayGain::kRatio0dB);
    ratioFromString("0 DB", true, muxxx::ReplayGain::kRatio0dB);
    ratioFromString("-0 Db", true, muxxx::ReplayGain::kRatio0dB);
    ratioFromString("+0db", true, muxxx::ReplayGain::kRatio0dB);
}

TEST_F(ReplayGainTest, RatioFromStringValidRange) {
    for (int replayGainDb = -100; 100 >= replayGainDb; ++replayGainDb) {
        const QString inputValues[] = {
                QString("%1 ").arg(replayGainDb),
                QString("  %1dB ").arg(replayGainDb),
                QString("  %1 DB ").arg(replayGainDb),
                QString("  %1db ").arg(replayGainDb)
        };
        const auto expectedValue = static_cast<float>(db2ratio(static_cast<double>(replayGainDb)));
        for (size_t i = 0; i < sizeof(inputValues) / sizeof(inputValues[0]); ++i) {
            ratioFromString(inputValues[i], true, expectedValue);
            if (0 <= replayGainDb) {
                ratioFromString(QString("  + ") + inputValues[i], true, expectedValue);
            }
        }
    }
}

TEST_F(ReplayGainTest, RatioFromStringInvalid) {
    ratioFromString("", false, muxxx::ReplayGain::kRatioUndefined);
    ratioFromString("abcde", false, muxxx::ReplayGain::kRatioUndefined);
    ratioFromString("0 dBA", false, muxxx::ReplayGain::kRatioUndefined);
    ratioFromString("--2 dB", false, muxxx::ReplayGain::kRatioUndefined);
    ratioFromString("+-2 dB", false, muxxx::ReplayGain::kRatioUndefined);
    ratioFromString("-+2 dB", false, muxxx::ReplayGain::kRatioUndefined);
    ratioFromString("++2 dB", false, muxxx::ReplayGain::kRatioUndefined);
}

TEST_F(ReplayGainTest, NormalizeRatio) {
    normalizeRatio(muxxx::ReplayGain::kRatioUndefined);
    normalizeRatio(muxxx::ReplayGain::kRatioMin);
    normalizeRatio(-muxxx::ReplayGain::kRatioMin);
    normalizeRatio(muxxx::ReplayGain::kRatio0dB);
    normalizeRatio(-muxxx::ReplayGain::kRatio0dB);
}

TEST_F(ReplayGainTest, PeakFromStringValid) {
    peakFromString("0", true, muxxx::ReplayGain::kPeakMin);
    peakFromString("+0", true, muxxx::ReplayGain::kPeakMin);
    peakFromString("-0", true, muxxx::ReplayGain::kPeakMin);
    peakFromString("0.0", true, muxxx::ReplayGain::kPeakMin);
    peakFromString("+0.0", true, muxxx::ReplayGain::kPeakMin);
    peakFromString("-0.0", true, muxxx::ReplayGain::kPeakMin);
    peakFromString("1", true, muxxx::ReplayGain::kPeakClip);
    peakFromString("+1", true, muxxx::ReplayGain::kPeakClip);
    peakFromString("1.0", true, muxxx::ReplayGain::kPeakClip);
    peakFromString("+1.0", true, muxxx::ReplayGain::kPeakClip);
    peakFromString("  0.12345  ", true, 0.12345f);
    peakFromString("  1.2345", true, 1.2345f);
}

TEST_F(ReplayGainTest, PeakFromStringInvalid) {
    peakFromString("", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("-1", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("-0.12345", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("--1.0", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("+-1.0", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("-+1.0", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("++1.0", false, muxxx::ReplayGain::kPeakUndefined);
    peakFromString("+abcde", false, muxxx::ReplayGain::kPeakUndefined);
}

TEST_F(ReplayGainTest, NormalizePeak) {
    normalizePeak(muxxx::ReplayGain::kPeakUndefined);
    normalizePeak(muxxx::ReplayGain::kPeakMin);
    normalizePeak(-muxxx::ReplayGain::kPeakMin);
    normalizePeak(muxxx::ReplayGain::kPeakClip);
    normalizePeak(-muxxx::ReplayGain::kPeakClip);
    normalizePeak(muxxx::ReplayGain::kPeakClip + muxxx::ReplayGain::kPeakClip);
}

class AdjustReplayGainTest : public MockedEngineBackendTest {};

TEST_F(AdjustReplayGainTest, AdjustReplayGainUpdatesPregain) {
    const QString kTrackLocationTest = getTestDir().filePath(QStringLiteral("sine-30.wav"));
    TrackPointer pTrack(Track::newTemporary(kTrackLocationTest));

    // Load the same track in decks 1 and 2 so we can see that the pregain is adjusted on both
    // decks.
    ASSERT_TRUE(loadTrack(m_pMixerDeck1.get(), pTrack));
    ASSERT_TRUE(loadTrack(m_pMixerDeck2.get(), pTrack));

    // Initialize fake track replaygain so it's not zero.
    muxxx::ReplayGain replayGain;
    replayGain.setRatio(1.0);
    pTrack->setReplayGain(replayGain);
    // Because of this artificial process we have to manually set the replaygain CO for the second
    // deck.
    m_pMixerDeck2->slotSetReplayGain(replayGain);

    ControlObject::getControl(ConfigKey(m_sGroup1, "pregain"))->set(1.2);
    ControlObject::getControl(ConfigKey(m_sGroup1, "update_replaygain_from_pregain"))->set(1.0);

    // The pregain value is folded into the replaygain value, and pregains is reset
    // for the deck where the adjust control was triggered so that the audible volume
    // of the track does not change.
    // Pregain should not change on other decks with this track loaded.
    EXPECT_DOUBLE_EQ(1.0, ControlObject::getControl(ConfigKey(m_sGroup1, "pregain"))->get());
    EXPECT_DOUBLE_EQ(1.0, ControlObject::getControl(ConfigKey(m_sGroup2, "pregain"))->get());
    EXPECT_DOUBLE_EQ(1.2, ControlObject::getControl(ConfigKey(m_sGroup1, "replaygain"))->get());
    EXPECT_DOUBLE_EQ(1.2, ControlObject::getControl(ConfigKey(m_sGroup2, "replaygain"))->get());
    EXPECT_DOUBLE_EQ(1.2, pTrack->getReplayGain().getRatio());
}

} // anonymous namespace
