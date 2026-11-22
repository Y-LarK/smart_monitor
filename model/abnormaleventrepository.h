#ifndef ABNORMALEVENTREPOSITORY_H
#define ABNORMALEVENTREPOSITORY_H

#include "abnormaleventrecord.h"
#include "logrecords.h"

#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <qtypes.h>

namespace AbnormalEventRepository {

/**
 * @brief 插入一次异常事件及其全部截图
 * @param record 采集线程填充的事件与图片
 * @param error 失败原因
 * @return 成功返回新事件ID（>0），失败返回 0
 * @note 事件行与所有 feature_image 在同一事务内写入：任一张图失败即整体回滚，
 *       不会留下「有事件没图」或「有图没事件」的半截数据
 */
qint64 insertEvent(const AbnormalEventRecord& record, QString* error = nullptr);

/**
 * @brief 把侦测录像路径回填到事件
 * @param eventId insertEvent() 返回的事件ID
 * @param videoPath 录像绝对路径
 * @param error 失败原因
 * @return 成功返回 true
 * @note 录像因 0 秒/录制失败被丢弃时调用方不应调用本函数，
 *       video_path 保持 NULL（表注释已声明「录制失败时为NULL」）
 */
bool setVideoPath(qint64 eventId, const QString& videoPath, QString* error = nullptr);

/**
 * @brief 更新事件的关联图片数量
 * @param eventId    事件ID
 * @param imageCount 剩余图片数量，必须 >= 0
 * @param db         由调用方传入，以复用其事务；本函数不自行提交或回滚
 * @param error      失败原因
 * @return 成功返回 true
 * @note 删除部分图片后需要同步 image_count，否则详情页显示的图片数与实际不符
 */
bool updateImageCount(qint64 eventId, int imageCount, const QSqlDatabase& db,
                      QString* error = nullptr);

/**
 * @brief 删除一条异常事件
 * @param eventId 事件ID
 * @param db      由调用方传入，以复用其事务；本函数不自行提交或回滚
 * @param error   失败原因
 * @return 成功返回 true
 * @note feature_image.event_id 外键为 ON DELETE SET NULL，调用方应在同一事务里
 *       先删完关联图片，避免留下空 image_count 的孤儿事件
 */
bool removeEvent(qint64 eventId, const QSqlDatabase& db, QString* error = nullptr);

/**
 * @brief 按触发时间倒序查询一页异常事件（日志页「异常日志」标签的数据源）
 * @param page     页码，从 1 开始
 * @param pageSize 每页条数，必须 > 0
 * @param records  输出当前页记录，先清空再填充
 * @param total    输出满足条件的总条数
 * @param error    失败原因，可直接展示
 * @return 成功返回 true
 * @note LEFT JOIN camera_channel 取通道名：通道被清理后事件仍要能显示
 */
bool queryLogPage(int page, int pageSize, QList<AbnormalLogRecord>* records, int* total,
                  QString* error = nullptr);

/**
 * @brief 按事件ID批量删除异常事件（删除日志专用）
 * @param eventIds 待删除的事件ID，空列表直接返回 true
 * @param removed  输出实际删除行数；可与请求数不同
 * @param error    失败原因
 * @return 成功返回 true
 * @note 只删 abnormal_event 行：关联图片由外键 ON DELETE SET NULL 解除归属，
 *       磁盘上的图片与录像文件一律不动 —— 删日志不应销毁用户的媒体资料
 */
bool removeEvents(const QList<qint64>& eventIds, int* removed = nullptr,
                  QString* error = nullptr);

} // namespace AbnormalEventRepository

#endif // ABNORMALEVENTREPOSITORY_H
