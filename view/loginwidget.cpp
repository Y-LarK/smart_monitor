#include "loginwidget.h"
#include "../util/stylehelper.h"

#include <QAction>
#include <QBoxLayout>
#include <QBrush>
#include <QDialog>
#include <QFile>
#include <QFont>
#include <QFormLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QObject>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>
#include <qlogging.h>
#include <qnamespace.h>
#include <qobjectdefs.h>
#include <qtmetamacros.h>

LoginWidget::LoginWidget(UserController* controller, QWidget* parent)
    : QDialog{parent}, m_controller{controller}
{
    setUpUI();
    initConnect();
    if (!StyleHelper::initQSS(":/qss/login_reg.qss", this)) {
        qWarning() << "登录界面QSS加载失败";
    }
}

void LoginWidget::setUpUI()
{
    this->setWindowTitle("登录");
    this->setFixedSize(800, 600);

    QVBoxLayout* main_layout = new QVBoxLayout;
    this->setLayout(main_layout);

    QLabel* lab_title = new QLabel("智能监控系统登录窗口");
    lab_title->setFont(QFont("宋体", 20, QFont::Bold));
    this->setFont(QFont("宋体", 12, QFont::Bold));

    // 设置对齐方式为水平垂直居中
    lab_title->setAlignment(Qt::AlignCenter);

    // 表单
    QFormLayout* form_layout = new QFormLayout;
    this->edit_user          = new QLineEdit;
    this->edit_pwd           = new QLineEdit;
    this->edit_pwd->setEchoMode(QLineEdit::Password);
    m_togglePwdAction =
        edit_pwd->addAction(QIcon(":/image/eye_off.png"), QLineEdit::TrailingPosition);
    m_togglePwdAction->setCheckable(true);
    m_togglePwdAction->setToolTip("显示密码");
    form_layout->addRow("用户名", edit_user);
    form_layout->addRow("密码", edit_pwd);
    form_layout->setSpacing(30);

    // 验证码布局容器
    QHBoxLayout* vcode_layout = new QHBoxLayout;
    QLabel* lab_vcode         = new QLabel("验证码");
    this->edit_vcode          = new QLineEdit;
    this->edit_vcode->setMaxLength(5);

    this->captcha_box = new CaptchaBox;
    this->captcha_box->generateCaptcha(4);
    vcode_layout->addWidget(lab_vcode);
    vcode_layout->addWidget(this->edit_vcode);
    vcode_layout->addWidget(this->captcha_box);
    form_layout->addRow(vcode_layout);

    // 按钮容器
    QHBoxLayout* btn_layout = new QHBoxLayout;
    this->btn_login         = new QPushButton("登录");
    QPushButton* btn_reg    = new QPushButton("注册");
    this->btn_cancel        = new QPushButton("取消");
    btn_layout->addWidget(btn_login);
    btn_layout->addWidget(btn_reg);
    btn_layout->addWidget(btn_cancel);

    form_layout->addRow(btn_layout);

    QHBoxLayout* h_layout = new QHBoxLayout;
    h_layout->addStretch();
    h_layout->addLayout(form_layout);
    h_layout->addStretch();

    main_layout->addStretch(2);
    main_layout->addWidget(lab_title);
    main_layout->addStretch(1);
    main_layout->addLayout(h_layout);
    main_layout->addStretch(2);
}

void LoginWidget::initConnect()
{
    connect(btn_login, &QPushButton::clicked, this, &LoginWidget::onLogin);
    connect(btn_cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_togglePwdAction, &QAction::toggled, this, [this](bool visible) {
        edit_pwd->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        m_togglePwdAction->setToolTip(visible ? "隐藏密码" : "显示密码");
        m_togglePwdAction->setIcon(QIcon(visible ? ":/image/eye.png" : ":/image/eye_off.png"));
    });
}

void LoginWidget::onLogin()
{
    // 空值
    if (edit_user->text().trimmed().isEmpty() || edit_pwd->text().isEmpty() ||
        edit_vcode->text().trimmed().isEmpty()) {
        QMessageBox::warning(this, "登录", "用户名、密码和验证码不能为空");
        return;
    }

    // 格式
    const auto check = m_controller->validateInput(edit_user->text(), edit_pwd->text());
    if (!check.ok) {
        QMessageBox::warning(this, "登录", check.message);
        return;
    }

    // 验证码校验不区分大小写；错误后刷新验证码并清空输入
    if (!captcha_box->checkCaptcha(edit_vcode->text().trimmed())) {
        QMessageBox::warning(this, "登录", "验证码错误");
        captcha_box->generateCaptcha(4);
        edit_vcode->clear();
        return;
    }

    // 查库
    const auto outcome = m_controller->login(edit_user->text(), edit_pwd->text());
    if (outcome.result != UserController::Result::OK) {
        QMessageBox::warning(this, "登录", outcome.message);
        if (outcome.result != UserController::Result::InvalidInput) {
            captcha_box->generateCaptcha(4);
            edit_vcode->clear();
        }
        return;
    }
    accept();
}

void LoginWidget::reset()
{
    edit_user->clear();
    edit_pwd->clear();
    edit_vcode->clear();
    captcha_box->generateCaptcha();
    edit_pwd->setEchoMode(QLineEdit::Password);
    m_togglePwdAction->setChecked(false);
    m_togglePwdAction->setToolTip("显示密码");
    edit_user->setFocus();
}

void LoginWidget::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    reset();
}
