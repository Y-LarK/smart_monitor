#include "../model/eventaction.h"

#include <gtest/gtest.h>

// 删除异常图片时「更新计数」还是「删事件」只在剩余数为 0 这一点上分叉，
// 写反会造成事件行被提前删除（剩余图片变成孤儿）或永远删不掉的空事件，
// 因此把它固化成纯函数并钉住 0 与正数的边界。

TEST(EventActionTest, KeepsEventWhenImagesRemain)
{
    EXPECT_EQ(decideAction(1), EventAction::Update);
    EXPECT_EQ(decideAction(8), EventAction::Update);
}

TEST(EventActionTest, RemovesEventWhenNoImageRemains)
{
    EXPECT_EQ(decideAction(0), EventAction::Remove);
}

TEST(EventActionTest, TreatsNegativeAsEmpty)
{
    // 负数只可能来自上游统计错误，此时宁可按「已删空」处理，
    // 也不要写出一条 image_count < 0 的事件
    EXPECT_EQ(decideAction(-3), EventAction::Remove);
}
