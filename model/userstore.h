#ifndef USERSTORE_H
#define USERSTORE_H

#include "user.h"

#include <QObject>
#include <cstdint>

/**
 * @brief 用户表的持久化访问
 * 做SQL查询，不做业务判断
 */

namespace UserStore {

enum class Status : std::uint8_t
{
    OK,                 ///< 验证成功
    InvalidCredentials, ///< 用户不存在或密码错误
    DbError             ///< Db问题, 失败原因写入 error
};

/**
 * @brief 校验一组账号密码
 * @param out 成功时写入 userId 和 userName, 失败时保存原状
 * @param error 仅 DbError 时写入可直接展示的原因
 */
Status authenticate(const QString& userName, const QString& password, User* out,
                    QString* error = nullptr);

} // namespace UserStore

#endif // !USERSTORE_H
