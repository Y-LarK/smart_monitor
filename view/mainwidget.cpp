#include "mainwidget.h"
#include "../util/stylehelper.h"

#include <QAbstractButton>
#include <QBoxLayout>
#include <QButtonGroup>
#include <QDateTime>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QObject>
#include <QPushButton>
#include <QSize>
#include <QStackedLayout>
#include <QTimer>
#include <QWidget>
#include <qlogging.h>
#include <qnamespace.h>
#include <qtmetamacros.h>

MainWidget::MainWidget(QWidget* parent) : QWidget(parent)
{
    this->setUpUI();
    initConnect();
    if (!StyleHelper::initQSS(":/qss/main.qss", this)) {
        qWarning() << "主页面qss打开失败";
    }
}

MainWidget::~MainWidget() = default;

void MainWidget::setUpUI()
{
    this->setWindowTitle("智能监控系统");
    this->setMinimumSize(1200, 800);
    this->resize(QSize(1600, 1000));

    // 主页面垂直布局
    QVBoxLayout* mainLayout = new QVBoxLayout();
    this->setLayout(mainLayout);

    // 顶部导航栏
    m_topLayout       = new QHBoxLayout;
    QLabel* tittleLab = new QLabel("智能监控系统");
    tittleLab->setObjectName("title");
    m_topLayout->addWidget(tittleLab);
    m_topLayout->addStretch();

    // 时间+按钮布局
    QVBoxLayout* topArea = new QVBoxLayout;

    // 第一行时间
    m_timeLab = new QLabel;
    m_timeLab->setObjectName("ctime");
    QHBoxLayout* timeLayout = new QHBoxLayout;
    timeLayout->addStretch();
    timeLayout->addWidget(m_timeLab);
    topArea->addLayout(timeLayout);

    // 第二行导航按钮，先放设置按钮，addPage 把页面按钮插到前面
    m_navLayout  = new QHBoxLayout;
    m_settingBtn = new QPushButton(QIcon(":/image/settings.png"), "系统设置");
    m_navLayout->addWidget(m_settingBtn);
    topArea->addLayout(m_navLayout);
    m_topLayout->addLayout(topArea);

    // 登录区
    QWidget* btnLogin           = new QWidget;
    QVBoxLayout* btnLoginLayout = new QVBoxLayout;
    btnLogin->setLayout(btnLoginLayout);
    m_loginBtn = new QPushButton(QIcon(":/image/login.png"), "登录");
    m_loginBtn->setIconSize(QSize(30, 40));
    m_loginLab = new QLabel;
    btnLoginLayout->addWidget(m_loginBtn);
    btnLoginLayout->addWidget(m_loginLab);
    btnLoginLayout->addStretch();
    m_loginLab->setAlignment(Qt::AlignCenter);
    m_loginLab->setObjectName("login_lab");
    m_topLayout->addWidget(btnLogin);

    mainLayout->addLayout(m_topLayout, 1);

    // 内容区域只有空栈，页面由 addPage 填
    m_bottomLayout = new QStackedLayout;
    m_navGroup     = new QButtonGroup(this);
    mainLayout->addLayout(m_bottomLayout, 8);

    // 底部告警条
    m_diskWarningLab = new QLabel(this);
    m_diskWarningLab->setObjectName("diskWarning");
    m_diskWarningLab->setAlignment(Qt::AlignCenter);
    m_diskWarningLab->hide();
    mainLayout->addWidget(m_diskWarningLab);
}

void MainWidget::updateTime()
{
    QDateTime currentTime = QDateTime::currentDateTime();
    QString timeStr       = currentTime.toString("yyyy-MM-dd HH:mm:ss");
    m_timeLab->setText(timeStr);
}

void MainWidget::initConnect()
{
    connect(m_navGroup, &QButtonGroup::idClicked, m_bottomLayout, [this](int index) {
        if (!m_loggedIn && index != 0) {
            QMessageBox::information(this, "提示", "请先登录");
            // QButtonGroup 已经把新按钮设成 checked，必须手动回滚到当前页
            if (QAbstractButton* current = m_navGroup->button(m_bottomLayout->currentIndex())) {
                current->setChecked(true);
            }
            return;
        }
        m_bottomLayout->setCurrentIndex(index);
    });

    connect(m_settingBtn, &QPushButton::clicked, this, [this] {
        if (!m_loggedIn) {
            QMessageBox::information(this, "提示", "请先登录");
            return;
        }
        emit settingsRequested();
    });

    connect(m_loginBtn, &QPushButton::clicked, this, [this] {
        if (m_loggedIn) {
            emit logoutRequested();
        } else {
            emit loginRequested();
        }
    });

    QTimer* timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, &MainWidget::updateTime);
    timer->start();
    this->updateTime();
}

QPushButton* MainWidget::addPage(const QString& tittle, const QIcon& icon, QWidget* page)
{
    if (page == nullptr) {
        return nullptr;
    }

    // 按钮 id == 页面栈下标
    const int index  = m_bottomLayout->count();
    QPushButton* btn = new QPushButton(icon, tittle);
    btn->setCheckable(true);
    m_navLayout->insertWidget(index, btn);
    m_navGroup->addButton(btn, index);
    m_bottomLayout->addWidget(page);

    // 默认首屏选中
    if (index == 0) {
        btn->setChecked(true);
        m_bottomLayout->setCurrentIndex(0);
    }
    return btn;
}

void MainWidget::showPage(PageIndex index)
{
    const int page = static_cast<int>(index);
    if (page < 0 || page >= m_bottomLayout->count()) {
        // 页面数由 addPage 决定，枚举与装配不一致时静默无反应最难排查
        qWarning() << "showPage 越界，页面下标:" << page << "实际页数:" << m_bottomLayout->count();
        return;
    }

    m_bottomLayout->setCurrentIndex(page);
    // 导航按钮与页面栈靠下标对应，切页时要手动同步选中态
    if (QAbstractButton* btn = m_navGroup->button(page)) {
        btn->setChecked(true);
    }
}

void MainWidget::setSessionState(bool loggedIn, const QString& userName)
{
    m_loggedIn = loggedIn;
    m_loginLab->setText(userName);
    m_loginBtn->setText(loggedIn ? "退出" : "登录");
    m_loginBtn->setIcon(QIcon(loggedIn ? ":/image/logout.png" : ":/image/login.png"));

    if (!loggedIn) {
        m_bottomLayout->setCurrentIndex(MonitorPage);
        if (auto btn = m_navGroup->button(MonitorPage)) {
            btn->setChecked(true);
        }
    }
}

void MainWidget::showDiskWarning(int remainingPercent)
{
    m_diskWarningLab->setText(QStringLiteral("磁盘空间低（剩余 %1%）").arg(remainingPercent));
    m_diskWarningLab->show();
}

void MainWidget::hideDiskWarning()
{
    m_diskWarningLab->hide();
}
