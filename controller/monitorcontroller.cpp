#include "monitorcontroller.h"
#include "../model/camerasource.h"
#include "../model/storagepaths.h"
#include "settingscontroller.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
#include <QList>
#include <QLocale>
#include <QObject>
#include <algorithm>
#include <qobjectdefs.h>
#include <qtmetamacros.h>

namespace {
constexpr int kSegmentSeconds = 60;
}

MonitorController::MonitorController(const SettingsController& settings, QObject* parent)
    : QObject(parent), m_settings(settings)
{
}

MonitorController::~MonitorController()
{
    stopAll();
}

void MonitorController::startAll()
{
    m_visibleChannel = 0;
    reload();
}

void MonitorController::stopAll()
{
    // 第一阶段：广播停止，四个采集线程同时看到标志，
    // 不会出现「通道1先 join 完、通道4 才被通知」的串行延迟
    for (CameraSource* source : m_sources) {
        source->requestStop();
    }

    // 第二阶段：逐个回收，此时各线程已在退出路上，等待时间接近
    for (CameraSource* source : m_sources) {
        source->waitStopped();
    }
}

void MonitorController::setVisibleChannel(int channelId)
{
    m_visibleChannel = channelId;
    for (auto it = m_sources.cbegin(); it != m_sources.cend(); ++it) {
        it.value()->setRenderEbabled(channelId <= 0 || it.key() == channelId);
    }
}

void MonitorController::reload()
{
    const SettingsDraft& draft = m_settings.draft();
    const QString palceholder  = QCoreApplication::applicationDirPath() + "/placeholder.mp4";

    // 录像写入 <base>/videos，与图片目录分离
    const QString videoDir = StoragePaths::videoDir(draft.filePath);

    // 录制目录 / 间隔变化时，旧 writer 的配置无法热更新，只能整体重建；
    // 否则改完设置要重新登录才生效
    const bool recordConfigChanged =
        m_recordingEnabled &&
        (m_recordingConfig.dir != videoDir || m_recordingConfig.intervalSec != draft.timeInterval);

    if (recordConfigChanged) {
        m_recordingConfig.dir         = videoDir;
        m_recordingConfig.intervalSec = draft.timeInterval;
        for (CameraSource* source : m_sources) {
            source->stop(); ///< join 并同步投递收尾段
            source->deleteLater();
        }
        m_sources.clear();
    }

    // 期望绑定：QHash 只用来做 O(1) 查找，不承担顺序
    QHash<int, QString> wanted;
    for (const CameraInfo& camera : draft.cameras) {
        wanted.insert(camera.getChannelId(), camera.getDeviceId());
    }

    // 收集要停的通道，排序后再处理
    QList<int> toRemove;
    for (auto it = m_sources.cbegin(); it != m_sources.cend(); ++it) {
        const bool removed = !wanted.contains(it.key());
        const bool changed = !removed && it.value()->deviceId() != wanted.value(it.key());
        if (removed || changed) {
            toRemove.append(it.key());
        }
    }

    for (int channelId : toRemove) {
        // 通道重建后新的 CameraSource 侦测是关闭态，集合里不能留旧记录，
        // 否则重新开启时会被「已在该集合中」提前返回，线程永远起不来
        m_detectingChannels.remove(channelId);
        CameraSource* source = m_sources.take(channelId);
        if (source == nullptr) {
            continue;
        }
        source->stop();
        source->deleteLater();
    }

    // 按 draft.cameras 的顺序启动新增/变更的通道
    for (const CameraInfo& camera : draft.cameras) {
        const int channelId = camera.getChannelId();
        if (m_sources.contains(channelId)) {
            continue;
        }
        auto* source = new CameraSource(channelId, this);
        connect(source, &CameraSource::frameReady, this, &MonitorController::frameReady);
        connect(source, &CameraSource::stateChanged, this,
                [this](int id, CameraSource::State state, const QString& message) {
                    emit channelStateChanged(id, state == CameraSource::State::Running, message);
                });
        connect(source, &CameraSource::recordingStateChanged, this,
                &MonitorController::recordingStateChanged);
        connect(source, &CameraSource::segmentCompleted, this,
                &MonitorController::segmentCompleted);
        connect(source, &CameraSource::abnormalEventCaptured, this,
                &MonitorController::abnormalEventCaptured);
        connect(source, &CameraSource::detectionStateChanged, this,
                &MonitorController::detectionStateChanged);
        // 模型路径必须在 start() 前给到，否则通道起来后首次开侦测会因路径为空而失败
        source->setModelPath(m_modelPath);
        m_sources.insert(channelId, source);
        source->start(camera.getDeviceId(), palceholder);
        // 新建的通道沿用当前录制开源，reload不会中断录制
        applyRecording(source);
    }

    setVisibleChannel(m_visibleChannel);
    emit channelsChanged();
}

QList<MonitorController::ChannelInfo> MonitorController::channels() const
{
    QList<ChannelInfo> res;
    const SettingsDraft& draft = m_settings.draft();
    res.reserve(draft.cameras.size());

    for (const CameraInfo& camera : draft.cameras) {
        ChannelInfo info;
        info.channelId   = camera.getChannelId();
        info.channelName = camera.getChannelName();

        CameraSource* source = m_sources.value(info.channelId, nullptr);
        info.running         = source != nullptr && source->state() == CameraSource::State::Running;
        res.append(info);
    }
    return res;
}

void MonitorController::setRecordingEnabled(bool enabled)
{
    m_recordingEnabled = enabled;
    if (enabled) {
        const SettingsDraft& draft           = m_settings.draft();
        m_recordingConfig.dir                = StoragePaths::videoDir(draft.filePath);
        m_recordingConfig.abnormalPictureDir = StoragePaths::abnormalPictureDir(draft.filePath);
        m_recordingConfig.segmentSec         = kSegmentSeconds;
        m_recordingConfig.intervalSec        = draft.timeInterval;
    }

    for (CameraSource* source : m_sources) {
        applyRecording(source);
    }
}

void MonitorController::applyRecording(CameraSource* source)
{
    if (source == nullptr) {
        return;
    }

    if (m_recordingEnabled) {
        source->startRecording(m_recordingConfig);
    } else {
        source->stopRecording();
    }
}

void MonitorController::setModelPath(const QString& path)
{
    m_modelPath = path;
    for (CameraSource* source : m_sources) {
        source->setModelPath(path);
    }
}

bool MonitorController::isDetectorAvailable() const
{
    // 文件存在性每次现判而不是启动时缓存：用户可能运行中删掉模型，
    // 那时开侦测应给明确失败提示，而不是静默不出框
    return !m_modelPath.isEmpty() && QFileInfo::exists(m_modelPath);
}

bool MonitorController::setDetectionEnabled(int channelId, bool enabled)
{
    if (!enabled) {
        // 必须先从集合移除再停线程：source->setDetectionEnabled(false) 会同步 emit
        // detectionStateChanged，界面收到后可能再次触发关闭；集合若仍未更新，
        // contains 恒为 true，会形成 refreshMotionCheckBox → stopAllDetection 的无界递归。
        // 同时屏蔽 source 的重复 emit，由本函数统一发一次信号
        const bool wasActive = m_detectingChannels.remove(channelId) > 0;
        if (wasActive) {
            if (CameraSource* source = m_sources.value(channelId, nullptr)) {
                // 不能用 QSignalBlocker 屏蔽 source：采集线程的 recordingStateChanged
                // 是异步信号，若恰好落在屏蔽窗口内会被丢弃（实测退出登录后通道 1
                // 一直显示"录制中"）。递归已由「先 remove + 重入护栏」阻断，
                // 这里重复收到一次 detectionStateChanged 只会让界面多刷新一次
                source->setDetectionEnabled(false);
            }
        }
        emit detectionStateChanged(channelId, false, QString());
        return true;
    }

    if (!m_detectionPermitted) {
        emit detectionStateChanged(channelId, false, QStringLiteral("请先登录后再开启移动侦测"));
        return false;
    }

    if (!isDetectorAvailable()) {
        emit detectionStateChanged(channelId, false,
                                   QStringLiteral("检测模型加载失败，移动侦测不可用"));
        return false;
    }

    CameraSource* source = m_sources.value(channelId, nullptr);
    if (source == nullptr) {
        emit detectionStateChanged(channelId, false, QStringLiteral("该通道未在运行"));
        return false;
    }

    if (m_detectingChannels.contains(channelId)) {
        return true;
    }

    // 多路可同时侦测：每个 CameraSource 持有独立的 DetectThread，
    // 推理已节流到 5 次/秒，四路合计占用才可控
    if (!source->setDetectionEnabled(true)) {
        return false;
    }

    m_detectingChannels.insert(channelId);
    return true;
}

bool MonitorController::setAllDetectionEnabled(bool enabled)
{
    if (!enabled) {
        stopAllDetection();
        return true;
    }

    if (!m_detectionPermitted) {
        emit detectionStateChanged(0, false, QStringLiteral("请先登录后再开启移动侦测"));
        return false;
    }

    if (!isDetectorAvailable()) {
        emit detectionStateChanged(0, false,
                                   QStringLiteral("检测模型加载失败，移动侦测不可用"));
        return false;
    }

    // 模型加载在主线程同步进行，四路依次加载会有一次可感知的停顿，
    // 单路为百毫秒级，四路合计仍在可接受范围
    bool allOk = true;
    for (auto it = m_sources.constBegin(); it != m_sources.constEnd(); ++it) {
        if (m_detectingChannels.contains(it.key())) {
            continue;
        }
        if (!it.value()->setDetectionEnabled(true)) {
            allOk = false;
            continue;
        }
        m_detectingChannels.insert(it.key());
    }
    return allOk;
}

void MonitorController::stopAllDetection()
{
    // 重入护栏：关闭过程中若界面回调再次触发关闭，直接返回。
    // 即使将来有人在刷新路径里加了副作用，也不会把主线程栈递归打穿
    if (m_stoppingDetection) {
        return;
    }
    m_stoppingDetection = true;

    // 先取快照再逐个关闭：关闭过程会修改集合，不能边遍历边删
    const QList<int> channels = detectingChannels();
    for (int channelId : channels) {
        setDetectionEnabled(channelId, false);
    }

    m_stoppingDetection = false;
}

QList<int> MonitorController::detectingChannels() const
{
    QList<int> channels = m_detectingChannels.values();
    std::sort(channels.begin(), channels.end());
    return channels;
}

bool MonitorController::isDetecting(int channelId) const
{
    return m_detectingChannels.contains(channelId);
}

void MonitorController::setDetectionPremitted(bool permitted)
{
    if (m_detectionPermitted == permitted) {
        return;
    }

    m_detectionPermitted = permitted;

    if (!permitted && !m_detectingChannels.isEmpty()) {
        stopAllDetection();
    }
    emit detectionPermittedChanged(permitted);
}

bool MonitorController::isDetectionPermitted() const
{
    return m_detectionPermitted;
}
