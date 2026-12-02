#include "util/cache.h"

#include <gtest/gtest.h>

#include <QtDebug>

namespace {

class CacheTest : public testing::Test {
};

TEST_F(CacheTest, InvalidCacheKey) {
    EXPECT_FALSE(muxxx::isValidCacheKey(
            muxxx::invalidCacheKey()));
}

TEST_F(CacheTest, InvalidCacheKeyEmptyByteArray) {
    EXPECT_FALSE(muxxx::isValidCacheKey(
            muxxx::cacheKeyFromMessageDigest(QByteArray())));
    EXPECT_FALSE(muxxx::isValidCacheKey(
            muxxx::cacheKeyFromMessageDigest("")));
    EXPECT_FALSE(muxxx::isValidCacheKey(
            muxxx::cacheKeyFromMessageDigest("\0")));
}

TEST_F(CacheTest, ValidCacheKey) {
    EXPECT_TRUE(muxxx::isValidCacheKey(
            muxxx::cacheKeyFromMessageDigest(QByteArrayLiteral("test"))));
}

TEST_F(CacheTest, ValidCacheKeySingleZeroAscii) {
    EXPECT_TRUE(muxxx::isValidCacheKey(
            muxxx::cacheKeyFromMessageDigest(QByteArray("0"))));
}

TEST_F(CacheTest, ValidCacheKeySingleZeroByte) {
    EXPECT_TRUE(muxxx::isValidCacheKey(
            muxxx::cacheKeyFromMessageDigest(QByteArray("\0", 1))));
}

} // anonymous namespace
