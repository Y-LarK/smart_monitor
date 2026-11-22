#include "logcontroller.h"

#include "../model/abnormaleventrepository.h"
#include "../model/applogger.h"
#include "../model/logpaging.h"
#include "../model/operationlogrepository.h"

#include <QString>

namespace {

void setError(QString* error, const QString& message)
{
    if (error != nullptr) {
        *error = message;
    }
}

} // namespace

LogController::LogController(QObject* parent) : QObject{parent}
{
}

bool LogController::queryOperation(int page, QList<OperationLogRecord>* records, int* total,
                                   QString* error) const
{
    // 每页条数由本层钉死：页码与表格行数绑在一起，
    // 让调用方传 pageSize 只会制造出与界面不一致的分页
    return OperationLogRepository::queryPage(page, LogPaging::kPageSize, records, total, error);
}

bool LogController::queryAbnormal(int page, QList<AbnormalLogRecord>* records, int* total,
                                  QString* error) const
{
    return AbnormalEventRepository::queryLogPage(page, LogPaging::kPageSize, records, total, error);
}

bool LogController::removeOperation(const QList<qint64>& logIds, QString* error)
{
    if (logIds.isEmpty()) {
        setError(error, QStringLiteral("没有要删除的日志"));
        return false;
    }

    int removed = 0;
    if (!OperationLogRepository::removeByIds(logIds, &removed, error)) {
        return false;
    }

    // 按实删条数记日志：列表上的记录可能已被别处删掉，请求数会虚高
    AppLogger::instance().logOperation(QStringLiteral("删除操作日志 %1 条").arg(removed));
    return true;
}

bool LogController::removeAbnormal(const QList<qint64>& eventIds, QString* error)
{
    if (eventIds.isEmpty()) {
        setError(error, QStringLiteral("没有要删除的日志"));
        return false;
    }

    int removed = 0;
    if (!AbnormalEventRepository::removeEvents(eventIds, &removed, error)) {
        return false;
    }

    AppLogger::instance().logOperation(QStringLiteral("删除异常日志 %1 条").arg(removed));
    return true;
}
