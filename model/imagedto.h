#ifndef IMAGEDTO_H
#define IMAGEDTO_H

#include <QDate>
#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QTime>
#include <qtypes.h>

/**
 * @struct ImageRecord
 * @brief  图片管理列表中的一条图片记录
 * @note 手动截图（imageType=0）没有关联事件，triggerTime 无效、videoPath 为空；
 *       异常截图（imageType=1）的这两项由 LEFT JOIN abnormal_event 带出。
 */
struct ImageRecord
{
    qint64 imageId = 0;
    QString imageName;
    QString imagePath;
    QDateTime createTime;
    int imageType  = 0; ///< 0=手动 1=异常
    int channelId  = 0;
    qint64 eventId = 0;    ///< 0 表示手动截图/无关联事件
    QDateTime triggerTime; ///< 异常事件触发时间，手动截图无效
    QString videoPath;     ///< 关联侦测录像绝对路径，可空
};

/**
 * @struct ImageQuery
 * @brief  图片检索条件
 * @note channelId 为 0 表示全部通道；时间段精确到分钟，包含结束
 */
struct ImageQuery
{
    QDate date;
    QTime startTime = QTime(0, 0);
    QTime endTime   = QTime(23, 59);
    int channelId   = 0; ///< 0=全部通道
    /**
     * 图片类型过滤，对应 feature_image.image_type
     * -1 = 不限类型（默认）
     *  0 = 只查手动截图
     *  1 = 只查异常自动截图
     */
    int imageType = -1;
};

// 列表条目通过 Qt::UserRole 携带整条记录
Q_DECLARE_METATYPE(ImageRecord)

#endif // IMAGEDTO_H
