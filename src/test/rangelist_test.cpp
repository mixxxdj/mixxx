#include "util/rangelist.h"

#include <gtest/gtest.h>

#include <QString>
#include <algorithm>

#include "test/muxxxtest.h"

void roundTripTestStr(const QString& in, const QString* out = nullptr) {
    const QString roundTrip = muxxx::stringifyRangeList(muxxx::parseRangeList(in));
    if (out == nullptr) {
        EXPECT_QSTRING_EQ(in, roundTrip);
    } else {
        EXPECT_QSTRING_EQ(*out, roundTrip);
    }
}

void roundTripTestList(const QList<int>& in, const QList<int>* out = nullptr) {
    const QList<int> roundTrip = muxxx::parseRangeList(muxxx::stringifyRangeList(in));
    if (out == nullptr) {
        EXPECT_EQ(in, roundTrip);
    } else {
        EXPECT_EQ(*out, roundTrip);
    }
}

TEST(DisplayIntListTest, ListEmpty) {
    roundTripTestList({});
    roundTripTestStr("");
}

TEST(DisplayIntListTest, smallContinousRangeIsSeparate) {
    const QList<int> list = muxxx::parseRangeList(QStringLiteral("1 - 2"));
    EXPECT_EQ(list, QList({1, 2}));
    EXPECT_QSTRING_EQ("1, 2", muxxx::stringifyRangeList(list));
}

TEST(DisplayIntListTest, whiteSpaceAreIgnored) {
    EXPECT_EQ(QList<int>({1, 2, 3, 4}), muxxx::parseRangeList("   1,2  ,  3, 4"));
}

TEST(DisplayIntListTest, trailingCommaIsIgnored) {
    EXPECT_EQ(QList<int>({1}), muxxx::parseRangeList("1,"));
}
TEST(DisplayIntListTest, largeRangesAreExpanded) {
    EXPECT_EQ(QList<int>({1, 2, 3, 4, 5, 6, 7}), muxxx::parseRangeList("1 - 7"));
}

TEST(DisplayIntListTest, duplicateValuesAreIgnored) {
    EXPECT_EQ(QList<int>({1, 2, 3}), muxxx::parseRangeList("1, 1, 1, 1, 2, 2, 3"));
}

TEST(DisplayIntListTest, resultingListIsSortedAscending) {
    const auto list = muxxx::parseRangeList("4, 2, 3, 1, 6, 5");
    EXPECT_TRUE(std::is_sorted(list.cbegin(), list.cend()));
}
TEST(DisplayIntListTest, consequitiveValuesAreRanges) {
    EXPECT_QSTRING_EQ("1 - 4", muxxx::stringifyRangeList(QList<int>({1, 2, 3, 4})));
}
TEST(DisplayIntListTest, adjacentRangeAndLiteralGetsCollapsed) {
    EXPECT_EQ(QList<int>({1, 2, 3, 4, 5}), muxxx::parseRangeList("1, 2 - 4, 5"));
}
TEST(DisplayIntListTest, overLappingRangesGetUnionized) {
    EXPECT_EQ(QList<int>({1, 2, 3, 4}), muxxx::parseRangeList("1 - 3, 2 - 4"));
}
