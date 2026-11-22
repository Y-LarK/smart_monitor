#include "startupcheck.h"
#include "../model/storagepaths.h"
#include "dbconn.h"
#include "filehelper.h"

#include <QObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QtContainerFwd>

namespace {
// 与 sql/smart_monitor.sql 保持同步；新增表时两处都要改
const QStringList kRequiredTables = {
    QStringLiteral("user"),          QStringLiteral("camera_channel"),
    QStringLiteral("video"),         QStringLiteral("abnormal_event"),
    QStringLiteral("feature_image"), QStringLiteral("operation_log"),
    QStringLiteral("exception_log")};

} // namespace

/**
 * @brief  检查数据库连接
 * @param reason 失败原因
 * @return 返回 true 检查通过
 */
bool StartupCheck::checkDatabase(QString* reason)
{
    return DbConn::instance().open(reason);
}

/**
 * @brief  检查表是否齐全
 * @param reason
 * @return 返回 true 检查通过
 */
bool StartupCheck::checkTables(QString* reason)
{
    QSqlDatabase db = DbConn::instance().connection();
    if (!db.isValid() || !db.isOpen()) {
        if (reason != nullptr) {
            *reason = QStringLiteral("数据库未连接，无法检查数据表");
        }
        return false;
    }

    // 建立连接
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT table_name FROM information_schema.tables "
                                   "WHERE table_schema = DATABASE()"))) {
        if (reason != nullptr) {
            *reason = QStringLiteral("查询数据表列表失败：%1").arg(query.lastError().text());
        }
        return false;
    }

    QSet<QString> existing;
    while (query.next()) {
        existing.insert(query.value(0).toString());
    }

    QStringList missing;
    for (const QString& table : kRequiredTables) {
        if (!existing.contains(table)) {
            missing.append(table);
        }
    }
    if (!missing.isEmpty()) {
        if (reason != nullptr) {
            *reason = QStringLiteral("缺少数据表：%1").arg(missing.join(QStringLiteral("、")));
        }
        return false;
    }
    return true;
}

/**
 * @brief 检查存储目录能否创建文件
 * @param saveDir
 * @param reason
 * @return 返回 true 检查通过
 */
bool StartupCheck::checkStorage(const QString& baseDir, QString* reason)
{
    if (baseDir.isEmpty()) {
        if (reason != nullptr)
            *reason = QStringLiteral("未配置存储根目录");
        return false;
    }

    // 目录可能被用户手删或换盘，先补齐再逐个探测可写性
    QString layoutError;
    if (!StoragePaths::ensureLayout(baseDir, &layoutError)) {
        if (reason != nullptr)
            *reason = layoutError;
        return false;
    }

    // 两个子目录分别探测，文案带上具体目录名，便于判断是哪块盘不可写
    QString subReason;
    const QString videoDir = StoragePaths::videoDir(baseDir);
    if (!FileHelper::isDirWritable(videoDir, &subReason)) {
        if (reason != nullptr)
            *reason = QStringLiteral("录像目录不可写：%1（%2）").arg(videoDir, subReason);
        return false;
    }

    const QString pictureDir = StoragePaths::pictureDir(baseDir);
    if (!FileHelper::isDirWritable(pictureDir, &subReason)) {
        if (reason != nullptr)
            *reason = QStringLiteral("图片目录不可写：%1（%2）").arg(pictureDir, subReason);
        return false;
    }
    return true;
}

/**
 * @brief  依次执行以上三项，全部跑完返回
 * @param saveDir
 * @param failures
 * @return 全部通过返回 true
 */
bool StartupCheck::runAll(const QString& saveDir, QStringList* failures)
{
    QStringList errs;
    QString reason;
    if (!checkDatabase(&reason)) {
        errs.append(QStringLiteral("【数据库连接】%1").arg(reason));
    } else if (!checkTables(&reason)) {
        errs.append(QStringLiteral("【数据表】%1").arg(reason));
    }

    if (!checkStorage(saveDir, &reason)) {
        errs.append(QStringLiteral("【存储目录】%1").arg(reason));
    }
    if (failures != nullptr) {
        *failures = errs;
    }
    return errs.isEmpty();
}
