#include "../model/logrecords.h"

#include <gtest/gtest.h>

// 异常日志列表与详情都要把 event_type 的原始标识翻成界面文案，
// 两条路径共用这个函数，映射错了用户会看到英文字段值。

TEST(LogRecordsTest, EventTypeTextMapsMotion)
{
    EXPECT_EQ(eventTypeText(QStringLiteral("motion")), QStringLiteral("移动目标侦测"));
}

TEST(LogRecordsTest, EventTypeTextReturnsUnknownValueAsIs)
{
    // 将来新增事件类型时不必同步改这里，界面至少能显示原始值
    EXPECT_EQ(eventTypeText(QStringLiteral("other")), QStringLiteral("other"));
    EXPECT_EQ(eventTypeText(QStringLiteral("MOTION")), QStringLiteral("MOTION"));
}

TEST(LogRecordsTest, EventTypeTextOfEmptyIsEmpty)
{
    EXPECT_TRUE(eventTypeText(QString()).isEmpty());
}
