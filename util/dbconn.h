#ifndef DBCONN_H
#define DBCONN_H

#include <QObject>
#include <QSqlDatabase>
#include <qtypes.h>

/**
 * @class DbConn
 * @brief  MySql 单例链接
 * 只保存连接名，不保存对象
 * 句柄存活期都算连接在用，此时remove会触发警号，所以按名称从全局连接表中取用
 * @note
 */
class DbConn
{
public:
    DbConn(const DbConn&)            = delete;
    DbConn& operator=(const DbConn&) = delete;

    static DbConn& instance();

    // 从 db.ini 中读取参数并建立连接，连接上返回true
    bool open(QString* error = nullptr);

    // 关闭链接并从Qt全局连接表中移除
    void close();

    bool isOpen() const;

    // 取链接，未open时返回无效对象
    QSqlDatabase connection() const;

private:
    static QString configFilePath();

    DbConn()  = default;
    ~DbConn() = default;
};

#endif // DBCONN_H
