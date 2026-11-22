#include "dbconn.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QObject>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <qtypes.h>

namespace {

// 在编译期生成适合 QString 使用的 UTF-16 字符串数据，运行时不需要再进行 UTF-8 到 UTF-16 的转换。
const QString kConnectionName = QStringLiteral("smart_monitor");

} // namespace

DbConn& DbConn::instance()
{
    // 函数内静态变量初始化是线程安全的
    static DbConn s_instance;
    return s_instance;
}

QString DbConn::configFilePath()
{
    return QCoreApplication::applicationDirPath() + "/db.ini";
}

bool DbConn::open(QString* error)
{
    if (isOpen()) {
        return true;
    }

    const QString iniPath = configFilePath();
    if (!QFileInfo::exists(iniPath)) {
        if (error != nullptr) {
            *error = QString("数据库配置文件不存在：%1").arg(iniPath);
        }
        qWarning() << "数据库配置文件不存在:" << iniPath;
        return false;
    }

    QSettings settings(iniPath, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("mysql"));
    const QString host     = settings.value(QStringLiteral("host")).toString();
    const int port         = settings.value(QStringLiteral("port")).toInt();
    const QString dbName   = settings.value(QStringLiteral("database")).toString();
    const QString user     = settings.value(QStringLiteral("user")).toString();
    const QString password = settings.value(QStringLiteral("password")).toString();
    settings.endGroup();

    if (host.isEmpty() || dbName.isEmpty() || user.isEmpty()) {
        if (error != nullptr) {
            *error = QString("db.ini 缺少必要字段（host/database/user）：%1").arg(iniPath);
        }
        qWarning() << "db.ini 配置不完整:" << iniPath;
        return false;
    }

    // 同名连接已存在，addDatabase会替换，被替换的旧连接若仍被引用会触发Qt警告
    if (QSqlDatabase::contains(kConnectionName)) {
        QSqlDatabase::removeDatabase(kConnectionName);
    }

    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QMYSQL"), kConnectionName);
    db.setHostName(host);
    db.setPort(port);
    db.setDatabaseName(dbName);
    db.setUserName(user);
    db.setPassword(password);

    if (!db.open()) {
        const QString msg = db.lastError().text();
        if (error != nullptr) {
            *error = msg;
        }
        qWarning() << "数据库连接失败:" << msg;

        // 失败也要移除，否则半初始化的连接会一直占着这个名字
        db = QSqlDatabase(); // 释放副本后 removeDatabase 才安全
        QSqlDatabase::removeDatabase(kConnectionName);
        return false;
    }

    // Qt 的 QMYSQL 驱动按 UTC 收发 QDateTime（写入前 toUTC，读出标记为 UTC），
    // 但 CURRENT_TIMESTAMP 取服务器时区。把会话时区固定为 UTC 后两种来源一致，
    // 展示层统一 toLocalTime() 即可还原成本地时间。
    {
        QSqlQuery tzQuery(db);
        if (!tzQuery.exec(QStringLiteral("SET time_zone = '+00:00'"))) {
            qWarning() << "设置数据库会话时区失败:" << tzQuery.lastError().text();
        }
    }
    return true;
}

void DbConn::close()
{
    if (!QSqlDatabase::contains(kConnectionName)) {
        return;
    }

    {
        // 副本，在remove前析构
        QSqlDatabase db = QSqlDatabase::database(kConnectionName, false);
        if (db.isOpen()) {
            db.close();
        }
    }
    QSqlDatabase::removeDatabase(kConnectionName);
}

bool DbConn::isOpen() const
{
    return QSqlDatabase::database(kConnectionName, false).isOpen();
}

QSqlDatabase DbConn::connection() const
{
    return QSqlDatabase::database(kConnectionName, false);
}
