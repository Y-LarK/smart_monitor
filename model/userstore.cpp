#include <QCryptographicHash>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

#include "../util/dbconn.h"
#include "userstore.h"

UserStore::Status UserStore::authenticate(const QString& userName, const QString& password,
                                          User* out, QString* error)
{
    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return Status::DbError;
    }

    const QString passwordHash = QString::fromLatin1(
        QCryptographicHash::hash(password.toUtf8(), QCryptographicHash::Md5).toHex());
    QSqlQuery query(db);
    const QString sqlAuthenticate =
        QStringLiteral("SELECT user_id, username FROM `user` WHERE username = ? AND password = ?");
    if (!query.prepare(sqlAuthenticate)) {
        if (error != nullptr) {
            *error = QStringLiteral("登录语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "登录语句预编译失败:" << query.lastError().text();
        return Status::DbError;
    }

    // 参数绑定
    query.addBindValue(userName);
    query.addBindValue(passwordHash);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("登录查询失败：%1").arg(query.lastError().text());
        }
        qWarning() << "登录查询失败:" << query.lastError().text();
        return Status::DbError;
    }

    // 查无行即失败
    if (!query.next()) {
        return Status::InvalidCredentials;
    }
    if (out != nullptr) {
        out->userId   = query.value(0).toInt();
        out->userName = query.value(1).toString();
    }
    return Status::OK;
}
