#ifndef LOGCONTROLLER_H
#define LOGCONTROLLER_H

#include "../model/logrecords.h"

#include <QList>
#include <QObject>
#include <QString>
#include <qtmetamacros.h>

/**
 * @class LogController
 * @brief 日志页的用例层：两类日志的分页查询与删除
 * @note 与 ImageController 同样的取舍：分页查询走同步返回值，失败原因要立刻
 *       显示在页面上；写操作日志由 AppLogger 统一负责，本类不做二次封装。
 *       本类不缓存当前页，View 自己记住页码。
 */
class LogController : public QObject
{
    Q_OBJECT
public:
    explicit LogController(QObject* parent = nullptr);

    /**
     * @brief 按时间倒序查询一页操作日志
     * @param page    页码，从 1 开始
     * @param records 输出当前页记录
     * @param total   输出满足条件的总条数
     * @param error   失败原因，可直接显示
     * @return 成功返回 true
     */
    bool queryOperation(int page, QList<OperationLogRecord>* records, int* total,
                        QString* error = nullptr) const;

    /**
     * @brief 按触发时间倒序查询一页异常日志
     * @param page    页码，从 1 开始
     * @param records 输出当前页记录
     * @param total   输出满足条件的总条数
     * @param error   失败原因，可直接显示
     * @return 成功返回 true
     */
    bool queryAbnormal(int page, QList<AbnormalLogRecord>* records, int* total,
                       QString* error = nullptr) const;

    /**
     * @brief 删除一组操作日志
     * @param logIds 待删除的日志ID
     * @param error  失败原因
     * @return 成功返回 true
     * @note 删除不可恢复；成功后会写一条「删除操作日志 N 条」的操作日志
     */
    bool removeOperation(const QList<qint64>& logIds, QString* error = nullptr);

    /**
     * @brief 删除一组异常日志（只删事件记录，不动图片与录像文件）
     * @param eventIds 待删除的事件ID
     * @param error    失败原因
     * @return 成功返回 true
     * @note 成功后会写一条「删除异常日志 N 条」的操作日志
     */
    bool removeAbnormal(const QList<qint64>& eventIds, QString* error = nullptr);
};

#endif // LOGCONTROLLER_H
