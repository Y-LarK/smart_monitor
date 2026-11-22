#include "model/queryconditions.h"

#include <QDate>
#include <QString>
#include <QTime>
#include <gtest/gtest.h>

// 检索条件的合法性校验。
// 这些值最终会进入 SQL 的绑定参数，越界时数据库不会报错，
// 只会静默返回空结果 —— 不校验的话现场很难判断是「没数据」还是「条件错了」。

namespace {

VideoQuery makeValidQuery()
{
    VideoQuery query;
    query.date      = QDate(2026, 11, 15);
    query.startTime = QTime(8, 0);
    query.endTime   = QTime(18, 0);
    query.channelId = 0;
    query.videoType = -1;
    return query;
}

} // namespace

TEST(QueryValidateTest, ValidQueryPasses)
{
    QString error;
    EXPECT_TRUE(QueryConditions::validate(makeValidQuery(), &error));
    EXPECT_TRUE(error.isEmpty());
}

TEST(QueryValidateTest, InvalidDateRejected)
{
    VideoQuery query = makeValidQuery();
    query.date       = QDate(); // 无效日期

    QString error;
    EXPECT_FALSE(QueryConditions::validate(query, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(QueryValidateTest, InvalidTimeRejected)
{
    VideoQuery query = makeValidQuery();
    query.startTime  = QTime(); // 无效时间

    QString error;
    EXPECT_FALSE(QueryConditions::validate(query, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(QueryValidateTest, StartLaterThanEndRejected)
{
    VideoQuery query = makeValidQuery();
    query.startTime  = QTime(18, 0);
    query.endTime    = QTime(8, 0);

    QString error;
    EXPECT_FALSE(QueryConditions::validate(query, &error));
    EXPECT_NE(error.indexOf(QStringLiteral("开始时间")), -1);
}

TEST(QueryValidateTest, SameStartAndEndAccepted)
{
    // 同一分钟是合法输入，表示只查这一分钟
    VideoQuery query = makeValidQuery();
    query.startTime  = QTime(12, 0);
    query.endTime    = QTime(12, 0);

    QString error;
    EXPECT_TRUE(QueryConditions::validate(query, &error));
}

TEST(QueryValidateTest, ChannelRangeBoundaries)
{
    QString error;

    VideoQuery query = makeValidQuery();

    query.channelId = 0; // 全部通道
    EXPECT_TRUE(QueryConditions::validate(query, &error)) << error.toStdString();

    query.channelId = 4; // 上界
    EXPECT_TRUE(QueryConditions::validate(query, &error)) << error.toStdString();

    query.channelId = -1; // 下界外
    EXPECT_FALSE(QueryConditions::validate(query, &error));

    query.channelId = 5; // 上界外
    EXPECT_FALSE(QueryConditions::validate(query, &error));
}

TEST(QueryValidateTest, VideoTypeRangeBoundaries)
{
    QString error;

    VideoQuery query = makeValidQuery();

    query.videoType = -1; // 不限
    EXPECT_TRUE(QueryConditions::validate(query, &error)) << error.toStdString();

    query.videoType = 0; // 普通录制
    EXPECT_TRUE(QueryConditions::validate(query, &error)) << error.toStdString();

    query.videoType = 1; // 侦测录制
    EXPECT_TRUE(QueryConditions::validate(query, &error)) << error.toStdString();

    query.videoType = -2; // 越界
    EXPECT_FALSE(QueryConditions::validate(query, &error));

    query.videoType = 2; // 越界
    EXPECT_FALSE(QueryConditions::validate(query, &error));
}
