#include "imagerepository.h"
#include "../util/dbconn.h"
#include "imagequeryconditions.h"

#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <qlogging.h>

namespace ImageRepository {

bool insertManual(const ManualImageRecord& record, QString* error)
{
    if (record.imageName.isEmpty() || record.imagePath.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("图片名称或路径为空");
        }
        return false;
    }

    if (record.channelId < 1) {
        if (error != nullptr) {
            *error = QStringLiteral("通道号无效");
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

    // image_type = 0 表示手动截图，event_id 显式写 NULL（手动截图不关联异常事件）
    QSqlQuery query(db);
    const QString sql = QStringLiteral("INSERT INTO feature_image (image_name, image_path, "
                                       "create_time, image_type, channel_id, "
                                       "event_id) VALUES (?, ?, ?, 0, ?, NULL)");
    if (!query.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("图片入库语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "图片入库语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(record.imageName);
    query.addBindValue(record.imagePath);
    query.addBindValue(record.createTime);
    query.addBindValue(record.channelId);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        qWarning() << "手动截图入库失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool insertAbnormal(const AbnormalImageItem& item, int channelId, qint64 eventId,
                    const QSqlDatabase& db, QString* error)
{
    if (item.imageName.isEmpty() || item.imagePath.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("图片名称或路径为空");
        }
        return false;
    }

    if (channelId < 1) {
        if (error != nullptr) {
            *error = QStringLiteral("通道号无效");
        }
        return false;
    }

    if (eventId <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("异常事件ID无效");
        }
        return false;
    }

    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    // image_type = 1 表示异常自动截图，event_id 必须指向本次事件
    QSqlQuery query(db);
    const QString sql = QStringLiteral("INSERT INTO feature_image (image_name, image_path, "
                                       "create_time, image_type, channel_id, "
                                       "event_id) VALUES (?, ?, ?, 1, ?, ?)");
    if (!query.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("异常截图入库语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "异常截图入库语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(item.imageName);
    query.addBindValue(item.imagePath);
    query.addBindValue(item.createTime);
    query.addBindValue(channelId);
    query.addBindValue(eventId);

    if (!query.exec()) {
        if (error != nullptr) {
            *error = query.lastError().text();
        }
        qWarning() << "异常截图入库失败:" << query.lastError().text();
        return false;
    }
    return true;
}

namespace {

/// 把 WHERE 的绑定值按顺序写进语句；条件与绑定值必须同源同序
void bindConditions(QSqlQuery& statement, const QVariantList& values)
{
    for (const QVariant& value : values) {
        statement.addBindValue(value);
    }
}

/// 列顺序与 queryPage 的 SELECT 严格对应，改动时两处一起改
ImageRecord readRecord(const QSqlQuery& query)
{
    ImageRecord record;
    record.imageId    = query.value(0).toLongLong();
    record.imageName  = query.value(1).toString();
    record.imagePath  = query.value(2).toString();
    // QMYSQL 驱动把 DATETIME 读成 UTC 标记的时间，界面统一用本地时间
    record.createTime = query.value(3).toDateTime().toLocalTime();
    record.imageType  = query.value(4).toInt();
    record.channelId  = query.value(5).toInt();
    // event_id 为 NULL 表示手动截图/无关联事件，DTO 用 0 表示
    record.eventId     = query.value(6).isNull() ? 0 : query.value(6).toLongLong();
    record.triggerTime = query.value(7).toDateTime().toLocalTime();
    record.videoPath   = query.value(8).toString();
    return record;
}

/// 用与明细查询完全相同的 WHERE 取总数，避免两处条件不一致
bool fetchTotal(const QSqlDatabase& db, const ImageQueryConditions::QueryParts& conditions,
                int* total, QString* error)
{
    QSqlQuery countQuery(db);
    if (!countQuery.prepare(QStringLiteral("SELECT COUNT(*)") + conditions.where)) {
        if (error != nullptr) {
            *error =
                QStringLiteral("图片计数语句预编译失败：%1").arg(countQuery.lastError().text());
        }
        qWarning() << "图片计数语句预编译失败:" << countQuery.lastError().text();
        return false;
    }

    bindConditions(countQuery, conditions.bindValues);
    if (!countQuery.exec() || !countQuery.next()) {
        if (error != nullptr) {
            *error = QStringLiteral("图片计数失败：%1").arg(countQuery.lastError().text());
        }
        qWarning() << "图片计数失败:" << countQuery.lastError().text();
        return false;
    }

    *total = countQuery.value(0).toInt();
    return true;
}

} // namespace

bool queryPage(const ImageQuery& query, int page, int pageSize, QList<ImageRecord>* records,
               int* total, QString* error)
{
    if (records == nullptr || total == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("查询参数为空");
        }
        return false;
    }

    records->clear();
    *total = 0;

    // page/pageSize 越界会产生负数 OFFSET，MySQL 直接报语法错误，先挡掉
    if (page < 1 || pageSize < 1) {
        if (error != nullptr) {
            *error = QStringLiteral("分页参数无效");
        }
        return false;
    }

    // 条件校验与构建都在 ImageQueryConditions：条件片段与绑定值同源，可脱离数据库单测
    if (!ImageQueryConditions::validate(query, error)) {
        return false;
    }

    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    const ImageQueryConditions::QueryParts conditions = ImageQueryConditions::build(query);

    if (!fetchTotal(db, conditions, total, error)) {
        return false;
    }

    // 没有结果时不再查明细，页码由调用方按 total==0 处理
    if (*total == 0) {
        return true;
    }

    QSqlQuery pageQuery(db);
    // LEFT JOIN 的列顺序与下方取值下标严格对应，改动时两处一起改
    const QString sql =
        QStringLiteral("SELECT i.image_id, i.image_name, i.image_path, i.create_time, "
                       "i.image_type, i.channel_id, i.event_id, e.trigger_time, e.video_path") +
        conditions.where +
        QStringLiteral(" ORDER BY i.create_time DESC, i.image_id DESC LIMIT ? OFFSET ?");
    if (!pageQuery.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("图片查询语句预编译失败：%1").arg(pageQuery.lastError().text());
        }
        qWarning() << "图片查询语句预编译失败:" << pageQuery.lastError().text();
        return false;
    }
    bindConditions(pageQuery, conditions.bindValues);
    pageQuery.addBindValue(pageSize);
    pageQuery.addBindValue((page - 1) * pageSize);

    if (!pageQuery.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("图片查询失败：%1").arg(pageQuery.lastError().text());
        }
        qWarning() << "图片查询失败:" << pageQuery.lastError().text();
        return false;
    }

    while (pageQuery.next()) {
        records->append(readRecord(pageQuery));
    }
    return true;
}

bool removeByIds(const QList<qint64>& imageIds, const QSqlDatabase& db, QString* error)
{
    // 空列表是合法的「没有要删的」，不算失败
    if (imageIds.isEmpty()) {
        return true;
    }

    for (const qint64 imageId : imageIds) {
        if (imageId <= 0) {
            if (error != nullptr) {
                *error = QStringLiteral("图片ID无效");
            }
            return false;
        }
    }

    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    // 占位符逐个生成，ID 只走绑定参数，绝不拼进 SQL 字符串
    QStringList placeholders;
    placeholders.reserve(imageIds.size());
    for (qsizetype i = 0; i < imageIds.size(); ++i) {
        placeholders << QStringLiteral("?");
    }
    const QString sql = QStringLiteral("DELETE FROM feature_image WHERE image_id IN (") +
                        placeholders.join(QStringLiteral(", ")) + QStringLiteral(")");

    QSqlQuery query(db);
    if (!query.prepare(sql)) {
        if (error != nullptr) {
            *error = QStringLiteral("删除图片语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "删除图片语句预编译失败:" << query.lastError().text();
        return false;
    }

    for (const qint64 imageId : imageIds) {
        query.addBindValue(imageId);
    }

    if (!query.exec()) {
        if (error != nullptr) {
            *error = QStringLiteral("删除图片失败：%1").arg(query.lastError().text());
        }
        qWarning() << "删除图片失败:" << query.lastError().text();
        return false;
    }
    return true;
}

bool countByEvent(qint64 eventId, const QSqlDatabase& db, int* count, QString* error)
{
    if (count == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("统计参数为空");
        }
        return false;
    }
    *count = 0;

    if (eventId <= 0) {
        if (error != nullptr) {
            *error = QStringLiteral("异常事件ID无效");
        }
        return false;
    }

    if (!db.isValid() || !db.isOpen()) {
        if (error != nullptr) {
            *error = QStringLiteral("数据库未连接");
        }
        return false;
    }

    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("SELECT COUNT(*) FROM feature_image WHERE event_id = ?"))) {
        if (error != nullptr) {
            *error = QStringLiteral("图片计数语句预编译失败：%1").arg(query.lastError().text());
        }
        qWarning() << "事件图片计数语句预编译失败:" << query.lastError().text();
        return false;
    }

    query.addBindValue(eventId);

    if (!query.exec() || !query.next()) {
        if (error != nullptr) {
            *error = QStringLiteral("图片计数失败：%1").arg(query.lastError().text());
        }
        qWarning() << "事件图片计数失败:" << query.lastError().text();
        return false;
    }

    *count = query.value(0).toInt();
    return true;
}

} // namespace ImageRepository
