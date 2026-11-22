#ifndef MONITORCONTROLLER_H
#define MONITORCONTROLLER_H

#include "../model/abnormaleventrecord.h"
#include "../model/recordingtypes.h"
#include <QHash>
#include <QImage>
#include <QList>
#include <QObject>
#include <QSet>

class CameraSource;
class SettingsController;

/**
 * @class MonitorController
 * @brief  实时预览的采集编排
 * @note 采集在 startAll() 后持续进行
 *          setVisibleChannel() 只控制哪一路做 toImage 不停止采集线程
 */
class MonitorController : public QObject
{
    Q_OBJECT
public:
    struct ChannelInfo
    {
        int channelId = 0;
        QString channelName;
        bool running = false;
    };

    explicit MonitorController(const SettingsController& settings, QObject* parent = nullptr);
    ~MonitorController() override;

    void startAll();
    void stopAll();

    /// >0 只转换该通道，<=0 四通道全部转换
    void setVisibleChannel(int channelId);

    /**
     * @brief  设置保存后调用，按新配置增量重建采集
     */
    void reload();

    /**
     * @brief  登录成功传true，退出传false
     * @param enabled
     */
    void setRecordingEnabled(bool enabled);

    QList<ChannelInfo> channels() const;
    /**
     * @brief 登录态门禁：未登录时不允许开启侦测
     * @param permitted true=已登录可开侦测；false=未登录
     * @note 由 main.cpp 在登录/登出时拨动，Controller 不依赖 UserController。
     *       关闭到 false 时会把正在跑的侦测一并停掉（登出即收回权限）。
     */
    void setDetectionPremitted(bool permitted);

    bool isDetectionPermitted() const;

    /**
     * @brief 设置检测模型路径，由 main.cpp 在启动时按 applicationDirPath 拼好
     * @param path 为空或文件不存在表示模型不可用，侦测开关应置灰
     */
    void setModelPath(const QString& path);

    /// 模型是否可用（路径已设置且文件存在）
    bool isDetectorAvailable() const;

    /**
     * @brief 开启/关闭指定通道的移动侦测
     * @param channelId
     * @param enabled
     * @return 开启失败（模型不可用）返回 false
     */
    bool setDetectionEnabled(int channelId, bool enabled);

    /**
     * @brief 一次开关全部运行中的通道，用于四通道布局的总开关
     * @return 全部成功返回 true；部分通道失败时仍开启其余通道，返回 false
     */
    bool setAllDetectionEnabled(bool enabled);

    /// 关闭所有正在侦测的通道
    void stopAllDetection();

    /// 当前正在侦测的通道
    QList<int> detectingChannels() const;

    /// 指定通道是否正在侦测
    bool isDetecting(int channelId) const;

signals:
    void frameReady(int channelId, const QImage& image);
    void channelStateChanged(int channleId, bool running, const QString& message);
    void channelsChanged();
    void recordingStateChanged(int channelId, RecState state, const QString& message);
    void segmentCompleted(SegmentRecord record);
    /// 侦测事件截图采集完成，转发给 RecordingController 入库
    void abnormalEventCaptured(AbnormalEventRecord record);
    /// 侦测开关状态变化，失败时 message 非空
    void detectionStateChanged(int channelId, bool enabled, const QString& message);
    /// 登录态门禁变化，供界面刷新侦测开关可用性
    void detectionPermittedChanged(bool permitted);

private:
    void applyRecording(CameraSource* source);

    const SettingsController& m_settings;
    QHash<int, CameraSource*> m_sources;

    int m_visibleChannel = 0; ///< 当前布局：0=四通道，>0单通道

    bool m_recordingEnabled = false;
    RecordingConfig m_recordingConfig;

    QString m_modelPath;               ///< 检测模型路径，空表示不可用
    QSet<int> m_detectingChannels;     ///< 当前开启侦测的通道集合
    bool m_stoppingDetection = false;  ///< stopAllDetection 重入护栏

    bool m_detectionPermitted = false; ///< 登录态门禁，默认未登录不可开侦测
};

#endif // MONITORCONTROLLER_H
