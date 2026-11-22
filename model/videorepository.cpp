#include "videorepository.h"
#include "../util/dbconn.h"
#include "queryconditions.h"
#include "videorecord.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHashFunctions>
#include <QObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <qlogging.h>

bool VideoRepository::insertSegment(const SegmentRecord& record, QString* error)
{
    if (!record.error.isEmpty()) {
        if (error != nullptr) {
            *error = record.error;
        }
        return false;
    }

    // 入库前确认文件真的落盘，否则回看列表会出现点不开的条目
    if (record.filePath.isEmpty() || !QFileInfo::exists(record.filePath)) {
        if (error != nullptr) {
            *error = QStringLiteral("录像文件不存在：%1").arg(record.filePath);
        }
        qWarning() << "录像文件不存在，跳过入库:" << record.filePath;
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    QSqlQuery query(db);
    const QString sql =
        QStringLiteral("INSERT INTO video (video_name, video_path, video_duration, create_time, "
                       "video_type, channel_id) VALUES (?, ?, ?, ?, ?, ?)");
    if (!query.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("录像入库语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "录像入库语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(record.fileName);
    query.addBindValue(record.filePath);
    query.addBindValue(record.durationSec);
    query.addBindValue(record.startTime);
    query.addBindValue(static_cast<int>(record.kind));
    query.addBindValue(record.channelId);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        qWarning() << "录像入库失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool VideoRepository::queryPage(const VideoQuery& query, int page, int pageSize,
                                QList<VideoRecord>* records, int* total, QString* error)
{
    if (records == nullptr || total == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("查询参数为空");
        }
        return false;
    }

    records->clear();
    *total = 0;

    if (!query.date.isValid() || !query.startTime.isValid() || !query.endTime.isValid()) {

        if (error != nullptr) {
            *error = QStringLiteral("日期或时间无效");
        }
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    // 条件与绑定值出自同一份数据，计数与明细共用，物理上不可能不一致。
    // 构建逻辑在 QueryConditions 里，可脱离数据库单测（tests/test_queryconditions.cpp）
    const QueryConditions::QueryParts conditions = QueryConditions::build(query);
    const QString where                          = conditions.where;

    auto bindConditions = [&conditions](QSqlQuery& statement) {
        for (const QVariant& value : conditions.bindValues) {
            statement.addBindValue(value);
        }
    };

    QSqlQuery countQuery(db);
    if (!countQuery.prepare(QStringLiteral("SELECT COUNT(*)") + where)) {
        if (error != nullptr) {
            *error =
                QStringLiteral("录像计数语句预编译失败：%1").arg(countQuery.lastError().text());
        }
        qWarning() << "录像计数语句预编译失败:" << countQuery.lastError().text();
        return false;
    }

    bindConditions(countQuery);
    if (!countQuery.exec() || !countQuery.next()) {
        if (error != nullptr) {
            *error = QStringLiteral("录像计数失败：%1").arg(countQuery.lastError().text());
        }
        qWarning() << "录像计数失败:" << countQuery.lastError().text();
        return false;
    }
    *total = countQuery.value(0).toInt();

    // 没有结果时不再查明细，页码由调用方按 total==0 处理
    if (*total == 0) {
        return true;
    }

    QSqlQuery pageQuery(db);
    const QString sql =
        QStringLiteral("SELECT video_id, video_name, video_path, video_duration, "
                       "create_time, video_type, channel_id") +
        where + QStringLiteral(" ORDER BY create_time DESC, video_id DESC LIMIT ? OFFSET ?");
    if (!pageQuery.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("录像查询语句预编译失败：%1").arg(pageQuery.lastError().text());
        }
        qWarning() << "录像查询语句预编译失败:" << pageQuery.lastError().text();
        return false;
    }
    bindConditions(pageQuery);
    pageQuery.addBindValue(pageSize);
    pageQuery.addBindValue((page - 1) * pageSize);

    if (!pageQuery.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("录像查询失败：%1").arg(pageQuery.lastError().text());
        }
        qWarning() << "录像查询失败:" << pageQuery.lastError().text();
        return false;
    }

    while (pageQuery.next()) {
        VideoRecord record;
        record.videoId     = pageQuery.value(0).toLongLong();
        record.name        = pageQuery.value(1).toString();
        record.path        = pageQuery.value(2).toString();
        record.durationSec = pageQuery.value(3).toInt();
        // QMYSQL 驱动把 DATETIME 读成 UTC 标记的时间，界面统一用本地时间
        record.createTime  = pageQuery.value(4).toDateTime().toLocalTime();
        record.videoType   = pageQuery.value(5).toInt();
        record.channelId   = pageQuery.value(6).toInt();
        records->append(record);
    }
    return true;
}

bool VideoRepository::findByPath(const QString& videoPath, VideoRecord* record, QString* error)
{
    if (record == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("查询参数为空");
        }
        return false;
    }
    if (videoPath.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("录像路径为空");
        }
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    // 列顺序与 queryPage 保持一致，两处改动时同步维护
    QSqlQuery query(db);
    const QString sql = QStringLiteral("SELECT video_id, video_name, video_path, video_duration, "
                                       "create_time, video_type, channel_id FROM video "
                                       "WHERE video_path = ? LIMIT 1");
    if (!query.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("录像查询语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "按路径查询录像语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(videoPath);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("录像查询失败：%1").arg(query.lastError().text());
        }
        qWarning() << "按路径查询录像失败:" << query.lastError().text();
        return false;
    }

    // 事件记录了录像路径但 video 表没有对应行：说明文件/记录不一致，按「不存在」处理
    if (!query.next()) {
        if (error != nullptr) {
            *error = QStringLiteral("关联录像不存在");
        }
        return false;
    }

    record->videoId     = query.value(0).toLongLong();
    record->name        = query.value(1).toString();
    record->path        = query.value(2).toString();
    record->durationSec = query.value(3).toInt();
    record->createTime  = query.value(4).toDateTime().toLocalTime();
    record->videoType   = query.value(5).toInt();
    record->channelId   = query.value(6).toInt();
    return true;
}
