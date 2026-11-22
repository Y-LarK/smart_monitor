#include "abnormaleventrepository.h"
#include "../util/dbconn.h"
#include "imagerepository.h"
#include "logpaging.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <qlogging.h>

namespace AbnormalEventRepository
{

namespace {
void setError(QString* error, const QString& text)
{
    if (error != nullptr)
    {
        *error = text;
    }
}
} // namespace

qint64 insertEvent(const AbnormalEventRecord& record, QString* error)
{
    if (record.channelId < 1)
    {
        setError(error, QStringLiteral("通道号无效"));
        return 0;
    }
    if (!record.triggerTime.isValid())
    {
        setError(error, QStringLiteral("触发时间无效"));
        return 0;
    }
    if (record.images.isEmpty())
    {
        setError(error, QStringLiteral("没有可入库的异常截图"));
        return 0;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen())
    {
        setError(error, QStringLiteral("数据库未连接"));
        return 0;
    }

    // 事件与截图必须同进同退：只写一半会让「查看对应视频」和日志关联都对不上
    if (!db.transaction())
    {
        setError(error, QStringLiteral("开启事务失败：%1").arg(db.lastError().text()));
        return 0;
    }

    QSqlQuery eventQuery(db);
    const QString eventSql = QStringLiteral(
        "INSERT INTO abnormal_event (channel_id, trigger_time, image_count, video_path) "
        "VALUES (?, ?, ?, NULL)");
    if (!eventQuery.prepare(eventSql))
    {
        setError(error, QStringLiteral("异常事件入库语句预编译失败：%1")
                            .arg(eventQuery.lastError().text()));
        qWarning() << "异常事件入库语句预编译失败:" << eventQuery.lastError().text();
        db.rollback();
        return 0;
    }

    eventQuery.addBindValue(record.channelId);
    eventQuery.addBindValue(record.triggerTime);
    eventQuery.addBindValue(record.images.size());

    if (!eventQuery.exec())
    {
        setError(error,
                 QStringLiteral("异常事件入库失败：%1").arg(eventQuery.lastError().text()));
        qWarning() << "异常事件入库失败:" << eventQuery.lastError().text();
        db.rollback();
        return 0;
    }

    const qint64 eventId = eventQuery.lastInsertId().toLongLong();
    if (eventId <= 0)
    {
        setError(error, QStringLiteral("无法获取异常事件ID"));
        qWarning() << "异常事件入库后取不到自增ID";
        db.rollback();
        return 0;
    }

    for (const AbnormalImageItem& item : record.images)
    {
        if (!ImageRepository::insertAbnormal(item, record.channelId, eventId, db, error))
        {
            // 图片文件已落盘，不删除；只回滚数据库侧，避免留下指向不完整事件的记录
            qWarning() << "异常截图入库失败，事件" << eventId << "回滚:" << item.imageName;
            db.rollback();
            return 0;
        }
    }

    if (!db.commit())
    {
        setError(error, QStringLiteral("提交事务失败：%1").arg(db.lastError().text()));
        qWarning() << "异常事件提交失败:" << db.lastError().text();
        db.rollback();
        return 0;
    }
    return eventId;
}

bool setVideoPath(qint64 eventId, const QString& videoPath, QString* error)
{
    if (eventId <= 0 || videoPath.isEmpty())
    {
        setError(error, QStringLiteral("事件ID或录像路径为空"));
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen())
    {
        setError(error, QStringLiteral("数据库未连接"));
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(
            QStringLiteral("UPDATE abnormal_event SET video_path = ? WHERE event_id = ?")))
    {
        setError(error, QStringLiteral("异常事件更新语句预编译失败：%1")
                            .arg(query.lastError().text()));
        qWarning() << "异常事件更新语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(videoPath);
    query.addBindValue(eventId);

    if (!query.exec())
    {
        setError(error, query.lastError().text());
        qWarning() << "异常事件回填录像路径失败:" << query.lastError().text();
        return false;
    }
    // MySQL 在「新值与旧值相同」时 numRowsAffected 也为 0，不能据此判失败
    return true;
}

bool updateImageCount(qint64 eventId, int imageCount, const QSqlDatabase& db, QString* error)
{
    if (eventId <= 0)
    {
        setError(error, QStringLiteral("异常事件ID无效"));
        return false;
    }
    if (imageCount < 0)
    {
        setError(error, QStringLiteral("图片数量无效"));
        return false;
    }
    if (!db.isValid() || !db.isOpen())
    {
        setError(error, QStringLiteral("数据库未连接"));
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(
            QStringLiteral("UPDATE abnormal_event SET image_count = ? WHERE event_id = ?")))
    {
        setError(error, QStringLiteral("事件图片数更新语句预编译失败：%1")
                            .arg(query.lastError().text()));
        qWarning() << "事件图片数更新语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(imageCount);
    query.addBindValue(eventId);

    if (!query.exec())
    {
        setError(error, query.lastError().text());
        qWarning() << "事件图片数更新失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool removeEvent(qint64 eventId, const QSqlDatabase& db, QString* error)
{
    if (eventId <= 0)
    {
        setError(error, QStringLiteral("异常事件ID无效"));
        return false;
    }
    if (!db.isValid() || !db.isOpen())
    {
        setError(error, QStringLiteral("数据库未连接"));
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("DELETE FROM abnormal_event WHERE event_id = ?")))
    {
        setError(error,
                 QStringLiteral("删除异常事件语句预编译失败：%1").arg(query.lastError().text()));
        qWarning() << "删除异常事件语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(eventId);

    if (!query.exec())
    {
        setError(error, QStringLiteral("删除异常事件失败：%1").arg(query.lastError().text()));
        qWarning() << "删除异常事件失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool queryLogPage(int page, int pageSize, QList<AbnormalLogRecord>* records, int* total,
                  QString* error)
{
    if (records == nullptr || total == nullptr)
    {
        setError(error, QStringLiteral("查询参数为空"));
        return false;
    }

    records->clear();
    *total = 0;

    // 负数 OFFSET 会被 MySQL 当语法错误，先挡掉
    if (page < 1 || pageSize < 1)
    {
        setError(error, QStringLiteral("分页参数无效"));
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen())
    {
        setError(error, QStringLiteral("数据库未连接"));
        return false;
    }

    QSqlQuery countQuery(db);
    if (!countQuery.prepare(QStringLiteral("SELECT COUNT(*) FROM abnormal_event")) ||
        !countQuery.exec() || !countQuery.next())
    {
        setError(error,
                 QStringLiteral("异常日志计数失败：%1").arg(countQuery.lastError().text()));
        qWarning() << "异常日志计数失败:" << countQuery.lastError().text();
        return false;
    }
    *total = countQuery.value(0).toInt();
    // 没有结果时不再查明细，页码由调用方按 total==0 处理
    if (*total == 0)
    {
        return true;
    }

    QSqlQuery pageQuery(db);
    // 列顺序与下方取值下标严格对应，改动时两处一起改
    const QString sql =
        QStringLiteral("SELECT e.event_id, e.trigger_time, e.channel_id, c.channel_name, "
                       "e.event_type, e.image_count, e.video_path "
                       "FROM abnormal_event e "
                       "LEFT JOIN camera_channel c ON c.channel_id = e.channel_id "
                       "ORDER BY e.trigger_time DESC, e.event_id DESC LIMIT ? OFFSET ?");
    if (!pageQuery.prepare(sql))
    {
        // 旧库没执行迁移时会在这里报「Unknown column 'e.event_type'」，
        // 界面只显示原始 SQL 错误，不知道该怎么办，故直接带上迁移指引
        setError(error, QStringLiteral("异常日志查询语句预编译失败：%1"
                                       "（若提示缺少 event_type 列，请执行 "
                                       "sql/smart_monitor.sql 末尾的 ALTER 语句）")
                            .arg(pageQuery.lastError().text()));
        qWarning() << "异常日志查询语句预编译失败:" << pageQuery.lastError().text();
        return false;
    }

    pageQuery.addBindValue(pageSize);
    // OFFSET 公式只留一份在 LogPaging，避免列表与计数各算各的
    pageQuery.addBindValue(LogPaging::offsetOf(page, pageSize));

    if (!pageQuery.exec())
    {
        setError(error, QStringLiteral("异常日志查询失败：%1"
                                       "（若提示缺少 event_type 列，请执行 "
                                       "sql/smart_monitor.sql 末尾的 ALTER 语句）")
                            .arg(pageQuery.lastError().text()));
        qWarning() << "异常日志查询失败:" << pageQuery.lastError().text();
        return false;
    }

    while (pageQuery.next())
    {
        AbnormalLogRecord record;
        record.eventId     = pageQuery.value(0).toLongLong();
        // QMYSQL 驱动把 DATETIME 读成 UTC 标记的时间，界面统一用本地时间
        record.triggerTime = pageQuery.value(1).toDateTime().toLocalTime();
        record.channelId   = pageQuery.value(2).toInt();
        record.channelName = pageQuery.value(3).toString();
        record.eventType   = pageQuery.value(4).toString();
        record.imageCount  = pageQuery.value(5).toInt();
        record.videoPath   = pageQuery.value(6).toString();
        records->append(record);
    }
    return true;
}

bool removeEvents(const QList<qint64>& eventIds, int* removed, QString* error)
{
    if (removed != nullptr)
    {
        *removed = 0;
    }

    // 空列表是合法的「没有要删的」，不算失败
    if (eventIds.isEmpty())
    {
        return true;
    }

    for (const qint64 eventId : eventIds)
    {
        if (eventId <= 0)
        {
            setError(error, QStringLiteral("异常事件ID无效"));
            return false;
        }
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen())
    {
        setError(error, QStringLiteral("数据库未连接"));
        return false;
    }

    // 占位符逐个生成，ID 只走绑定参数，绝不拼进 SQL 字符串
    QStringList placeholders;
    placeholders.reserve(eventIds.size());
    for (qsizetype i = 0; i < eventIds.size(); ++i)
    {
        placeholders << QStringLiteral("?");
    }
    const QString sql = QStringLiteral("DELETE FROM abnormal_event WHERE event_id IN (") +
                        placeholders.join(QStringLiteral(", ")) + QStringLiteral(")");

    QSqlQuery query(db);
    if (!query.prepare(sql))
    {
        setError(error, QStringLiteral("删除异常日志语句预编译失败：%1")
                            .arg(query.lastError().text()));
        qWarning() << "删除异常日志语句预编译失败:" << query.lastError().text();
        return false;
    }

    for (const qint64 eventId : eventIds)
    {
        query.addBindValue(eventId);
    }

    if (!query.exec())
    {
        setError(error, QStringLiteral("删除异常日志失败：%1").arg(query.lastError().text()));
        qWarning() << "删除异常日志失败:" << query.lastError().text();
        return false;
    }

    // 页面上勾选的事件可能已在别处被删掉，实删数只有驱动知道
    if (removed != nullptr)
    {
        *removed = query.numRowsAffected();
    }
    return true;
}

} // namespace AbnormalEventRepository
