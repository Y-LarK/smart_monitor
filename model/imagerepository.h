#ifndef IMAGEREPOSITORY_H
#define IMAGEREPOSITORY_H

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QSqlDatabase>
#include <QString>
#include <qtypes.h>

#include "abnormaleventrecord.h"
#include "imagedto.h"

/**
 * @struct ManualImageRecord
 * @brief 一张手动截图的入库信息
 * @note image_type 固定为 0（手动）、event_id 固定为 NULL，异常自动截图不由这里写入
 */
struct ManualImageRecord
{
    QString imageName;
    QString imagePath;
    QDateTime createTime; ///< 画面对应时间，不是点击时刻
    int channelId = 0;
};

namespace ImageRepository {

/**
 * @brief 把手动截图写入 feature_image
 * @param record
 * @param error 失败原因
 * @return 成功返回 true
 * @note 入库失败不应删除已保存的图片文件：文件已经在磁盘上，用户可能还要用
 */
bool insertManual(const ManualImageRecord& record, QString* error = nullptr);

/**
 * @brief 把一张异常自动截图写入 feature_image
 * @param item 图片名称、路径与拍摄时间
 * @param channelId
 * @param eventId
 * @param db 由调用方传入，以复用其事务；本函数不自行提交或回滚
 * @param error
 * @return 成功返回 true
 * @note 单独拆出这个重载是为了让事件与截图写在同一事务里：
 *       AbnormalEventRepository::insertEvent() 负责 transaction/commit/rollback
 */
bool insertAbnormal(const AbnormalImageItem& item, int channelId, qint64 eventId,
                    const QSqlDatabase& db, QString* error = nullptr);

/**
 * @brief  按条件查询一页图片，同时返回满足条件的总条数
 * @param query    检索条件，内部会先做 validate()
 * @param page     页码，从 1 开始
 * @param pageSize 每页条数，必须 > 0
 * @param records  输出当前页记录，先清空再填充
 * @param total    输出满足条件的总条数
 * @return 成功返回 true，失败时 error 为原因
 * @note 用 LEFT JOIN abnormal_event 带出触发时间与关联录像，
 *       手动截图的 event_id 为 NULL，不会被 JOIN 丢掉
 */
bool queryPage(const ImageQuery& query, int page, int pageSize, QList<ImageRecord>* records,
               int* total, QString* error = nullptr);

/**
 * @brief 按图片ID批量删除 feature_image 记录
 * @param imageIds 待删除的图片ID，空列表直接返回 true
 * @param db       由调用方传入，以复用其事务；本函数不自行提交或回滚
 * @param error    失败原因
 * @return 成功返回 true
 * @note 只删数据库记录，磁盘文件由调用方在事务提交成功后再处理
 */
bool removeByIds(const QList<qint64>& imageIds, const QSqlDatabase& db, QString* error = nullptr);

/**
 * @brief 统计某个异常事件关联的图片数量
 * @param eventId 事件ID
 * @param db      由调用方传入，以复用其事务；本函数不自行提交或回滚
 * @param count   输出图片数量
 * @param error   失败原因
 * @return 成功返回 true
 */
bool countByEvent(qint64 eventId, const QSqlDatabase& db, int* count, QString* error = nullptr);

} // namespace ImageRepository

#endif // IMAGEREPOSITORY_H
