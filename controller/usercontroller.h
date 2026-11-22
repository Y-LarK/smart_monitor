#ifndef USERCONTROLLER_H
#define USERCONTROLLER_H

#include "../model/user.h"
#include <cstdint>

/**
 * @class UserController
 * @brief  用户的登录
 * 用返回值而非信号槽，因为调用方要根据结果就决定（刷新验证码/中止/继续），
 * 信号在连接被调用时返回值忽略
 */
class UserController
{
public:
    enum class Result : std::uint8_t
    {
        OK,
        InvalidInput,       ///< 空值或越界
        InvalidCredentials, ///< 查库但不匹配
        DbUnavailable       ///< SQL执行失败
    };

    struct Outcome
    {
        Result result = Result::InvalidInput;
        User user;       ///< 仅返回Ok时有效
        QString message; ///< View 层可直接展示的文案
    };

    /// 纯输入规则的检查结果，与登录结果分开
    struct InputCheck
    {
        bool ok = false;
        QString message;
    };

    UserController() = default;

    InputCheck validateInput(const QString& userName, const QString& password) const;

    Outcome login(const QString& userName, const QString& password);

    const User& currentUser() const;
    bool isLoggedIn() const;

    // 清空会话
    void logout();

private:
    User m_currentUser;
};

#endif // USERCONTROLLER_H
