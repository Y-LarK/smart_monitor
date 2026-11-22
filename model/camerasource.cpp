#include "camerasource.h"
#include "abnormaleventrecord.h"
#include "detectthread.h"
#include "objectdetector.h"
#include "recordingtypes.h"
#include "recordingwriter.h"
#include <QColor>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QList>
#include <QMargins>
#include <QObject>
#ifdef Q_OS_WIN
#include <QCameraDevice>
#include <QMediaDevices>
#endif
#include <QThread>
#include <QtMinMax>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <opencv2/core/hal/interface.h>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/matx.hpp>
#include <opencv2/core/types.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>
#include <optional>
#include <qlogging.h>
#include <qtmetamacros.h>
#include <utility>
#include <vector>

namespace {
// 兜底用
constexpr int kStopTimeoutMs   = 2000;
constexpr int kTerminateWaitMs = 1000;
constexpr double kDefaultFps   = 25.0;
constexpr int kTargetWidth     = 1280;
constexpr int kTargetHeight    = 720;
constexpr int kTargetFps       = 30;

// 人体检测置信度。512 输入下远处目标的分数比 640 低（标准测试图 0.436 → 0.375），
// 沿用 0.45 会漏掉远景的人；0.40 是在「远景不漏」与「背景屏幕人像/反光误检」之间的折中。
// 低于 0.35 误检明显增多，高于 0.5 远处的人容易漏检
constexpr float kDetectionConfidence = 0.40f;

// 人离开后保持侦测录制多久再切回普通录制。
// 太短会让一次路过产生大量两三秒的碎片段；10 秒能覆盖「转身/走到画面边缘再回来」
constexpr int kDetectionHoldSec = 10;

// 一次异常事件保存几张截图
constexpr int kAbnormalShotCount = 3;

// 相邻两张截图的间隔。连拍同一帧没有区分度，1 秒能看出人的动作变化
constexpr int kAbnormalShotIntervalMs = 1000;
} // namespace

CameraSource::CameraSource(int channelId, QObject* parent) : QObject(parent), m_channelId(channelId)
{
}

CameraSource::~CameraSource()
{
    stop();
}

int CameraSource::channelId() const
{
    return m_channelId;
}

CameraSource::State CameraSource::state() const
{
    return m_state;
}

void CameraSource::start(const QString& deviceId, const QString& placeholderPath)
{
    if (m_thread != nullptr) {
        return;
    }

    m_deviceId        = deviceId;
    m_placeholderPath = placeholderPath;
    m_stop.store(false);

#ifdef Q_OS_WIN
    // Windows 上 OpenCV 只带 DirectShow 后端，且只能按枚举下标打开设备；
    // Qt 的 deviceId 是 Media Foundation 符号链接，这里按同一份枚举换算。
    // 该换算必须在 UI 线程完成（videoInputs() 属于 GUI 主线程 API）。
    m_deviceIndex = -1;
    if (!m_deviceId.isEmpty()) {
        const QList<QCameraDevice> devices = QMediaDevices::videoInputs();
        for (int i = 0; i < devices.size(); ++i) {
            if (QString::fromUtf8(devices.at(i).id()) == m_deviceId) {
                m_deviceIndex = i;
                break;
            }
        }
    }
#endif

    // QThread::create 返回已构造好的对象，必须直接接管所有权。
    // 写成 make_unique<QThread>(ptr) 会把该对象当成 parent 再 new 一个空线程，
    // 空线程进 exec() 事件循环，captureLoop 永远不会执行
    m_thread.reset(QThread::create([this] { captureLoop(); }));
    m_thread->start();
}

void CameraSource::captureLoop()
{
    cv::VideoCapture capture;
    const bool isVirtual = m_deviceId.isEmpty();

    // 打开
    if (isVirtual) {
        if (m_placeholderPath.isEmpty() || !QFileInfo::exists(m_placeholderPath)) {
            qWarning() << "通道" << m_channelId << "占位视频不存在:" << m_placeholderPath;
            setState(State::Failed, QStringLiteral("摄像头打开失败"));
            return;
        }

        if (!capture.open(m_placeholderPath.toStdString(), cv::CAP_FFMPEG)) {
            qWarning() << "通道" << m_channelId << "占位视频打开失败";
            setState(State::Failed, QStringLiteral("摄像头打开失败"));
            return;
        }
    } else {
        bool opened = false;
#ifdef Q_OS_WIN
        // DirectShow 按枚举下标打开；-1 表示配置里的设备已不存在
        if (m_deviceIndex >= 0) {
            opened = capture.open(m_deviceIndex, cv::CAP_DSHOW);
        }
#else
        opened = capture.open(m_deviceId.toStdString(), cv::CAP_V4L2);
#endif
        if (!opened) {
            qWarning() << "通道" << m_channelId << "设备打开失败:" << m_deviceId;
            setState(State::Failed, QStringLiteral("摄像头打开失败"));
            return;
        }
        // V4L2 的 set() 会把请求取整到最近档位，也可能拒绝却返回 true，
        // 必须先切 MJPG 再设分辨率：YUYV 下该摄像头最高只有 640x480
        capture.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
        capture.set(cv::CAP_PROP_FRAME_WIDTH, kTargetWidth);
        capture.set(cv::CAP_PROP_FRAME_HEIGHT, kTargetHeight);
        capture.set(cv::CAP_PROP_FPS, kTargetFps);

        // set 的返回值不可信，回读才是真正生效的
        const int actualW = static_cast<int>(capture.get(cv::CAP_PROP_FRAME_WIDTH));
        const int actualH = static_cast<int>(capture.get(cv::CAP_PROP_FRAME_HEIGHT));
        if (actualW != kTargetWidth || actualH != kTargetHeight) {
            qWarning() << "通道" << m_channelId << "分辨率回退到" << actualW << "x" << actualH;
        }
    }

    setState(State::Running);

    // 真实摄像头：read() 本身按硬件时钟阻塞，不需要额外限速；
    // 实测帧率只能靠「读一段时间数帧数」，且不能回绕（实时流不支持 seek）。
    // 虚拟通道：FFMPEG 读文件不节流，必须靠 msleep 限速，
    // 帧率取自文件声明值（恒定帧率，声明即真实）。
    int sleepMs = 0;
    if (isVirtual) {
        const double fps = capture.get(cv::CAP_PROP_FPS);
        m_fps            = fps > 1.0 ? fps : kDefaultFps;
        sleepMs          = static_cast<int>(1000.0 / m_fps);
    } else {
        const double reportedFps = capture.get(cv::CAP_PROP_FPS);
        const double measuredFps = measureCameraFps(capture);
        if (measuredFps < 1.0) {
            m_fps = reportedFps > 1.0 ? reportedFps : kDefaultFps;
            qWarning() << "通道" << m_channelId << "帧率测量失败，沿用上报值" << m_fps;
        } else {
            m_fps = measuredFps;
            if (reportedFps > 1.0 && std::abs(measuredFps - reportedFps) > reportedFps * 0.1) {
                qWarning() << "通道" << m_channelId << "上报" << reportedFps << "fps 但实测"
                           << m_fps << "fps，按实测值录制";
            }
        }
    }

    while (!m_stop.load()) {
        // 每轮读一帧：局部 Mat 保证本轮用的就是本轮的帧，
        // 读失败时不会把上一轮的残留画面喂给录制或预览
        cv::Mat frame;
        if (!capture.read(frame) || frame.empty()) {
            if (isVirtual) {
                // 文件读完是正常现象，回到第 0 帧继续循环播放
                if (!capture.set(cv::CAP_PROP_POS_FRAMES, 0)) {
                    break;
                }
                continue;
            }
            qWarning() << "通道" << m_channelId << "读帧失败";
            setState(State::Failed, QStringLiteral("摄像头打开失败"));
            break;
        }

        // 检测线程指针先取快照再使用：shared_ptr 保证即使主线程随后 reset，
        // 本次 postFrame 也不会踩到已释放对象
        if (m_detectionEnabled.load(std::memory_order_acquire)) {
            std::shared_ptr<DetectThread> detectThread;
            {
                std::lock_guard<std::mutex> lock(m_detectThreadMutex);
                detectThread = m_detectThread;
            }
            if (detectThread) {
                detectThread->postFrame(frame);
            }
        }

        // 录制与渲染开关无关：单通道下隐藏的通道同样要落盘
        updateRecording(frame);

        // 隐藏通道只读不转：这是"toImage 停、采集不停"的落点
        if (m_renderEnabled.load()) {
            // 画框必须在转 QImage 之前：QImage 构造后就是独立缓冲，
            // 之后再画不会反映到已发出的图像上
            drawDetections(frame);
            emit frameReady(m_channelId, matToQImage(frame));
        }

        // 只有虚拟通道需要节流；摄像头由 read() 自身节流
        if (isVirtual && sleepMs > 0) {
            QThread::msleep(static_cast<unsigned long>(sleepMs));
        }
    }
    capture.release();

    // 主动停止时事件循环可能随 exec() 一起结束，暂存后由 stop() 同步投递；
    // 异常退出（读帧失败）时事件循环仍在，直接发队列信号，否则这段永远没人投递
    finishRecording(m_stop.load());
}

void CameraSource::stop()
{
    requestStop();
    waitStopped();

    // 采集线程已 join，此时不会再有人 postFrame；仍要显式回收检测线程，
    // 否则对象析构时 DetectThread 会在主线程里阻塞等自己的推理跑完
    std::shared_ptr<DetectThread> detectThread;
    {
        std::lock_guard<std::mutex> lock(m_detectThreadMutex);
        detectThread = std::move(m_detectThread);
        m_detectThread.reset();
    }
    if (detectThread) {
        // stop 会 join 推理线程，可能等一个推理周期，必须放在锁外
        detectThread->stop();
    }
    m_detectionEnabled.store(false);

    std::lock_guard<std::mutex> lock(m_detectionMutex);
    m_latestDetections.clear();
}

void CameraSource::setRenderEbabled(bool enabled)
{
    m_renderEnabled.store(enabled);
}

void CameraSource::setState(State state, const QString& message)
{
    if (m_state == state) {
        return;
    }
    m_state.store(state);

    // 跨线程投递，接收者在主线程
    emit stateChanged(m_channelId, state, message);
}

QImage CameraSource::matToQImage(const cv::Mat& frame)
{
    if (frame.empty()) {
        return {};
    }

    switch (frame.type()) {
    case CV_8UC1: {
        return QImage(frame.data, frame.cols, frame.rows, static_cast<int>(frame.step),
                      QImage::Format_Grayscale8)
            .copy();
    }
    case CV_8UC3: {
        return QImage(frame.data, frame.cols, frame.rows, static_cast<int>(frame.step),
                      QImage::Format_BGR888)
            .copy();
    }
    default:
        return {};
    }
}

QString CameraSource::deviceId() const
{
    return m_deviceId;
}

void CameraSource::updateRecording(const cv::Mat& frame)
{
    // 必须读录制开关而不是渲染开关：单通道布局下隐藏通道也要继续录制
    const bool wanted = m_recordingEnabled.load();
    if (wanted && !m_writer) {
        m_writer = std::make_unique<RecordingWriter>(
            m_channelId, m_recordingConfig.dir, m_recordingConfig.segmentSec,
            m_recordingConfig.intervalSec, m_fps, m_recordingKind);
    }

    if (!wanted && m_writer) {
        finishRecording(false);
        return;
    }

    if (!m_writer) {
        return;
    }

    // 模式切换在喂帧之前：让这一帧落进正确的那一段，而不是切换前的旧段
    bool enteredDetection = false;
    if (const std::optional<SegmentRecord> switched = switchRecordingIfNeeded(&enteredDetection);
        switched.has_value()) {
        emit segmentCompleted(*switched);
    }

    // 侦测触发的这一帧就是事件起点，就地保存第 1 张；后续帧按间隔补拍。
    if (enteredDetection) {
        beginAbnormalEvent(frame);
    } else if (m_eventShotCount > 0) {
        advanceAbnormalEvent(frame);
    }

    const RecState before                       = m_writer->state();
    const std::optional<SegmentRecord> finished = m_writer->onFrame(frame);
    if (finished.has_value()) {
        emit segmentCompleted(*finished);
    }

    const RecState after = m_writer->state();
    if (after == before) {
        return;
    }
    const QString message = (after == RecState::Failed) ? m_writer->lastError() : QString();
    emit recordingStateChanged(m_channelId, after, message);
}

void CameraSource::finishRecording(bool stopping)
{
    if (!m_writer) {
        return;
    }

    const std::optional<SegmentRecord> finished = m_writer->finalize();
    m_writer.reset();

    // 录制停止时事件可能还没攒满 3 张：把已落盘的交给上层，
    // 否则这几张图会成为没有数据库记录、界面永远看不到的孤儿文件。
    // 一张都没存成时只复位状态，不发空事件（insertEvent 也会拒绝）
    std::optional<AbnormalEventRecord> partialEvent;
    if (m_eventShotCount > 0) {
        if (!m_eventImages.isEmpty()) {
            AbnormalEventRecord record;
            record.channelId   = m_channelId;
            record.triggerTime = m_eventTriggerTime;
            record.images      = m_eventImages;
            partialEvent       = record;
        }
        resetAbnormalEvent();
    }

    if (stopping) {
        // exec() 返回后事件循环已停止，队列信号不会执行，交给 stop() 同步投递
        m_pendingSegment = finished;
        m_pendingEvent   = partialEvent;
        return;
    }

    // 先投事件再投段：段处理时要靠事件ID回填 video_path
    if (partialEvent.has_value()) {
        emit abnormalEventCaptured(*partialEvent);
    }

    if (finished.has_value()) {
        emit segmentCompleted(*finished);
    }
    emit recordingStateChanged(m_channelId, RecState::Off, QString());
}

void CameraSource::startRecording(const RecordingConfig& config)
{
    // 先写配置再置标志：采集线程 load(true) 之后读到的配置一定是最新的
    m_recordingConfig = config;
    m_recordingKind   = RecKind::Normal; ///< 每次开录都从普通起步
    m_lastPersonSeen  = {};              ///< 请调上一次会话的检出时刻
    m_recordingEnabled.store(true);
}

void CameraSource::stopRecording()
{
    m_recordingEnabled.store(false);
    m_lastPersonSeen = {}; ///< 下次开录重新判定，避免带旧状态
}

void CameraSource::requestStop()
{
    m_stop.store(true, std::memory_order_relaxed);
}

void CameraSource::waitStopped()
{
    if (m_thread == nullptr) {
        return;
    }

    m_stop.store(true);
    // QThread::create 的线程不进事件循环，真正靠 m_stop 退出
    m_thread->quit();
    if (!m_thread->wait(kStopTimeoutMs)) {
        qWarning() << "通道" << m_channelId << "采集线程未在" << kStopTimeoutMs
                   << "ms 内退出，强制终止";
        m_thread->terminate();
        if (!m_thread->wait(kTerminateWaitMs)) {
            // terminate 不保证线程已返回，此时 delete QThread 会让仍在运行的线程
            // 失去宿主对象；宁可泄漏也不删
            qWarning() << "通道" << m_channelId << "线程强制终止后仍未退出，放弃回收";
            QThread* orphaned = m_thread.release();
            Q_UNUSED(orphaned)
            setState(State::Idle);
            return;
        }
    }

    m_thread.reset();

    // 先补投事件再投录像段：段处理时要靠事件ID回填 video_path
    if (m_pendingEvent.has_value()) {
        emit abnormalEventCaptured(*m_pendingEvent);
        m_pendingEvent.reset();
    }

    // 主线程投递：即事件循环已停，同线程直连的槽也会同步执行，最后一段不会丢
    if (m_pendingSegment.has_value()) {
        emit segmentCompleted(*m_pendingSegment);
        m_pendingSegment.reset();
    }
    if (m_recordingEnabled.exchange(false)) {
        emit recordingStateChanged(m_channelId, RecState::Off, QString());
    }
    setState(State::Idle);
}

double CameraSource::measureCameraFps(cv::VideoCapture& capture)
{
    constexpr int kProbeFrames = 30;

    // 探针帧全部丢弃：它们只为测速服务，不参与预览与录像
    cv::Mat frame;
    if (!capture.read(frame) || frame.empty()) {
        return 0.0;
    }

    const auto begin = std::chrono::steady_clock::now();
    int n            = 0;
    while (n < kProbeFrames && capture.read(frame) && !frame.empty()) {
        ++n;
    }

    const double sec =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    // 首帧与后续 kProbeFrames 帧之间只有 n 个间隔，除以 n 才是单帧周期
    return (n > 0 && sec > 0.0) ? n / sec : 0.0;
}

bool CameraSource::setDetectionEnabled(bool enabled)
{
    if (!enabled) {
        m_detectionEnabled.store(false);

        // 先摘指针再停线程：摘指针在锁内完成，采集线程要么拿到旧快照（对象仍存活），
        // 要么拿到空指针；stop 会 join 推理线程，必须放在锁外
        std::shared_ptr<DetectThread> detectThread;
        {
            std::lock_guard<std::mutex> lock(m_detectThreadMutex);
            detectThread = std::move(m_detectThread);
            m_detectThread.reset();
        }
        if (detectThread) {
            detectThread->stop();
        }

        {
            std::lock_guard<std::mutex> lock(m_detectionMutex);
            m_latestDetections.clear();
        }
        emit detectionStateChanged(m_channelId, false, QString());
        return true;
    }

    {
        std::lock_guard<std::mutex> lock(m_detectThreadMutex);
        if (m_detectThread != nullptr) {
            return true;
        }
    }

    if (m_modelPath.isEmpty()) {
        emit detectionStateChanged(m_channelId, false,
                                   QStringLiteral("检测模型加载失败，移动侦测不可用"));
        return false;
    }

    // 不设 QObject parent：生命周期由 shared_ptr 管理，避免父对象析构时重复 delete
    auto thread = std::make_shared<DetectThread>(m_channelId);
    QString error;
    if (!thread->start(m_modelPath, kDetectionConfidence, &error)) {
        qWarning() << "通道" << m_channelId << "检测模型加载失败:" << error;
        emit detectionStateChanged(m_channelId, false,
                                   QStringLiteral("检测模型加载失败，移动侦测不可用"));
        return false;
    }

    // 结果从检测线程来，用队列连接投回本对象所在线程（主线程），
    // 收到后加锁写缓存，采集线程下一帧绘制时读到的就是最新结果
    // 两个 lambda 的 channelId 都不使用：本对象只服务一个通道，
    // 用成员 m_channelId 即可，这样也避免与信号参数重名混淆
    connect(thread.get(), &DetectThread::detected, this,
            [this](int /*channelId*/, const std::vector<Detection>& boxes) {
                std::lock_guard<std::mutex> lock(m_detectionMutex);
                m_latestDetections = boxes;
            });
    connect(thread.get(), &DetectThread::detectFailed, this,
            [this](int /*channelId*/, const QString& message) {
                qWarning() << "通道" << m_channelId << "检测失败:" << message;
            });

    {
        std::lock_guard<std::mutex> lock(m_detectThreadMutex);
        m_detectThread = std::move(thread);
    }
    m_detectionEnabled.store(true);
    emit detectionStateChanged(m_channelId, true, QString());
    return true;
}

bool CameraSource::isDetectionEnabled() const
{
    return m_detectionEnabled.load();
}

void CameraSource::setModelPath(const QString& modelPath)
{
    m_modelPath = modelPath;
}

void CameraSource::drawDetections(cv::Mat& frame)
{
    if (!m_detectionEnabled.load() || frame.empty()) {
        return;
    }

    std::vector<Detection> boxes;
    {
        std::lock_guard<std::mutex> lock(m_detectionMutex);
        boxes = m_latestDetections;
    }

    for (const Detection& detection : boxes) {
        cv::rectangle(frame, detection.box, cv::Scalar(0, 255, 0), 2);
    }
}


std::optional<SegmentRecord> CameraSource::switchRecordingIfNeeded(bool* enteredDetection)
{
    if (enteredDetection != nullptr) {
        *enteredDetection = false;
    }

    // 只有侦测开着时才可能切换；关掉侦测立刻回到普通录制
    const bool detectionOn = m_detectionEnabled.load();

    // 读一次检测结果，只为判断有没有人；加锁范围与 drawDetections 一致。
    // 注意这是最近一次推理的结果，比当前帧晚约一个推理周期（~85ms），
    // 用来做录制模式切换足够，不必等同一帧。
    bool hasPerson = false;
    if (detectionOn) {
        std::lock_guard<std::mutex> lock(m_detectionMutex);
        hasPerson = !m_latestDetections.empty();
    }
    if (hasPerson) {
        m_lastPersonSeen = std::chrono::steady_clock::now();
    }

    const bool currentlyDetection = inDetectionRecording();

    bool wantDetection = false;
    if (detectionOn) {
        // 普通态：见人即升级，保证事件开头不丢帧；
        // 侦测态：人离开超过保持时间才降级，避免一次路过裂成多段
        wantDetection = hasPerson ||
                        (currentlyDetection && std::chrono::steady_clock::now() - m_lastPersonSeen <
                                                   std::chrono::seconds(kDetectionHoldSec));
    }

    if (wantDetection == currentlyDetection) {
        return std::nullopt;
    }

    // 切换点：收尾当前段，换掉 writer。
    // 新 writer 的活态是 Off，下一帧就开新段、不遵守 intervalSec——
    // 这是有意的：事件触发与结束都必须立即生效，等间隔会丢事件首尾。
    std::optional<SegmentRecord> finished;
    if (m_writer) {
        finished = m_writer->finalize();
        m_writer.reset();
    }

    m_recordingKind = wantDetection ? RecKind::Detection : RecKind::Normal;
    m_writer        = std::make_unique<RecordingWriter>(
        m_channelId, m_recordingConfig.dir, m_recordingConfig.segmentSec,
        m_recordingConfig.intervalSec, m_fps, m_recordingKind);

    if (enteredDetection != nullptr) {
        *enteredDetection = wantDetection;
    }

    return finished;
}

bool CameraSource::inDetectionRecording() const
{
    return m_writer != nullptr && m_recordingKind == RecKind::Detection;
}

void CameraSource::beginAbnormalEvent(const cv::Mat& frame)
{
    m_eventTriggerTime = QDateTime::currentDateTime();
    m_eventImages.clear();
    m_eventShotCount  = 0;
    m_eventWaitFrames = 0;

    if (m_recordingConfig.abnormalPictureDir.isEmpty()) {
        // 未配置存储根目录时不落图，也不留下半截状态
        qWarning() << "通道" << m_channelId << "异常截图目录未配置，跳过事件截图";
        return;
    }

    // 运行中目录被删也不能让事件静默丢失：这里兜底重建一次。
    // ensureLayout() 只在启动与保存设置时建目录，管不到运行中被清盘的情况
    const QDir shotDir(m_recordingConfig.abnormalPictureDir);
    if (!shotDir.exists() && !shotDir.mkpath(QStringLiteral("."))) {
        qWarning() << "通道" << m_channelId << "异常截图目录不可用，跳过事件截图";
        return;
    }

    // 第 1 张失败也照常推进序号：后面两张仍有机会成功，事件按实际落盘张数入库
    saveAbnormalShot(frame, 1);
    m_eventShotCount = 1;

    // 按实测帧率换算间隔，虚拟通道与真实摄像头的实际间隔一致
    m_eventWaitFrames =
        qMax(1, static_cast<int>(std::lround(m_fps * kAbnormalShotIntervalMs / 1000.0)));
}

void CameraSource::advanceAbnormalEvent(const cv::Mat& frame)
{
    if (--m_eventWaitFrames > 0) {
        return;
    }

    // 无论成败都推进序号：失败意味着这张没有文件，事件按实际落盘张数入库，
    // 不在这里无限重试，否则人一直不走会让等待永远不结束
    const int index = m_eventShotCount + 1;
    saveAbnormalShot(frame, index);
    ++m_eventShotCount;

    if (m_eventShotCount < kAbnormalShotCount) {
        m_eventWaitFrames =
            qMax(1, static_cast<int>(std::lround(m_fps * kAbnormalShotIntervalMs / 1000.0)));
        return;
    }

    // 攒满：把结果整体交给主线程入库，本线程不再碰这些成员
    AbnormalEventRecord record;
    record.channelId   = m_channelId;
    record.triggerTime = m_eventTriggerTime;
    record.images      = m_eventImages;
    resetAbnormalEvent();

    if (!record.images.isEmpty()) {
        emit abnormalEventCaptured(record);
    }
}

bool CameraSource::saveAbnormalShot(const cv::Mat& frame, int index)
{
    if (frame.empty()) {
        return false;
    }

    const QString name = abnormalImageName(m_channelId, m_eventTriggerTime, index);
    const QString path = QDir(m_recordingConfig.abnormalPictureDir).filePath(name);

    // 用 JPEG 质量 90：异常截图用于事后查看，没必要保存无损大图占用磁盘。
    // 文件名里的时刻固定取触发时刻（三张共用一个 HHMMSS），磁盘上若已有同名文件
    // 会被覆盖：保持期 10 秒保证同通道同秒不可能触发两次，故不额外加序号后缀
    const QImage image = matToQImage(frame);
    if (!image.save(path, "JPG", 90)) {
        qWarning() << "通道" << m_channelId << "异常截图保存失败:" << path;
        return false;
    }

    AbnormalImageItem item;
    item.imageName = name;
    item.imagePath = path;
    // create_time 取真实拍摄时刻而不是触发时刻：三张图相隔约 1 秒，
    // 后续「按拍摄时间倒序」与「跳转到拍摄时间点」都依赖这个精度
    item.createTime = QDateTime::currentDateTime();
    m_eventImages.append(item);
    return true;
}

void CameraSource::resetAbnormalEvent()
{
    m_eventShotCount  = 0;
    m_eventWaitFrames = 0;
    m_eventImages.clear();
    m_eventTriggerTime = QDateTime();
}
