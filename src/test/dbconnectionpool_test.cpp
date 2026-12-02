#include <gtest/gtest.h>

#include "library/dao/settingsdao.h"
#include "test/muxxxdbtest.h"
#include "util/db/dbconnectionpooler.h"

class DbConnectionPoolTest : public MuxxxTest {};

TEST_F(DbConnectionPoolTest, MoveSemantics) {
    muxxx::DbConnectionPooler p1(MuxxxDb(config()).connectionPool());
    ASSERT_TRUE(p1.isPooling());

    // Move construction
    muxxx::DbConnectionPooler p2(std::move(p1));
    EXPECT_FALSE(p1.isPooling());
    EXPECT_TRUE(p2.isPooling());

    // Move assignment
    p1 = std::move(p2);
    EXPECT_TRUE(p1.isPooling());
    EXPECT_FALSE(p2.isPooling());
}
