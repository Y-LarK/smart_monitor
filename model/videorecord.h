#ifndef VIDEORECORD_H
#define VIDEORECORD_H

#include <QDateTime>
#include <QObject>
#include <QVariant>
#include <qtypes.h>

/**
 * @struct VideoRecord
 * @brief  回看列表中的一条录像记录
 */
struct VideoRecord
{
    qint64 videoId = 0;
    QString name;         ///< 文件名
    QString path;         ///< 存储路径
    int durationSec = 0;  ///< 时长 s
    QDateTime createTime; ///< 录制开始时间，检索字段
    int videoType = 0;    ///< 0=正常录制，1=移动侦测录制
    int channelId = 0;
};

/**
 * @struct VideoQuery
 * @brief  录像检索条件
 * @note channelId 为 0 表示全部通道；时间段精确到分钟，包含结束
 */
struct VideoQuery
{
    QDate date;
    QTime startTime;
    QTime endTime;
    int channelId = 0;
    /**
     * 录像类型过滤，对应 video.video_type
     * -1 = 不限类型（默认，保持旧调用方行为不变）
     *  0 = 只查普通录制
     *  1 = 只查移动侦测录制
     * 用 -1 而非 0 作默认值：0 是合法类型，用它当默认会让「不限」与
     * 「只要普通录像」两种语义混在一起
     */
    int videoType = -1;

    /// 是否需要按类型过滤
    bool hasVideoTypeFilter() const
    {
        return videoType >= 0;
    }
};

// 列表条目通过 Qt::UserRole 携带整条记录，供后续播放任务直接取用
Q_DECLARE_METATYPE(VideoRecord)

#endif // VIDEORECORD_H
