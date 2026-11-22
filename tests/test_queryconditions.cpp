#include "../model/queryconditions.h"

#include <QDate>
#include <QDateTime>
#include <QTime>
#include <QVariant>
#include <gtest/gtest.h>

// 这组测试的重点是「where 里的占位符数量/顺序」与「bindValues 的数量/顺序」必须对应。
// 二者错位时 SQL 不报错但结果静默错乱，是最隐蔽的一类缺陷，
// 而它恰好是加新筛选条件时最容易出现的问题。

namespace {

VideoQuery makeQuery()
{
    VideoQuery query;
    query.date      = QDate(2026, 11, 15);
    query.startTime = QTime(8, 0);
    query.endTime   = QTime(18, 0);
    return query;
}

/// 检索边界由 build() 按 UTC 写入 SQL，期望值也走同样转换，测试不依赖运行机器时区
QString utcText(int hour, int minute)
{
    return QDateTime(QDate(2026, 11, 15), QTime(hour, minute))
        .toUTC()
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

} // namespace

TEST(QueryConditionsTest, OnlyTimeBounds)
{
    const VideoQuery query = makeQuery();

    const auto parts = QueryConditions::build(query);

    EXPECT_EQ(parts.bindValues.size(), 2);
    // 只有时间范围时不出现通道与类型条件
    EXPECT_EQ(parts.where.count(QStringLiteral("?")), 2);
    EXPECT_FALSE(parts.where.contains(QStringLiteral("channel_id")));
    EXPECT_FALSE(parts.where.contains(QStringLiteral("video_type")));
}

TEST(QueryConditionsTest, TimeAndChannel)
{
    VideoQuery query = makeQuery();
    query.channelId  = 3;

    const auto parts = QueryConditions::build(query);

    EXPECT_EQ(parts.bindValues.size(), 3);
    EXPECT_EQ(parts.where.count(QStringLiteral("?")), 3);
    EXPECT_TRUE(parts.where.contains(QStringLiteral("channel_id = ?")));
    // 第三个绑定值必须是通道号
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 3);
}

TEST(QueryConditionsTest, TimeAndVideoType)
{
    VideoQuery query = makeQuery();
    query.videoType  = 1;

    const auto parts = QueryConditions::build(query);

    EXPECT_EQ(parts.bindValues.size(), 3);
    EXPECT_TRUE(parts.where.contains(QStringLiteral("video_type = ?")));
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 1);
}

TEST(QueryConditionsTest, AllThreeConditionsBindingOrder)
{
    VideoQuery query = makeQuery();
    query.channelId  = 2;
    query.videoType  = 0;

    const auto parts = QueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 4);
    EXPECT_EQ(parts.where.count(QStringLiteral("?")), 4);

    // 绑定顺序必须严格是：时间起 -> 时间止 -> 通道 -> 类型
    EXPECT_EQ(parts.bindValues.at(0).toString(), utcText(8, 0));
    EXPECT_EQ(parts.bindValues.at(1).toString(), utcText(18, 1));
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 2);
    EXPECT_EQ(parts.bindValues.at(3).toInt(), 0);
}

TEST(QueryConditionsTest, ZeroChannelMeansAllChannels)
{
    VideoQuery query = makeQuery();
    query.channelId  = 0;

    const auto parts = QueryConditions::build(query);

    EXPECT_EQ(parts.bindValues.size(), 2);
    EXPECT_FALSE(parts.where.contains(QStringLiteral("channel_id")));
}

TEST(QueryConditionsTest, NegativeVideoTypeMeansUnrestricted)
{
    VideoQuery query = makeQuery();
    query.videoType  = -1;

    const auto parts = QueryConditions::build(query);

    EXPECT_EQ(parts.bindValues.size(), 2);
    EXPECT_FALSE(parts.where.contains(QStringLiteral("video_type")));
}

TEST(QueryConditionsTest, ZeroVideoTypeIsAFilterNotAbsence)
{
    // 0 是合法的「普通录制」类型，不能被当成「未设置」而忽略
    VideoQuery query = makeQuery();
    query.videoType  = 0;

    const auto parts = QueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 3);
    EXPECT_TRUE(parts.where.contains(QStringLiteral("video_type = ?")));
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 0);
}

TEST(QueryConditionsTest, EndBoundIncludesWholeMinute)
{
    // 结束时间左闭右开：18:00 应加上 1 分钟变成 18:01，才能包含 18:00 这一分钟
    const VideoQuery query = makeQuery();

    const auto parts = QueryConditions::build(query);

    ASSERT_GE(parts.bindValues.size(), 2);
    EXPECT_EQ(parts.bindValues.at(1).toString(), utcText(18, 1));
}

TEST(QueryConditionsTest, WhereStartsWithFromVideo)
{
    const VideoQuery query = makeQuery();

    const auto parts = QueryConditions::build(query);

    EXPECT_TRUE(parts.where.startsWith(QStringLiteral(" FROM video WHERE ")));
}
