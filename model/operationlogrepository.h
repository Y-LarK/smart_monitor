#ifndef OPERATIONLOGREPOSITORY_H
#define OPERATIONLOGREPOSITORY_H

#include "logrecords.h"

#include <QList>
#include <QString>
#include <qtypes.h>

/**
 * @brief 操作日志（operation_log）的写入与查询
 * @note 日志写失败不应影响主业务，调用方通常只记录 error 而不中断流程
 */
namespace OperationLogRepository {

/**
 * @brief 写入一条操作日志
 * @param userId 操作员ID，必须 > 0（外键指向 user 表）
 * @param action 操作功能描述（登录、查看回放、截图、删除...）
 * @param error  失败原因，可直接展示
 * @return 成功返回 true
 */
bool insert(int userId, const QString& action, QString* error = nullptr);

/**
 * @brief 按时间倒序查询一页操作日志
 * @param page     页码，从 1 开始
 * @param pageSize 每页条数，必须 > 0
 * @param records  输出当前页记录，先清空再填充
 * @param total    输出满足条件的总条数
 * @param error    失败原因，可直接展示
 * @return 成功返回 true
 * @note LEFT JOIN `user` 取操作员账号：账号被清理后日志仍要能显示，
 *       不能因为 JOIN 不上就把记录丢掉
 */
bool queryPage(int page, int pageSize, QList<OperationLogRecord>* records, int* total,
               QString* error = nullptr);

/**
 * @brief 按日志ID批量删除
 * @param logIds  待删除的日志ID，空列表直接返回 true
 * @param removed 输出实际删除行数；可与请求数不同（记录已被别处删除）
 * @param error   失败原因
 * @return 成功返回 true
 * @note 删除不可恢复；调用方负责在成功后再记一条删除操作日志
 */
bool removeByIds(const QList<qint64>& logIds, int* removed = nullptr, QString* error = nullptr);

} // namespace OperationLogRepository

#endif // OPERATIONLOGREPOSITORY_H
