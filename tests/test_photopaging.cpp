#include "../model/photopaging.h"

#include <gtest/gtest.h>

// 页码边界是九宫格翻页与「大图内上一张/下一张」跨页时最容易出错的地方，
// 出错后界面只会表现成「停在同一页」或「翻到空页」，很难从现象反推原因，
// 因此把纯计算抽到 PhotoPaging 并在这里钉住边界值。

TEST(PhotoPagingTest, TotalPagesOfEmptyIsOne)
{
    // 0 条也要显示「第 1/1 页」，不能出现 0 页
    EXPECT_EQ(PhotoPaging::totalPages(0), 1);
    EXPECT_EQ(PhotoPaging::totalPages(-5), 1);
}

TEST(PhotoPagingTest, TotalPagesOfFullPageIsOne)
{
    EXPECT_EQ(PhotoPaging::kPageSize, 9);
    EXPECT_EQ(PhotoPaging::totalPages(9), 1);
}

TEST(PhotoPagingTest, TotalPagesRoundsUp)
{
    EXPECT_EQ(PhotoPaging::totalPages(10), 2);
    EXPECT_EQ(PhotoPaging::totalPages(18), 2);
    EXPECT_EQ(PhotoPaging::totalPages(19), 3);
}

TEST(PhotoPagingTest, ClampPageBelowRange)
{
    EXPECT_EQ(PhotoPaging::clampPage(0, 3), 1);
    EXPECT_EQ(PhotoPaging::clampPage(-2, 3), 1);
}

TEST(PhotoPagingTest, ClampPageAboveRange)
{
    EXPECT_EQ(PhotoPaging::clampPage(4, 3), 3);
    EXPECT_EQ(PhotoPaging::clampPage(99, 3), 3);
}

TEST(PhotoPagingTest, ClampPageInsideRange)
{
    EXPECT_EQ(PhotoPaging::clampPage(2, 3), 2);
    EXPECT_EQ(PhotoPaging::clampPage(1, 1), 1);
}

TEST(PhotoPagingTest, ClampPageWithZeroTotalPagesFallsBackToOne)
{
    // 调用方算出 0 页说明上游已出问题，这里至少要返回合法页码
    EXPECT_EQ(PhotoPaging::clampPage(5, 0), 1);
}

TEST(PhotoPagingTest, OffsetOfPage)
{
    EXPECT_EQ(PhotoPaging::offsetOf(1), 0);
    EXPECT_EQ(PhotoPaging::offsetOf(2), 9);
    EXPECT_EQ(PhotoPaging::offsetOf(3), 18);
}

TEST(PhotoPagingTest, OffsetOfInvalidPageFallsBackToFirst)
{
    // 负数页码会算出负 OFFSET，MySQL 直接报语法错误
    EXPECT_EQ(PhotoPaging::offsetOf(0), 0);
    EXPECT_EQ(PhotoPaging::offsetOf(-1), 0);
}
