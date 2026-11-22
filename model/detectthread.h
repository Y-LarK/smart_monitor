#ifndef DETECTTHREAD_H
#define DETECTTHREAD_H

#include "objectdetector.h"
#include <QObject>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <opencv2/core/mat.hpp>
#include <vector>

/**
 * @class DetectThread
 * @brief 单通道上的推理线程：采集线程投帧，本线程只处理最新的一帧
 * @note
 * 单帧推理在 CPU 上约 85ms，而采集是 60fps（16.7ms/帧）。
 * 若把每帧都排队，队列会无限增长且结果越来越滞后，
 * 故采用「单槽邮箱」：新帧直接覆盖未处理的旧帧，天然限流到推理速度。
 *
 * 线程模型：
 *   采集线程 --postFrame(覆盖式写入)--> [单槽] --> 检测线程取走并推理
 * postFrame 只做拷贝+通知（微秒级），不阻塞采集；
 * 推理在锁外执行，期间采集可继续投帧。
 */
class DetectThread : public QObject
{
    Q_OBJECT
public:
    explicit DetectThread(int channelId, QObject* parent = nullptr);
    ~DetectThread() override;

    DetectThread(const DetectThread&)            = delete;
    DetectThread& operator=(const DetectThread&) = delete;

    /**
     * @brief 在调用进程内加载模型并启动线程
     * @param modelPath
     * @param confidence 置信度阈值
     * @param error
     * @return 成功返回true，失败时线程未启动
     * @note 必须在调用 start() 的线程（主线程）里调，以免模型加载阻塞采集
     */
    bool start(const QString& modelPath, float confidence, QString* error = nullptr);

    /// 停止并回收线程，幂等
    void stop();

    bool isRunning() const;

    int channelId() const;

    /**
     * @brief 投递一帧供检测(只有最新的一帧会被处理)
     * @param frame BGR 原图
     */
    void postFrame(const cv::Mat& frame);

    /// 已实际执行的推理次数，供测试与性能核对
    int inferCount() const;

    /// 因被新帧覆盖而未处理的帧数，供测试核对丢帧策略生效
    int droppedCount() const;

    /// 因节流而未投递的帧数，供测试核对节流生效
    int throttledCount() const;

    /// 两次投递的最小间隔，对应 5 次/秒
    static constexpr int kMinInferIntervalMs = 200;

signals:
    /**
     * @brief 一次推理的结果
     * @param channleId
     * @param boxes 人体框，原图坐标；空表示本帧无人体
     */
    void detected(int channleId, const std::vector<Detection>& boxes);

    /// 推理失败（模型未加载、输出形状异常等），只在状态变化时发一次
    void detectFailed(int channelId, const QString& message);

private:
    void run();

    int m_channelId = 0;

    std::unique_ptr<ObjectDetector> m_detector;

    // 单槽邮箱：m_frame 与 m_hasFrame 受 m_mutex 保护
    mutable std::mutex m_mutex;
    std::condition_variable m_cond;
    cv::Mat m_frame;
    bool m_hasFrame = false;
    bool m_stopping = false;

    /// 上次投递时刻，用于节流；只在 postFrame 持锁时读写
    std::chrono::steady_clock::time_point m_lastPostTime{};

    // 统计量用原子量，测试线程读取时不抢锁
    std::atomic<int> m_inferCount{0};
    std::atomic<int> m_droppedCount{0};
    std::atomic<int> m_throttledCount{0};

    class Worker;
    std::unique_ptr<Worker> m_worker;
};

// 供 main.cpp 里 qRegisterMetaType 使用；队列连接跨线程传 std::vector<Detection>
Q_DECLARE_METATYPE(std::vector<Detection>)

#endif // DETECTTHREAD_H
