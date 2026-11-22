#ifndef DISKALERTCONTROLLER_H
#define DISKALERTCONTROLLER_H

#include <QObject>
#include <QTimer>
#include <qtmetamacros.h>

class SettingsController;
class QTimer;

/**
 * @class DiskAlertController
 * @brief  定时检测视频存储盘剩余空间，不足阈值时告警，恢复后删除
 * @note 只关心状态跳变，进入告警时发 diskLow 并写一条异常日志
 *       恢复到阈值及以上时发 diskRecovered
 *       每次检测时从 SettingsController 重新读取
 */
class DiskAlertController : public QObject
{
    Q_OBJECT
public:
    // 剩余空间低于该百分比告警
    static constexpr int kLowThresholdPercent = 100;

    // 检测周期，60s
    static constexpr int kCheckIntervalMs = 60 * 1000;

    explicit DiskAlertController(const SettingsController& settings, QObject* parent = nullptr);
    ~DiskAlertController() override;

    /**
     * @brief  启动定时检测，第一次检测立即执行
     */
    void start();

private slots:
    /**
     * @brief  立即检测一次
     */
    void checkNow();

signals:
    /**
     * @brief  剩余空间不足
     * @param remaingPercent 向下取整的百分比
     */
    void diskLow(int remaingPercent);
    /**
     * @brief  空间恢复到阈值及以上
     */
    void diskRecovered();

private:
    /**
     * @brief  查询 path 所在分区的剩余空间百分比
     * @param path
     * @param remainingPercent
     * @return 取到时返回true 并 remaining 带出百分比
     */
    static bool queryRemainingPercent(const QString& path, int* remainingPercent);

    const SettingsController& m_settings;
    QTimer* m_timer = nullptr;
    bool m_alerting = false; ///< 当前是否处于告警状态
};

#endif // DISKALERTCONTROLLER_H
