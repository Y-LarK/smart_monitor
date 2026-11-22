#ifndef RECORDINGCONTROLLER_H
#define RECORDINGCONTROLLER_H

#include "../model/abnormaleventrecord.h"
#include "../model/recordingtypes.h"

#include <QHash>
#include <QObject>
#include <qtmetamacros.h>
#include <qtypes.h>

class MonitorController;

/**
 * @class RecordingController
 * @brief  录制：登录后开启，退出登录停止、段完成后入库
 */
class RecordingController : public QObject
{
    Q_OBJECT
public:
    explicit RecordingController(MonitorController* monitor, QObject* parent = nullptr);

    // 登录成功传true
    void setEnabled(bool enabled);

private slots:
    void onSegmentCompleted(const SegmentRecord& record);
    void onAbnormalEventCaptured(const AbnormalEventRecord& record);

private:
    /// 录像路径回填成功后补一条文件日志：事件入库时还不知道路径，只能分两次记
    static void logVideoLinked(qint64 eventId, const QString& videoPath);

    MonitorController* m_monitor = nullptr;

    /// 通道 → 已入库但尚未回填录像路径的事件ID。
    /// 单通道侦测由 MonitorController 保证，同一通道不会同时存在两个未链接事件。
    QHash<int, qint64> m_openEventByChannel;

    /// 通道 → 先于事件到达的侦测录像路径。
    /// 事件截图要攒满 3 张（约 2 秒）才入库；若这期间侦测被关闭或切换通道，
    /// 侦测段会先收尾到达，不暂存的话这段关联会永久丢失。
    QHash<int, QString> m_pendingDetectionVideo;
};

#endif // RECORDINGCONTROLLER_H
