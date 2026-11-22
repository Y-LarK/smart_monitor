#ifndef VIDEOREPOSITORY_H
#define VIDEOREPOSITORY_H

#include "recordingtypes.h"
#include "videorecord.h"

#include <QList>
#include <QObject>
#include <QString>

namespace VideoRepository {

/**
 * @brief 插入一段录制完成的视频
 * @return 成功返回 true；失败时 error 为原因
 */
bool insertSegment(const SegmentRecord& record, QString* error = nullptr);

/**
 * @brief  按条件查询一页录像，同时返回满足条件的总条数
 * @param query    检索条件，调用方需保证时间范围合法
 * @param page     页码，从 1 开始
 * @param pageSize 每页条数
 * @param records  输出当前页记录，先清空再填充
 * @param total    输出满足条件的总条数
 * @return 成功返回 true，失败时 error 为原因
 */
bool queryPage(const VideoQuery& query, int page, int pageSize, QList<VideoRecord>* records,
               int* total, QString* error = nullptr);

/**
 * @brief 按存储路径精确查找一条录像
 * @param videoPath 录像绝对路径
 * @param record    输出记录，找到时才写入
 * @param error     失败原因；找不到时为「关联录像不存在」
 * @return 找到返回 true
 * @note 异常事件详情按 abnormal_event.video_path 反查 video 表，用于展示时长等信息
 */
bool findByPath(const QString& videoPath, VideoRecord* record, QString* error = nullptr);

} // namespace VideoRepository

#endif // VIDEOREPOSITORY_H
