#include <gtest/gtest.h>

#include <QDebug>

#include "track/bpm.h"

class BpmTest : public testing::Test {
};

TEST_F(BpmTest, defaultCtor) {
    EXPECT_EQ(muxxx::Bpm{muxxx::Bpm::kValueUndefined}, muxxx::Bpm{});
}

TEST_F(BpmTest, isValid) {
    EXPECT_FALSE(muxxx::Bpm{muxxx::Bpm::kValueUndefined}.isValid());
    EXPECT_FALSE(muxxx::Bpm{muxxx::Bpm::kValueMin}.isValid());
    EXPECT_FALSE(muxxx::Bpm{-muxxx::Bpm::kValueMin}.isValid());
    EXPECT_FALSE(muxxx::Bpm{muxxx::Bpm::kValueMin - 0.001}.isValid());
    EXPECT_TRUE(muxxx::Bpm{muxxx::Bpm::kValueMin + 0.001}.isValid());
    EXPECT_TRUE(muxxx::Bpm{muxxx::Bpm::kValueMax}.isValid());
    EXPECT_FALSE(muxxx::Bpm{-muxxx::Bpm::kValueMax}.isValid());
    EXPECT_TRUE(muxxx::Bpm{muxxx::Bpm::kValueMax - 0.001}.isValid());
    // The upper bound is only a soft-limit!
    EXPECT_TRUE(muxxx::Bpm{muxxx::Bpm::kValueMax + 0.001}.isValid());
    EXPECT_TRUE(muxxx::Bpm{123.45}.isValid());
    EXPECT_FALSE(muxxx::Bpm{-123.45}.isValid());
}

TEST_F(BpmTest, value) {
    EXPECT_DOUBLE_EQ(123.45, muxxx::Bpm{123.45}.value());
    EXPECT_DOUBLE_EQ(muxxx::Bpm::kValueMin + 0.001,
            muxxx::Bpm{muxxx::Bpm::kValueMin + 0.001}.value());
    // The upper bound is only a soft-limit!
    EXPECT_DOUBLE_EQ(muxxx::Bpm::kValueMax + 0.001,
            muxxx::Bpm{muxxx::Bpm::kValueMax + 0.001}.value());
}

TEST_F(BpmTest, valueOr) {
    EXPECT_DOUBLE_EQ(123.45, muxxx::Bpm{123.45}.valueOr(-1.0));
    EXPECT_EQ(-1.0, muxxx::Bpm{-123.45}.valueOr(-1.0));
    EXPECT_EQ(123.45, muxxx::Bpm{}.valueOr(123.45));
    EXPECT_EQ(muxxx::Bpm::kValueUndefined,
            muxxx::Bpm{muxxx::Bpm::kValueMin}.valueOr(
                    muxxx::Bpm::kValueUndefined));
    EXPECT_DOUBLE_EQ(muxxx::Bpm::kValueMin + 0.001,
            muxxx::Bpm{muxxx::Bpm::kValueMin + 0.001}.value());
    EXPECT_EQ(muxxx::Bpm::kValueMax, muxxx::Bpm{muxxx::Bpm::kValueMax}.valueOr(100.0));
    // The upper bound is only a soft-limit!
    EXPECT_DOUBLE_EQ(muxxx::Bpm::kValueMax + 0.001,
            muxxx::Bpm{muxxx::Bpm::kValueMax + 0.001}.valueOr(muxxx::Bpm::kValueMax));
}

TEST_F(BpmTest, TestBpmComparisonOperators) {
    EXPECT_EQ(muxxx::Bpm(120), muxxx::Bpm(120));
    EXPECT_EQ(muxxx::Bpm(120), muxxx::Bpm(60) * 2);
    EXPECT_EQ(muxxx::Bpm(120), muxxx::Bpm(240) / 2);

    EXPECT_LT(muxxx::Bpm(120.0), muxxx::Bpm(130.0));
    EXPECT_LE(muxxx::Bpm(120.0), muxxx::Bpm(130.0));
    EXPECT_LE(muxxx::Bpm(120.0), muxxx::Bpm(120.0));

    EXPECT_GT(muxxx::Bpm(130.0), muxxx::Bpm(120.0));
    EXPECT_GE(muxxx::Bpm(130.0), muxxx::Bpm(120.0));
    EXPECT_GE(muxxx::Bpm(130.0), muxxx::Bpm(130.0));

    // Verify that invalid values are equal to each other, regardless of their
    // actual value.
    EXPECT_EQ(muxxx::Bpm(muxxx::Bpm::kValueUndefined), muxxx::Bpm());
    EXPECT_EQ(muxxx::Bpm(0.0), muxxx::Bpm());
    EXPECT_EQ(muxxx::Bpm(-120.0), muxxx::Bpm());
    EXPECT_EQ(muxxx::Bpm(-120.0), muxxx::Bpm(0.0));
    EXPECT_EQ(muxxx::Bpm(-120.0), muxxx::Bpm(-100.0));

    // Here, both values are invalid and therefore equal, so both <= and >= returns true.
    EXPECT_LE(muxxx::Bpm(-120.0), muxxx::Bpm(-100.0));
    EXPECT_GE(muxxx::Bpm(-120.0), muxxx::Bpm(-100.0));

    // Verify that valid and invalid values are not equal
    EXPECT_NE(muxxx::Bpm(120.0), muxxx::Bpm());
    EXPECT_NE(muxxx::Bpm(120.0), muxxx::Bpm(-120.0));
}
