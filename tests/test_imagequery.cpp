#include "../model/imagequeryconditions.h"

#include <QDate>
#include <QDateTime>
#include <QString>
#include <QTime>
#include <QVariant>
#include <gtest/gtest.h>

// 与 test_queryconditions.cpp 同样的重点：where 里占位符的数量/顺序必须与
// bindValues 的数量/顺序一一对应。二者错位时 SQL 不报错，只会静默返回错误结果，
// 而新增筛选条件正是最容易出现这种错位的地方。

namespace {

ImageQuery makeQuery()
{
    ImageQuery query;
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

TEST(ImageQueryConditionsTest, WhereStartsWithFromFeatureImageJoin)
{
    const auto parts = ImageQueryConditions::build(makeQuery());

    // repository 直接把它接在 SELECT 列后面，前缀必须完全一致
    EXPECT_TRUE(parts.where.startsWith(
        QStringLiteral(" FROM feature_image i LEFT JOIN abnormal_event e "
                       "ON i.event_id = e.event_id WHERE ")));
}

TEST(ImageQueryConditionsTest, OnlyTimeBounds)
{
    const auto parts = ImageQueryConditions::build(makeQuery());

    ASSERT_EQ(parts.bindValues.size(), 2);
    EXPECT_EQ(parts.where.count(QStringLiteral("?")), 2);
    EXPECT_FALSE(parts.where.contains(QStringLiteral("i.channel_id")));
    EXPECT_FALSE(parts.where.contains(QStringLiteral("i.image_type")));
}

TEST(ImageQueryConditionsTest, TimeBoundsIncludeWholeEndMinute)
{
    // 左闭右开：18:00 要 +1 分钟成 18:01，才能包含 18:00 这一分钟
    const auto parts = ImageQueryConditions::build(makeQuery());

    ASSERT_GE(parts.bindValues.size(), 2);
    EXPECT_EQ(parts.bindValues.at(0).toString(), utcText(8, 0));
    EXPECT_EQ(parts.bindValues.at(1).toString(), utcText(18, 1));
}

TEST(ImageQueryConditionsTest, TimeAndChannel)
{
    ImageQuery query = makeQuery();
    query.channelId  = 3;

    const auto parts = ImageQueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 3);
    EXPECT_EQ(parts.where.count(QStringLiteral("?")), 3);
    EXPECT_TRUE(parts.where.contains(QStringLiteral("i.channel_id = ?")));
    // 第三个绑定值必须是通道号
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 3);
}

TEST(ImageQueryConditionsTest, TimeAndImageType)
{
    ImageQuery query = makeQuery();
    query.imageType  = 1;

    const auto parts = ImageQueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 3);
    EXPECT_TRUE(parts.where.contains(QStringLiteral("i.image_type = ?")));
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 1);
}

TEST(ImageQueryConditionsTest, AllThreeConditionsBindingOrder)
{
    ImageQuery query = makeQuery();
    query.channelId  = 2;
    query.imageType  = 0;

    const auto parts = ImageQueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 4);
    EXPECT_EQ(parts.where.count(QStringLiteral("?")), 4);

    // 绑定顺序必须严格是：时间起 -> 时间止 -> 通道 -> 类型
    EXPECT_EQ(parts.bindValues.at(0).toString(), utcText(8, 0));
    EXPECT_EQ(parts.bindValues.at(1).toString(), utcText(18, 1));
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 2);
    EXPECT_EQ(parts.bindValues.at(3).toInt(), 0);
}

TEST(ImageQueryConditionsTest, ZeroChannelMeansAllChannels)
{
    ImageQuery query = makeQuery();
    query.channelId  = 0;

    const auto parts = ImageQueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 2);
    EXPECT_FALSE(parts.where.contains(QStringLiteral("i.channel_id")));
}

TEST(ImageQueryConditionsTest, NegativeImageTypeMeansUnrestricted)
{
    ImageQuery query = makeQuery();
    query.imageType  = -1;

    const auto parts = ImageQueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 2);
    EXPECT_FALSE(parts.where.contains(QStringLiteral("i.image_type")));
}

TEST(ImageQueryConditionsTest, ZeroImageTypeIsAFilterNotAbsence)
{
    // 0 是合法的「手动截图」类型，不能被当成「未设置」而忽略
    ImageQuery query = makeQuery();
    query.imageType  = 0;

    const auto parts = ImageQueryConditions::build(query);

    ASSERT_EQ(parts.bindValues.size(), 3);
    EXPECT_TRUE(parts.where.contains(QStringLiteral("i.image_type = ?")));
    EXPECT_EQ(parts.bindValues.at(2).toInt(), 0);
}

// ---- validate ----

TEST(ImageQueryValidateTest, ValidQueryPasses)
{
    QString error;
    EXPECT_TRUE(ImageQueryConditions::validate(makeQuery(), &error));
    EXPECT_TRUE(error.isEmpty());
}

TEST(ImageQueryValidateTest, InvalidDateRejected)
{
    ImageQuery query = makeQuery();
    query.date       = QDate(); // 无效日期

    QString error;
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(ImageQueryValidateTest, InvalidTimeRejected)
{
    ImageQuery query = makeQuery();
    query.startTime  = QTime(); // 无效时间

    QString error;
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(ImageQueryValidateTest, StartLaterThanEndRejected)
{
    ImageQuery query = makeQuery();
    query.startTime  = QTime(18, 0);
    query.endTime    = QTime(8, 0);

    QString error;
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));
    EXPECT_NE(error.indexOf(QStringLiteral("开始时间")), -1);
}

TEST(ImageQueryValidateTest, SameStartAndEndAccepted)
{
    // 同一分钟是合法输入，表示只查这一分钟
    ImageQuery query = makeQuery();
    query.startTime  = QTime(12, 0);
    query.endTime    = QTime(12, 0);

    QString error;
    EXPECT_TRUE(ImageQueryConditions::validate(query, &error));
}

TEST(ImageQueryValidateTest, ChannelRangeBoundaries)
{
    QString error;

    ImageQuery query = makeQuery();

    query.channelId = 0; // 全部通道
    EXPECT_TRUE(ImageQueryConditions::validate(query, &error)) << error.toStdString();

    query.channelId = 4; // 上界
    EXPECT_TRUE(ImageQueryConditions::validate(query, &error)) << error.toStdString();

    query.channelId = 5; // 上界外
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));

    query.channelId = -1; // 下界外
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));
}

TEST(ImageQueryValidateTest, ImageTypeRangeBoundaries)
{
    QString error;

    ImageQuery query = makeQuery();

    query.imageType = -1; // 不限
    EXPECT_TRUE(ImageQueryConditions::validate(query, &error)) << error.toStdString();

    query.imageType = 0; // 手动截图
    EXPECT_TRUE(ImageQueryConditions::validate(query, &error)) << error.toStdString();

    query.imageType = 1; // 异常截图
    EXPECT_TRUE(ImageQueryConditions::validate(query, &error)) << error.toStdString();

    query.imageType = 2; // 越界
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));

    query.imageType = -2; // 越界
    EXPECT_FALSE(ImageQueryConditions::validate(query, &error));
}
