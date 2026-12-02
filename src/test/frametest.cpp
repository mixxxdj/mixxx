#include <gtest/gtest.h>

#include <QDebug>

#include "audio/frame.h"
#include "util/fpclassify.h"

class FrameTest : public testing::Test {
};

TEST_F(FrameTest, TestFramePosValid) {
    EXPECT_TRUE(muxxx::audio::FramePos(100).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(2000).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(-1).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(99999).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(-99999).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(128.5).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(135.67).isValid());
    // Denormals
    EXPECT_TRUE(muxxx::audio::FramePos(0.0).isValid());
    EXPECT_TRUE(muxxx::audio::FramePos(std::numeric_limits<double>::min() / 2.0).isValid());
    // If you change the following line, check if it solves #13780,
    // and allows to remove -Wno-nan-infinity-disabled from the clang-tidy call
    EXPECT_FALSE(muxxx::audio::FramePos(util_double_infinity()).isValid());
    // NaN
    EXPECT_FALSE(muxxx::audio::FramePos().isValid());
    EXPECT_FALSE(muxxx::audio::FramePos(std::numeric_limits<double>::quiet_NaN()).isValid());
    EXPECT_FALSE(muxxx::audio::FramePos(std::numeric_limits<double>::signaling_NaN()).isValid());
}

TEST_F(FrameTest, TestFramePosFractional) {
    EXPECT_FALSE(muxxx::audio::FramePos(100).isFractional());
    EXPECT_FALSE(muxxx::audio::FramePos(2000).isFractional());
    EXPECT_FALSE(muxxx::audio::FramePos(0).isFractional());
    EXPECT_FALSE(muxxx::audio::FramePos(-1).isFractional());
    EXPECT_FALSE(muxxx::audio::FramePos(99999).isFractional());
    EXPECT_FALSE(muxxx::audio::FramePos(-99999).isFractional());
    EXPECT_TRUE(muxxx::audio::FramePos(128.5).isFractional());
    EXPECT_TRUE(muxxx::audio::FramePos(135.67).isFractional());
}

TEST_F(FrameTest, TestFramePosEquality) {
    EXPECT_EQ(muxxx::audio::FramePos(0), muxxx::audio::FramePos(0));
    EXPECT_EQ(muxxx::audio::FramePos(-100), muxxx::audio::FramePos(-100));
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100));
    EXPECT_EQ(muxxx::audio::FramePos(50) * 2, muxxx::audio::FramePos(100));

    EXPECT_NE(muxxx::audio::FramePos(100), muxxx::audio::FramePos(200));
    EXPECT_NE(muxxx::audio::FramePos(100), muxxx::audio::FramePos());
    EXPECT_NE(muxxx::audio::FramePos(0), muxxx::audio::FramePos());

    // Check that invalid positions are equal to each other
    EXPECT_EQ(muxxx::audio::FramePos(), muxxx::audio::kInvalidFramePos);
    EXPECT_EQ(muxxx::audio::FramePos(),
            muxxx::audio::FramePos(muxxx::audio::FramePos::kInvalidValue));
    EXPECT_EQ(muxxx::audio::FramePos(),
            muxxx::audio::FramePos(std::numeric_limits<
                    muxxx::audio::FramePos::value_t>::quiet_NaN()));
    // If you change the following 3 tests, check if it solves #13780,
    // and allows to remove -Wno-nan-infinity-disabled from the clang-tidy call
    EXPECT_EQ(muxxx::audio::FramePos(),
            muxxx::audio::FramePos(util_double_infinity()));
    EXPECT_EQ(muxxx::audio::FramePos(),
            muxxx::audio::FramePos(-util_double_infinity()));
    EXPECT_EQ(muxxx::audio::FramePos(std::numeric_limits<
                      muxxx::audio::FramePos::value_t>::quiet_NaN()),
            muxxx::audio::FramePos(util_double_infinity()));
}

TEST_F(FrameTest, LowerFrameBoundary) {
    EXPECT_EQ(muxxx::audio::FramePos(0), muxxx::audio::FramePos(0).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(0), muxxx::audio::FramePos(0.5).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(0), muxxx::audio::FramePos(0.9).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100.1).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100.9).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-100), muxxx::audio::FramePos(-99.9).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-100), muxxx::audio::FramePos(-99.1).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-101), muxxx::audio::FramePos(-100.1).toLowerFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-101), muxxx::audio::FramePos(-100.9).toLowerFrameBoundary());
}

TEST_F(FrameTest, UpperFrameBoundary) {
    EXPECT_EQ(muxxx::audio::FramePos(0), muxxx::audio::FramePos(0).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(1), muxxx::audio::FramePos(0.5).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(1), muxxx::audio::FramePos(0.9).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(101), muxxx::audio::FramePos(100.1).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(101), muxxx::audio::FramePos(100.9).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-99), muxxx::audio::FramePos(-99.9).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-99), muxxx::audio::FramePos(-99.1).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-100), muxxx::audio::FramePos(-100.1).toUpperFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-100), muxxx::audio::FramePos(-100.9).toUpperFrameBoundary());
}

TEST_F(FrameTest, NearestFrameBoundary) {
    EXPECT_EQ(muxxx::audio::FramePos(0), muxxx::audio::FramePos(0).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(1), muxxx::audio::FramePos(0.5).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(1), muxxx::audio::FramePos(0.9).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(100), muxxx::audio::FramePos(100.1).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(101), muxxx::audio::FramePos(100.9).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-100), muxxx::audio::FramePos(-99.9).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-99), muxxx::audio::FramePos(-99.1).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-100),
            muxxx::audio::FramePos(-100.1).toNearestFrameBoundary());
    EXPECT_EQ(muxxx::audio::FramePos(-101),
            muxxx::audio::FramePos(-100.9).toNearestFrameBoundary());
}
