#include "../model/abnormaleventrecord.h"

#include <QDate>
#include <QDateTime>
#include <QTime>
#include <gtest/gtest.h>

// 命名规则是需求 3.5 明确写死的，改动会影响「图片与事件日志关联」的人工核对，
// 因此单独锁住格式；同时锁住「三张图共用同一个触发时刻」这一约定。

namespace {

QDateTime makeTriggerTime()
{
    return QDateTime(QDate(2026, 11, 16), QTime(19, 30, 5));
}

} // namespace

TEST(AbnormalImageNameTest, FollowsRequirementFormat)
{
    EXPECT_EQ(abnormalImageName(2, makeTriggerTime(), 1),
              QStringLiteral("异常_通道2_20261116193005_1.jpg"));
}

TEST(AbnormalImageNameTest, ThreeShotsShareTimestamp)
{
    const QDateTime trigger = makeTriggerTime();

    const QString first = abnormalImageName(1, trigger, 1);
    const QString third = abnormalImageName(1, trigger, 3);

    EXPECT_TRUE(first.endsWith(QStringLiteral("_1.jpg")));
    EXPECT_TRUE(third.endsWith(QStringLiteral("_3.jpg")));
    // 去掉尾部 "_N.jpg"（6 个字符）后应完全一致
    EXPECT_EQ(first.left(first.size() - 6), third.left(third.size() - 6));
}

TEST(AbnormalImageNameTest, ChannelNumberIsNotPadded)
{
    // 通道写法要与手动截图（手动_通道2_...）保持一致
    EXPECT_TRUE(abnormalImageName(4, makeTriggerTime(), 2).contains(QStringLiteral("通道4_")));
}
