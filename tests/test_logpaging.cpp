#include "../model/logpaging.h"

#include <gtest/gtest.h>

// 日志表格的分页条数由调用方传入，0 条、整除、余数、非法 pageSize
// 都会直接影响「第 x/y 页」和 SQL OFFSET，因此把这些边界钉住。

TEST(LogPagingTest, DefaultPageSizeIsTen)
{
    EXPECT_EQ(LogPaging::kPageSize, 10);
}

TEST(LogPagingTest, TotalPagesOfEmptyIsOne)
{
    // 0 条也要显示「第 1/1 页」，不能出现 0 页
    EXPECT_EQ(LogPaging::totalPages(0), 1);
    EXPECT_EQ(LogPaging::totalPages(-3), 1);
}

TEST(LogPagingTest, TotalPagesWhenExactlyDivisible)
{
    EXPECT_EQ(LogPaging::totalPages(10), 1);
    EXPECT_EQ(LogPaging::totalPages(20), 2);
    EXPECT_EQ(LogPaging::totalPages(100, 25), 4);
}

TEST(LogPagingTest, TotalPagesRoundsUpWhenRemainder)
{
    EXPECT_EQ(LogPaging::totalPages(1), 1);
    EXPECT_EQ(LogPaging::totalPages(11), 2);
    EXPECT_EQ(LogPaging::totalPages(21), 3);
    EXPECT_EQ(LogPaging::totalPages(101, 25), 5);
}

TEST(LogPagingTest, TotalPagesTreatsInvalidPageSizeAsOne)
{
    // 非法 pageSize 统一按 1 处理，避免除零
    EXPECT_EQ(LogPaging::totalPages(5, 0), 5);
    EXPECT_EQ(LogPaging::totalPages(5, -2), 5);
    EXPECT_EQ(LogPaging::totalPages(0, 0), 1);
}

TEST(LogPagingTest, ClampPageBelowRange)
{
    EXPECT_EQ(LogPaging::clampPage(0, 3), 1);
    EXPECT_EQ(LogPaging::clampPage(-2, 3), 1);
}

TEST(LogPagingTest, ClampPageAboveRange)
{
    EXPECT_EQ(LogPaging::clampPage(4, 3), 3);
    EXPECT_EQ(LogPaging::clampPage(99, 3), 3);
}

TEST(LogPagingTest, ClampPageInsideRange)
{
    EXPECT_EQ(LogPaging::clampPage(2, 3), 2);
    EXPECT_EQ(LogPaging::clampPage(1, 1), 1);
}

TEST(LogPagingTest, ClampPageWithZeroTotalPagesFallsBackToOne)
{
    // 上游算出 0 页说明已经出问题，这里至少要返回合法页码
    EXPECT_EQ(LogPaging::clampPage(5, 0), 1);
    EXPECT_EQ(LogPaging::clampPage(0, 0), 1);
}

TEST(LogPagingTest, OffsetOfPage)
{
    EXPECT_EQ(LogPaging::offsetOf(1), 0);
    EXPECT_EQ(LogPaging::offsetOf(2), 10);
    EXPECT_EQ(LogPaging::offsetOf(3), 20);
    EXPECT_EQ(LogPaging::offsetOf(3, 25), 50);
}

TEST(LogPagingTest, OffsetOfInvalidPageFallsBackToFirst)
{
    // 负数页码会算出负 OFFSET，MySQL 直接报语法错误
    EXPECT_EQ(LogPaging::offsetOf(0), 0);
    EXPECT_EQ(LogPaging::offsetOf(-1), 0);
}

TEST(LogPagingTest, OffsetOfInvalidPageSizeFallsBackToOne)
{
    EXPECT_EQ(LogPaging::offsetOf(3, 0), 2);
    EXPECT_EQ(LogPaging::offsetOf(3, -5), 2);
}
