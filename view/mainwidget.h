#ifndef MAINWIDGET_H
#define MAINWIDGET_H

#include <QBoxLayout>
#include <QButtonGroup>
#include <QIcon>
#include <QLabel>
#include <QObject>
#include <QPushButton>
#include <QStackedLayout>
#include <QWidget>
#include <cstdint>
#include <qevent.h>
#include <qtmetamacros.h>

class LoginWidget;
class SettingsController;

class MainWidget : public QWidget
{
    Q_OBJECT

public:
    /// 页面下标，与 addPage 的调用顺序一致
    /// @note 设置页是模态对话框、不在页面栈里，故不列入此枚举
    enum PageIndex : std::uint8_t
    {
        MonitorPage = 0,
        PlaybackPage,
        MotionPage,
        LogPage
    };

    explicit MainWidget(QWidget* parent = nullptr);
    ~MainWidget() override;

    /// 注册页面并生成导航按钮，调用顺序即到行顺序，page 所有权转移
    QPushButton* addPage(const QString& tittle, const QIcon& icon, QWidget* page);

    /**
     * @brief 切到指定页面，并同步导航按钮的选中态
     * @param index 页面下标
     * @note 供日志页「查看关联图片/视频」跨页跳转使用；不做登录门禁，
     *       因为日志页本身只有登录后才能进入
     */
    void showPage(PageIndex index);

    /// 负责在顶栏显示登录状态，不参与认证
    void setSessionState(bool loggedIn, const QString& userName = QString());

signals:
    void loginRequested();
    void settingsRequested();
    void logoutRequested();

public slots:
    // 显示与隐藏底部窗口提示条
    void showDiskWarning(int remainingPercent);
    void hideDiskWarning();

private slots:
    void updateTime();

private:
    void setUpUI();
    void initConnect();

    QHBoxLayout* m_topLayout       = nullptr;
    QHBoxLayout* m_navLayout       = nullptr; ///< 导航按钮行，设置按钮排在最后
    QStackedLayout* m_bottomLayout = nullptr; ///< 页面栈，与按钮id一一对应
    QButtonGroup* m_navGroup       = nullptr;
    QPushButton* m_settingBtn      = nullptr; ///< 设置页面
    QPushButton* m_loginBtn        = nullptr; ///< 登录按钮
    QLabel* m_timeLab              = nullptr; ///< 时间标签
    QLabel* m_loginLab             = nullptr;
    bool m_loggedIn                = false;

    QLabel* m_diskWarningLab = nullptr; ///< 底部告警提示条
};
#endif // MAINWIDGET_H
