#include "exceptionlogrepository.h"
#include "../util/dbconn.h"
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

bool ExceptionLogRepository::insert(const QString& logType, const QString& message, QString* error)
{
    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(
            QStringLiteral("INSERT INTO exception_log (log_type, message) VALUES (?, ?)"))) {
        if (error != nullptr) {
            *error = QStringLiteral("异常日志语句预编译失败：%1").arg(query.lastError().text());
            qWarning() << "异常日志语句预编译失败:" << query.lastError().text();
            return false;
        }
    }

    query.addBindValue(logType);
    query.addBindValue(message);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        qWarning() << "异常日志入库失败:" << query.lastError().text();
        return false;
    }
    return true;
}
