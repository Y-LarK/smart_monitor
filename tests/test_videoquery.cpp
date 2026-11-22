#include "model/videorecord.h"

#include <gtest/gtest.h>

// VideoQuery::videoType 的三态语义：
//   -1 = 不限类型（默认）
//    0 = 只查普通录制（合法类型，不是「无」）
//    1 = 只查移动侦测录制
// 这里锁死边界，避免以后有人把默认值改成 0，
// 导致「不限」与「只要普通录像」两种语义混淆。

TEST(VideoQueryTest, DefaultIsUnrestricted)
{
    const VideoQuery query;
    EXPECT_EQ(query.videoType, -1);
    EXPECT_FALSE(query.hasVideoTypeFilter());
}

TEST(VideoQueryTest, NormalRecordingIsFiltered)
{
    VideoQuery query;
    query.videoType = 0;
    // 0 是合法的普通录制类型，必须触发过滤，不能因为「等于零」被当成未设置
    EXPECT_TRUE(query.hasVideoTypeFilter());
}

TEST(VideoQueryTest, DetectionRecordingIsFiltered)
{
    VideoQuery query;
    query.videoType = 1;
    EXPECT_TRUE(query.hasVideoTypeFilter());
}

TEST(VideoQueryTest, NegativeMeansUnrestricted)
{
    VideoQuery query;
    query.videoType = -1;
    EXPECT_FALSE(query.hasVideoTypeFilter());
}

TEST(VideoQueryTest, DefaultChannelMeansAllChannels)
{
    const VideoQuery query;
    // 0 表示全部通道，SQL 侧据此不加 channel_id 条件
    EXPECT_EQ(query.channelId, 0);
}
