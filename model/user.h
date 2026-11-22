#ifndef USER_H
#define USER_H

#include <QObject>

/**
 * @struct User
 * @brief  登录成功后的用户身份
 */
struct User
{
    int userId = 0; ///< 0 表示无效
    QString userName;
    bool isValid() const
    {
        return userId > 0;
    }
};

#endif // USER_H
