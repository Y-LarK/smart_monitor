#ifndef STARTUPCHECK_H
#define STARTUPCHECK_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QtContainerFwd>

namespace StartupCheck {

/**
 * @brief  检查数据库连接
 * @param reason 失败原因
 * @return 返回 true 检查通过
 */
bool checkDatabase(QString* reason = nullptr);

/**
 * @brief  检查表是否齐全
 * @param reason
 * @return 返回 true 检查通过
 */
bool checkTables(QString* reason = nullptr);

/**
 * @brief 检查存储根目录下的 videos / pictures 能否创建文件
 * @param baseDir 基础存储路径
 * @param reason
 * @return 返回 true 检查通过
 */
bool checkStorage(const QString& baseDir, QString* reason = nullptr);

/**
 * @brief  依次执行以上三项，全部跑完返回
 * @param baseDir
 * @param failures
 * @return 全部通过返回 true
 */
bool runAll(const QString& baseDir, QStringList* failures = nullptr);

} // namespace StartupCheck

#endif // STARTUPCHECK_H
