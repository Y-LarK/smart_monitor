#ifndef CAMERASOURCE_H
#define CAMERASOURCE_H

#include "abnormaleventrecord.h"
#include "detectthread.h"
#include "objectdetector.h"
#include "recordingtypes.h"
#include "recordingwriter.h"
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QObject>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <opencv2/core/mat.hpp>
#include <opencv2/videoio.hpp>
#include <opencv2/opencv.hpp>
#include <optional>
#include <qtmetamacros.h>
#include <vector>

/**
 * @class CameraSource
 * @brief  单通道的采集源
 * 每路一个 QThread 线程内阻塞 read() 循环
 * 采集从start() 只需到 stop()
 * @note
 */
class CameraSource : public QObject
{
    Q_OBJECT
public:
    enum class State : std::uint8_t
    {
        Idle,
        Running,
        Failed
    };
    Q_ENUM(State)

    explicit CameraSource(int channelId, QObject* parent = nullptr);
    ~CameraSource() override;

    int channelId() const;
    State state() const;
    QString deviceId() const;

    /**
     * @brief  启动采集
     * @param deviceId 平台设备 ID（Linux 为 /dev/videoN，Windows 为 Qt 枚举 ID）；
     *                 为空表示该通道无真实设备
     * @param placeholderPath deviceId 为空时循环播放该占位视频
     */
    void start(const QString& deviceId, const QString& placeholderPath);

    /**
     * @brief  停止取帧-> 释放设备
     */
    void stop();

    /**
     * @brief  隐藏通道设false，采集不停止，只省转换
     * @param enabled
     */
    void setRenderEbabled(bool enabled);

    /**
     * @brief  开启录制
     * @param config 由主线程填写，必须先写完配置再标志
     */
    void startRecording(const RecordingConfig& config);

    /**
     * @brief 停止录制，采集线程在下一帧收尾当前段
     */
    void stopRecording();

    /**
     * @brief 开/关 本通道的移动侦测
     * @param enabled
     * @return 开启时模型加载失败返回 false（开关不应置为打开）
     * @note 只在主线程调用；开启后在采集线程每帧投递到检测线程，
     *       关闭时立即停线程并清掉已缓存的框，画面上绿框随之消失
     */
    bool setDetectionEnabled(bool enabled);

    bool isDetectionEnabled() const;

    /**
     * @brief 设置检测模型路径，必须在 setDetectionEnabled(true) 之前调用
     * @param modelPath 为空表示模型不可用，开启侦测会直接失败
     */
    void setModelPath(const QString& modelPath);

    /**
     * @brief 只置停止标志位，让采集线程从 msleep 返回
     */
    void requestStop();

    /**
     * @brief quit + wait + 回收线程 + 同步投递收尾段
     */
    void waitStopped();

signals:
    void frameReady(int channelId, const QImage& image);
    void stateChanged(int channelId, CameraSource::State state, const QString& message);
    void recordingStateChanged(int channelId, RecState state, const QString& message);
    void segmentCompleted(SegmentRecord record);
    /// 侦测事件触发后采集的异常截图（通常 3 张），由主线程入库
    void abnormalEventCaptured(AbnormalEventRecord record);
    /// 检测开关状态变化（含模型加载失败），供界面同步开关可用性
    void detectionStateChanged(int channelId, bool enabled, const QString& message);

private:
    void captureLoop(); /// 在子线程中执行
    void setState(State state, const QString& message = QString());
    static QImage matToQImage(const cv::Mat& frame);

    void updateRecording(const cv::Mat& frame);

    /// 当前是否处于侦测录制态
    bool inDetectionRecording() const;
    /**
     * @brief 若符合切换条件则收尾旧段并重建writer
     * @param enteredDetection 出参，本次是否发生了「普通 → 侦测」的切换
     * @return 需发给上层的收尾段
     */
    std::optional<SegmentRecord> switchRecordingIfNeeded(bool* enteredDetection);

    /// stopping 为 true 表示 stop() 正在 join，收尾段暂存后由 stop() 同步投递
    void finishRecording(bool stopping);

    /// 把最近一次检测结果画成绿框（在 matToQImage 之前调用）
    void drawDetections(cv::Mat& frame);

    /// 侦测触发瞬间开始采集异常截图，本帧负责第 1 张
    void beginAbnormalEvent(const cv::Mat& frame);
    /// 触发后续帧的计数与补拍，攒满 3 张后发信号
    void advanceAbnormalEvent(const cv::Mat& frame);
    /// 落盘第 index 张，失败返回 false
    bool saveAbnormalShot(const cv::Mat& frame, int index);
    /// 清空事件采集状态
    void resetAbnormalEvent();

    /**
     * @brief 实测摄像头速率
     * @param capture
     * @return 返回 0 表示测量失败
     * @note 探针读到的帧全部丢弃。为首帧单独保留一条路径，会让采集循环多一个
     *       「frame 可能已被预置」的隐含状态，而收益只有约一帧（16-33ms）的启动延迟
     */
    static double measureCameraFps(cv::VideoCapture& capture);

    int m_channelId = 0;
    QString m_deviceId;
    /// Windows 的 DirectShow 只能按枚举下标打开设备，start() 时由 deviceId 换算
    int m_deviceIndex = -1;
    QString m_placeholderPath;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_renderEnabled{true};
    std::atomic<State> m_state = State::Idle;
    std::unique_ptr<QThread> m_thread;

    // 录制：配置与开关主线程写，其余成员只在采集线程内访问
    RecordingConfig m_recordingConfig;
    std::atomic<bool> m_recordingEnabled{false};
    std::unique_ptr<RecordingWriter> m_writer;
    std::optional<SegmentRecord> m_pendingSegment;     ///< 线程退出时的收尾段，join后主线程读取
    std::optional<AbnormalEventRecord> m_pendingEvent; ///< 线程退出时未攒满的事件
    RecKind m_recordingKind = RecKind::Normal;         ///< 当前录制模式，仅采集线程读写
    double m_fps            = 25.0;

    // 移动侦测：开关与模型路径主线程写，其余在采集线程/检测线程间流转
    std::atomic<bool> m_detectionEnabled{false};
    QString m_modelPath; ///< start() 前由外面的编排层填好

    /// 检测线程用 shared_ptr：采集线程先取一份快照再投帧，
    /// 即使主线程同时 reset，对象也会存活到本次 postFrame 返回，
    /// 从而消除 unique_ptr 时代「读指针与 reset 无同步」的悬垂窗口
    std::shared_ptr<DetectThread> m_detectThread;
    std::mutex m_detectThreadMutex; ///< 保护 m_detectThread 的读写

    /// 最近一次检测结果。检测线程写、采集线程读，须加锁：
    /// 直接共用会读到被改写一半的 vector
    mutable std::mutex m_detectionMutex;
    std::vector<Detection> m_latestDetections;

    // 侦测录制模式：仅采集线程内访问，无需原子量
    std::chrono::steady_clock::time_point m_lastPersonSeen{}; ///< 最后一次检出人体的时刻

    // 异常截图：仅采集线程内访问
    int m_eventShotCount  = 0;              ///< 已尝试张数，0表示当前没有进行中的事件
    int m_eventWaitFrames = 0;              ///< 距下一张还要多少帧
    QDateTime m_eventTriggerTime;           ///< 事件触发时刻，三张图共用
    QList<AbnormalImageItem> m_eventImages; ///< 已成功落盘的截图
};

#endif // CAMERASOURCE_H
