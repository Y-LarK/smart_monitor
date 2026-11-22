#include "operationlogrepository.h"

#include "../util/dbconn.h"
#include "logpaging.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <qlogging.h>

namespace OperationLogRepository {

namespace {

void setError(QString* error, const QString& message)
{
    if (error != nullptr) {
        *error = message;
    }
}

/// 取一页的明细查询与总数查询共用的连接，两个函数都先过这一关
QSqlDatabase readyConnection(QString* error)
{
    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        setError(error, QStringLiteral("数据库未连接"));
        return {};
    }
    return db;
}

bool fetchTotal(const QSqlDatabase& db, int* total, QString* error)
{
    QSqlQuery countQuery(db);
    if (!countQuery.prepare(QStringLiteral("SELECT COUNT(*) FROM operation_log"))) {
        setError(error, QStringLiteral("操作日志计数语句预编译失败：%1")
                            .arg(countQuery.lastError().text()));
        qWarning() << "操作日志计数语句预编译失败:" << countQuery.lastError().text();
        return false;
    }

    if (!countQuery.exec() || !countQuery.next()) {
        setError(error, QStringLiteral("操作日志计数失败：%1").arg(countQuery.lastError().text()));
        qWarning() << "操作日志计数失败:" << countQuery.lastError().text();
        return false;
    }

    *total = countQuery.value(0).toInt();
    return true;
}

} // namespace

bool insert(int userId, const QString& action, QString* error)
{
    // create_time 交给表默认值 CURRENT_TIMESTAMP，避免应用与数据库时钟不一致
    if (userId <= 0) {
        setError(error, QStringLiteral("操作员ID无效"));
        return false;
    }
    if (action.isEmpty()) {
        setError(error, QStringLiteral("操作描述不能为空"));
        return false;
    }

    QSqlDatabase db = readyConnection(error);
    if (!db.isValid()) {
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(
            QStringLiteral("INSERT INTO operation_log (user_id, action) VALUES (?, ?)"))) {
        setError(error, QStringLiteral("操作日志语句预编译失败：%1").arg(query.lastError().text()));
        qWarning() << "操作日志语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(userId);
    query.addBindValue(action);

    if (!query.exec()) {
        setError(error, query.lastError().text());
        qWarning() << "操作日志入库失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool queryPage(int page, int pageSize, QList<OperationLogRecord>* records, int* total,
               QString* error)
{
    if (records == nullptr || total == nullptr) {
        setError(error, QStringLiteral("查询参数为空"));
        return false;
    }

    records->clear();
    *total = 0;

    // 负数 OFFSET 会被 MySQL 当语法错误，先挡掉
    if (page < 1 || pageSize < 1) {
        setError(error, QStringLiteral("分页参数无效"));
        return false;
    }

    QSqlDatabase db = readyConnection(error);
    if (!db.isValid()) {
        return false;
    }

    if (!fetchTotal(db, total, error)) {
        return false;
    }
    // 没有结果时不再查明细，页码由调用方按 total==0 处理
    if (*total == 0) {
        return true;
    }

    QSqlQuery pageQuery(db);
    // 列顺序与下方取值下标严格对应，改动时两处一起改
    const QString sql =
        QStringLiteral("SELECT l.log_id, l.action, l.user_id, u.username, l.create_time "
                       "FROM operation_log l "
                       "LEFT JOIN `user` u ON u.user_id = l.user_id "
                       "ORDER BY l.create_time DESC, l.log_id DESC LIMIT ? OFFSET ?");
    if (!pageQuery.prepare(sql)) {
        setError(error, QStringLiteral("操作日志查询语句预编译失败：%1")
                            .arg(pageQuery.lastError().text()));
        qWarning() << "操作日志查询语句预编译失败:" << pageQuery.lastError().text();
        return false;
    }

    pageQuery.addBindValue(pageSize);
    // OFFSET 公式只留一份在 LogPaging，避免列表与计数各算各的
    pageQuery.addBindValue(LogPaging::offsetOf(page, pageSize));

    if (!pageQuery.exec()) {
        setError(error, QStringLiteral("操作日志查询失败：%1").arg(pageQuery.lastError().text()));
        qWarning() << "操作日志查询失败:" << pageQuery.lastError().text();
        return false;
    }

    while (pageQuery.next()) {
        OperationLogRecord record;
        record.logId      = pageQuery.value(0).toLongLong();
        record.action     = pageQuery.value(1).toString();
        record.userId     = pageQuery.value(2).toInt();
        record.userName   = pageQuery.value(3).toString();
        // QMYSQL 驱动把 DATETIME 读成 UTC 标记的时间，界面统一用本地时间
        record.createTime = pageQuery.value(4).toDateTime().toLocalTime();
        records->append(record);
    }
    return true;
}

bool removeByIds(const QList<qint64>& logIds, int* removed, QString* error)
{
    if (removed != nullptr) {
        *removed = 0;
    }

    // 空列表是合法的「没有要删的」，不算失败
    if (logIds.isEmpty()) {
        return true;
    }

    for (const qint64 logId : logIds) {
        if (logId <= 0) {
            setError(error, QStringLiteral("日志ID无效"));
            return false;
        }
    }

    QSqlDatabase db = readyConnection(error);
    if (!db.isValid()) {
        return false;
    }

    // 占位符逐个生成，ID 只走绑定参数，绝不拼进 SQL 字符串
    QStringList placeholders;
    placeholders.reserve(logIds.size());
    for (qsizetype i = 0; i < logIds.size(); ++i) {
        placeholders << QStringLiteral("?");
    }
    const QString sql = QStringLiteral("DELETE FROM operation_log WHERE log_id IN (") +
                        placeholders.join(QStringLiteral(", ")) + QStringLiteral(")");

    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        setError(error,
                 QStringLiteral("删除操作日志语句预编译失败：%1").arg(query.lastError().text()));
        qWarning() << "删除操作日志语句预编译失败:" << query.lastError().text();
        return false;
    }

    for (const qint64 logId : logIds) {
        query.addBindValue(logId);
    }

    if (!query.exec()) {
        setError(error, QStringLiteral("删除操作日志失败：%1").arg(query.lastError().text()));
        qWarning() << "删除操作日志失败:" << query.lastError().text();
        return false;
    }

    // 页面上勾选的记录可能已在别处被删掉，实删数只有驱动知道
    if (removed != nullptr) {
        *removed = query.numRowsAffected();
    }
    return true;
}

} // namespace OperationLogRepository
