#include "usercontroller.h"
#include "../model/userstore.h"

#include <QRegularExpression>

UserController::InputCheck UserController::validateInput(const QString& userName,
                                                         const QString& password) const
{
    InputCheck check;

    const QString name = userName.trimmed();
    if (name.isEmpty() || password.isEmpty()) {
        check.message = QStringLiteral("请输入用户名和密码");
        return check;
    }
    static const QRegularExpression kUserNamePattern(QStringLiteral("^[A-Za-z0-9]{6,10}$"));
    static const QRegularExpression kPasswordPattern(QStringLiteral("^[A-Za-z0-9]{6,8}$"));

    if (!kUserNamePattern.match(name).hasMatch()) {
        check.message = QStringLiteral("用户名须为 6-10 位数字或英文字母");
        return check;
    }

    if (!kPasswordPattern.match(password).hasMatch()) {
        check.message = QStringLiteral("密码须为 6-8 位数字或英文字母");
        return check;
    }

    check.ok = true;
    return check;
}

UserController::Outcome UserController::login(const QString& userName, const QString& password)
{
    Outcome outcome;

    const InputCheck check = validateInput(userName, password);
    if (!check.ok) {
        outcome.result  = Result::InvalidInput;
        outcome.message = check.message;
        return outcome;
    }

    User authenticated;
    QString dbError;
    const UserStore::Status status =
        UserStore::authenticate(userName.trimmed(), password, &authenticated, &dbError);

    switch (status) {
    case UserStore::Status::OK: {
        m_currentUser   = authenticated;
        outcome.result  = Result::OK;
        outcome.user    = m_currentUser;
        outcome.message = QStringLiteral("登录成功");
        return outcome;
    }
    case UserStore::Status::InvalidCredentials: {
        outcome.result  = Result::InvalidCredentials;
        outcome.message = QStringLiteral("用户名或密码错误");
        return outcome;
    }
    case UserStore::Status::DbError: {
        outcome.result  = Result::DbUnavailable;
        outcome.message = QStringLiteral("数据库访问失败：%1").arg(dbError);
        return outcome;
    }
    }
    return outcome;
}

const User& UserController::currentUser() const
{
    return m_currentUser;
}

bool UserController::isLoggedIn() const
{
    return m_currentUser.isValid();
}

void UserController::logout()
{
    m_currentUser = User{};
}
