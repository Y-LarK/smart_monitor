#ifndef LOGRECORDS_H
#define LOGRECORDS_H

#include <QDateTime>
#include <QString>
#include <qtypes.h>

/**
 * @struct OperationLogRecord
 * @brief 操作日志列表与详情共用的一行
 * @note userName 来自 LEFT JOIN `user`：账号被删除时为空，界面回退显示用户ID
 */
struct OperationLogRecord
{
    qint64 logId = 0;
    QString action;   ///< 操作内容
    int userId = 0;   ///< 操作员ID
    QString userName; ///< 操作员账号
    QDateTime createTime;
};

/**
 * @struct AbnormalLogRecord
 * @brief 异常日志列表与详情共用的一行，对应 abnormal_event
 * @note channelName 来自 LEFT JOIN camera_channel；videoPath 为空表示录制失败，
 *       详情页据此禁用「查看对应视频」并提示文件不存在
 */
struct AbnormalLogRecord
{
    qint64 eventId = 0;
    QDateTime triggerTime;
    int channelId = 0;
    QString channelName;
    QString eventType; ///< motion=移动目标侦测
    int imageCount = 0;
    QString videoPath;
};

/**
 * @brief 事件类型标识 → 界面文案
 * @param eventType abnormal_event.event_type 的原始值
 * @return 已知类型返回中文名，未知类型原样返回（便于将来加类型时不必改这里）
 */
inline QString eventTypeText(const QString& eventType)
{
    if (eventType == QStringLiteral("motion")) {
        return QStringLiteral("移动目标侦测");
    }
    return eventType;
}

#endif // LOGRECORDS_H
