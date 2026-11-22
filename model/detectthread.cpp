#include "detectthread.h"
#include "objectdetector.h"
#include <QDebug>
#include <QObject>
#include <QThread>
#include <memory>
#include <mutex>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/matx.hpp>
#include <qnamespace.h>
#include <qtmetamacros.h>
#include <utility>
#include <vector>

class DetectThread::Worker : public QThread
{
public:
    explicit Worker(DetectThread* owner) : m_owner(owner)
    {
    }

protected:
    void run() override
    {
        m_owner->run();
    }

private:
    DetectThread* m_owner;
};

DetectThread::DetectThread(int channelId, QObject* parent) : QObject(parent), m_channelId(channelId)
{
}

DetectThread::~DetectThread()
{
    stop();
}

bool DetectThread::start(const QString& modelPath, float confidence, QString* error)
{
    if (m_worker != nullptr) {
        return true;
    }

    auto detector = std::make_unique<ObjectDetector>();
    if (!detector->load(modelPath.toStdString(), error)) {
        // 加载失败不启动线程，调用方据此把侦测开关置灰
        return false;
    }
    detector->setConfidenceThreshold(confidence);

    m_detector = std::move(detector);

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stopping    = false;
        // 重置节流基准：stop 后立刻 start 时不应被上一轮的投递时刻挡住
        m_lastPostTime = {};
    }
    m_worker = std::make_unique<Worker>(this);
    m_worker->start();
    return true;
}

void DetectThread::stop()
{
    if (m_worker == nullptr) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stopping = true;
        m_hasFrame = false;
    }
    m_cond.notify_all();

    m_worker->wait();
    m_worker.reset();
    m_detector.reset();

    m_inferCount     = 0;
    m_droppedCount   = 0;
    m_throttledCount = 0;
}

bool DetectThread::isRunning() const
{
    return m_worker != nullptr && m_worker->isRunning();
}

int DetectThread::channelId() const
{
    return m_channelId;
}

void DetectThread::postFrame(const cv::Mat& frame)
{
    if (frame.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_stopping) {
            return;
        }

        // 节流：移动侦测只关心「有人出现」这一事件，5 次/秒已足够。
        // 单帧推理约 40-70ms，按采集帧率投递会让每路吃满一核；
        // 限制投递间隔后单路降到约 0.3 核，四路并发才可行。
        // 判断与更新都在锁内，m_lastPostTime 无需额外同步
        const auto now = std::chrono::steady_clock::now();
        if (now - m_lastPostTime < std::chrono::milliseconds(kMinInferIntervalMs)) {
            ++m_throttledCount;
            return;
        }
        m_lastPostTime = now;

        // 槽里已有未处理的帧时，直接覆盖：这正是「只处理最新帧」的核心，
        // 旧帧的内容对实时侦测没有价值，处理它只会让结果更滞后
        if (m_hasFrame) {
            ++m_droppedCount;
        }
        // clone 而非赋值：采集线程的 frame 是复用的缓冲，
        // 不深拷贝会在推理时读到被下一帧覆盖的数据
        m_frame    = frame.clone();
        m_hasFrame = true;
    }
    m_cond.notify_one();
}

int DetectThread::throttledCount() const
{
    return m_throttledCount.load();
}

int DetectThread::inferCount() const
{
    return m_inferCount.load();
}

int DetectThread::droppedCount() const
{
    return m_droppedCount.load();
}

void DetectThread::run()
{
    while (true) {
        cv::Mat frame;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cond.wait(lock, [this] { return m_stopping || m_hasFrame; });

            if (m_stopping) {
                return;
            }

            // 取走后立刻清槽并释放锁：推理耗时长，持锁会让采集线程卡在 postFrame
            frame = std::move(m_frame);
            m_frame.release();
            m_hasFrame = false;
        }

        if (m_detector == nullptr) {
            return;
        }

        std::vector<Detection> boxes;
        const bool ok = m_detector->detect(frame, &boxes);
        ++m_inferCount;

        if (!ok) {
            // 失败只在第一次报，避免每帧刷屏；真正的错误细节已在 detector 内 qWarning
            if (m_inferCount == 1) {
                emit detectFailed(m_channelId, QStringLiteral("检测推理失败"));
            }
            // 必须显式发空结果：否则上层一直沿用最后一次成功结果，
            // 表现为绿框不消失，且侦测录制永远不会降级回普通录制
            emit detected(m_channelId, {});
            continue;
        }
        emit detected(m_channelId, boxes);
    }
}

