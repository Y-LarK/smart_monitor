#include "recordingcontroller.h"
#include "../model/abnormaleventrepository.h"
#include "../model/applogger.h"
#include "../model/videorepository.h"
#include "monitorcontroller.h"
#include <QFile>
#include <QObject>
#include <qlogging.h>
#include <qtypes.h>

RecordingController::RecordingController(MonitorController* monitor, QObject* parent)
    : QObject(parent), m_monitor(monitor)
{
    if (monitor == nullptr) {
        return;
    }
    connect(m_monitor, &MonitorController::segmentCompleted, this,
            &RecordingController::onSegmentCompleted);
    connect(m_monitor, &MonitorController::abnormalEventCaptured, this,
            &RecordingController::onAbnormalEventCaptured);
}

void RecordingController::setEnabled(bool enabled)
{
    if (m_monitor == nullptr) {
        return;
    }

    if (enabled) {
        // 登录开始新会话：上一次会话可能留下没等到录像段的条目（例如侦测段 0 秒被丢弃），
        // 不清掉会在本会话把新录像回填到旧事件上。
        // 不能在登出时清：setRecordingEnabled(false) 只置标志，采集线程稍后才
        // 异步投递最后一次收尾段，登出即清会被重新填回来。
        m_openEventByChannel.clear();
        m_pendingDetectionVideo.clear();
    }

    m_monitor->setRecordingEnabled(enabled);
}

void RecordingController::onSegmentCompleted(const SegmentRecord& record)
{
    if (!record.error.isEmpty()) {
        // 失败只影响本通道，不中断其他通道录制；异常日志表随磁盘告警模块一起做
        qWarning() << "通道" << record.channelId << "录制失败:" << record.error;
        return;
    }

    // 刚开段就停止会产生 0 秒空文件，不写库并删掉，避免回看列表出现空条目
    if (record.durationSec <= 0) {
        qWarning() << "通道" << record.channelId << "丢弃 0 秒段:" << record.filePath;
        if (!record.filePath.isEmpty()) {
            QFile::remove(record.filePath);
        }
        return;
    }

    QString error;
    if (!VideoRepository::insertSegment(record, &error)) {
        qWarning() << "通道" << record.channelId << "录像入库失败:" << error;
        return;
    }

    // 侦测段是异常事件的录像部分：段入库成功后才回填，
    // 录像为空/失败被丢弃时不能链接，否则会指向不存在的文件
    if (record.kind != RecKind::Detection) {
        return;
    }

    if (!m_openEventByChannel.contains(record.channelId)) {
        // 事件还没入库（截图未攒满）：先暂存路径，等事件到达时补链。
        // 触发后 2 秒内侦测被关闭/切换通道时会走到这里
        m_pendingDetectionVideo.insert(record.channelId, record.filePath);
        return;
    }

    const qint64 eventId = m_openEventByChannel.value(record.channelId);
    if (!AbnormalEventRepository::setVideoPath(eventId, record.filePath, &error)) {
        qWarning() << "通道" << record.channelId << "异常事件回填录像路径失败:" << error;
    } else {
        logVideoLinked(eventId, record.filePath);
    }
    m_openEventByChannel.remove(record.channelId);
}

void RecordingController::logVideoLinked(qint64 eventId, const QString& videoPath)
{
    AppLogger::instance().logMessage(
        logcore::Level::Info, QStringLiteral("abnormal"),
        QStringLiteral("事件ID=%1 关联录像：%2").arg(eventId).arg(videoPath));
}

void RecordingController::onAbnormalEventCaptured(const AbnormalEventRecord& record)
{
    QString error;
    const qint64 eventId = AbnormalEventRepository::insertEvent(record, &error);
    if (eventId <= 0) {
        // 图片文件已落盘，不删除；只告警。
        // 该通道若已暂存了录像路径，它的归属事件已经失败，一并丢掉，
        // 避免下一个事件错误地关联到这段录像
        m_pendingDetectionVideo.remove(record.channelId);
        qWarning() << "通道" << record.channelId << "异常事件入库失败:" << error;
        return;
    }

    m_openEventByChannel.insert(record.channelId, eventId);

    // 数据库侧已由 insertEvent 落库；文件侧再留一条便于脱离数据库排查，
    // 此时录像段通常还没收尾，视频路径留空，等 setVideoPath 补链后再记一条
    AppLogger::instance().logEvent(eventId, record.channelId, QStringLiteral("motion"),
                                   static_cast<int>(record.images.size()), QString(),
                                   record.triggerTime);

    // 事件截图要攒约 2 秒才入库；这期间若侦测已关闭或切换通道，
    // 录像段会先到并暂存在这里，此刻补链，否则 video_path 永远填不上
    if (!m_pendingDetectionVideo.contains(record.channelId)) {
        return;
    }

    const QString videoPath = m_pendingDetectionVideo.take(record.channelId);
    if (!AbnormalEventRepository::setVideoPath(eventId, videoPath, &error)) {
        qWarning() << "通道" << record.channelId << "异常事件回填录像路径失败:" << error;
    } else {
        logVideoLinked(eventId, videoPath);
    }
    m_openEventByChannel.remove(record.channelId);
}
