#ifndef LOGINWIDGET_H
#define LOGINWIDGET_H

#include "../controller/usercontroller.h"
#include "../util/captchabox.h"
#include <QAction>
#include <QDialog>
#include <QLineEdit>
#include <QObject>
#include <QPushButton>
#include <QString>
#include <QWidget>
#include <qtmetamacros.h>
#include <qwindowdefs.h>

/**
 * @class LoginWidget
 * @brief  登录对话框
 */
class LoginWidget : public QDialog
{
    Q_OBJECT

public:
    explicit LoginWidget(UserController* controller, QWidget* parent = nullptr);

    void reset();

protected:
    void showEvent(QShowEvent* event) override;

public slots:
    void onLogin();

private:
    void setUpUI();
    void initConnect();

    UserController* m_controller = nullptr;

    QPushButton* btn_login     = nullptr;
    QPushButton* btn_cancel    = nullptr;
    QLineEdit* edit_user       = nullptr;
    QLineEdit* edit_pwd        = nullptr;
    QLineEdit* edit_vcode      = nullptr;
    CaptchaBox* captcha_box    = nullptr;
    QAction* m_togglePwdAction = nullptr;
};

#endif // LOGINWIDGET_H
