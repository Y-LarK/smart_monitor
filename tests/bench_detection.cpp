/**
 * @file bench_detection.cpp
 * @brief 离线并发基准：用文件视频复现「四路采集 + 四路推理 + 四路录制」负载
 *
 * 目的：把 GUI、真实摄像头、渲染排除在外，只保留推理与 H.264 录制这两个变量，
 * 判断四路并发时推理劣化到底由谁引起。
 *
 * 用法：
 *   ./sm_bench --video /path/placeholder.mp4 --model /path/yolov8n.onnx \
 *              --channels 4 --seconds 12 --fps 25 --out /tmp/sm_bench
 *
 * 三组对照会依次运行：仅推理、仅录制、推理+录制。
 * 采集线程按 fps 节流，推理线程使用与生产代码相同的单槽邮箱与 200ms 投递节流。
 */
#include "../model/objectdetector.h"
#include "../model/recordingwriter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QString>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/core/mat.hpp>
#include <opencv2/videoio.hpp>

namespace {

using Clock = std::chrono::steady_clock;

// 与 DetectThread::kMinInferIntervalMs 保持一致，复现生产节流
constexpr int kMinInferIntervalMs = 200;

// 前若干次推理包含模型预热与缓存冷启动，不纳入统计
constexpr int kWarmupInfer = 5;

struct Options
{
    QString videoPath;
    QString modelPath;
    QString outputDir = QStringLiteral("/tmp/sm_bench");
    int channels      = 4;
    int seconds       = 12;
    double fps        = 25.0;
    float confidence  = 0.45f;
    int cvThreads     = 8; ///< 与 main.cpp 的生产设置保持一致，可覆盖用于扫描
};

/// 单通道采集/推理统计。采集线程与推理线程各写各的字段
struct ChannelStat
{
    std::atomic<int> captured{0};
    std::atomic<int> infer{0};
    std::atomic<long long> totalUs{0};
    std::atomic<long long> maxUs{0};
};

/**
 * @class LatestFrameMailbox
 * @brief 单槽邮箱，新帧覆盖旧帧，与 DetectThread 的投递语义一致
 */
class LatestFrameMailbox
{
public:
    void post(const cv::Mat& frame)
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_stopping) {
                return;
            }
            m_frame    = frame.clone();
            m_hasFrame = true;
        }
        m_cond.notify_one();
    }

    /// 取走一帧；停止后返回 false
    bool take(cv::Mat* frame)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_cond.wait(lock, [this] { return m_stopping || m_hasFrame; });
        if (m_stopping) {
            return false;
        }
        *frame = std::move(m_frame);
        m_frame.release();
        m_hasFrame = false;
        return true;
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stopping = true;
        }
        m_cond.notify_all();
    }

private:
    std::mutex m_mutex;
    std::condition_variable m_cond;
    cv::Mat m_frame;
    bool m_hasFrame = false;
    bool m_stopping = false;
};

struct ChannelContext
{
    std::unique_ptr<ObjectDetector> detector;
    std::unique_ptr<LatestFrameMailbox> mailbox;
    std::unique_ptr<RecordingWriter> writer;
    ChannelStat stat;
};

double cpuAverageMHz()
{
    std::ifstream file("/proc/cpuinfo");
    if (!file.is_open()) {
        return 0.0;
    }

    double sum = 0.0;
    int count  = 0;
    std::string line;
    while (std::getline(file, line)) {
        if (line.rfind("cpu MHz", 0) != 0) {
            continue;
        }
        const auto colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        sum += std::strtod(line.c_str() + colon + 1, nullptr);
        ++count;
    }
    return count > 0 ? sum / count : 0.0;
}

void captureLoop(const QString& videoPath, double fps, bool record, ChannelContext* ctx,
                 std::atomic<bool>* stop)
{
    cv::VideoCapture capture(videoPath.toStdString(), cv::CAP_FFMPEG);
    if (!capture.isOpened()) {
        std::fprintf(stderr, "[bench] 打开视频失败: %s\n", videoPath.toUtf8().constData());
        return;
    }

    const auto interval = std::chrono::microseconds(static_cast<long long>(1e6 / fps));
    auto next           = Clock::now();
    auto lastPost       = Clock::now() - std::chrono::milliseconds(kMinInferIntervalMs);

    while (!stop->load()) {
        cv::Mat frame;
        if (!capture.read(frame) || frame.empty()) {
            // 文件读完回到开头，循环播放
            capture.set(cv::CAP_PROP_POS_FRAMES, 0);
            continue;
        }

        ctx->stat.captured.fetch_add(1, std::memory_order_relaxed);

        // 与生产代码相同的节流：距上次投递不足间隔则丢弃
        const auto now = Clock::now();
        if (ctx->mailbox != nullptr &&
            now - lastPost >= std::chrono::milliseconds(kMinInferIntervalMs)) {
            ctx->mailbox->post(frame);
            lastPost = now;
        }

        if (record && ctx->writer != nullptr) {
            static_cast<void>(ctx->writer->onFrame(frame));
        }

        next += interval;
        std::this_thread::sleep_until(next);
    }
}

void detectLoop(ChannelContext* ctx)
{
    cv::Mat frame;
    while (ctx->mailbox->take(&frame)) {
        // 计时只覆盖 detect 本身。ObjectDetector 内部已串行化 forward（生产行为），
        // 这里与生产走同一条路径，无需额外加锁
        const auto begin = Clock::now();
        std::vector<Detection> result;
        static_cast<void>(ctx->detector->detect(frame, &result));
        const long long us =
            std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - begin).count();

        const int index = ctx->stat.infer.fetch_add(1, std::memory_order_relaxed) + 1;
        if (index <= kWarmupInfer) {
            continue;
        }

        ctx->stat.totalUs.fetch_add(us, std::memory_order_relaxed);
        long long previousMax = ctx->stat.maxUs.load(std::memory_order_relaxed);
        while (us > previousMax &&
               !ctx->stat.maxUs.compare_exchange_weak(previousMax, us, std::memory_order_relaxed)) {
        }
    }
}

struct GroupResult
{
    double inferRate = 0.0; ///< 每路每秒推理次数（已排除预热）
    double avgMs     = 0.0;
    double maxMs     = 0.0;
    double capFps    = 0.0;
    double cpuMHz    = 0.0;
};

GroupResult runGroup(const Options& opt, bool detect, bool record, const QString& groupName)
{
    std::printf("\n[bench] === %s (detect=%d record=%d, %d 路 x %d 秒) ===\n", groupName.toUtf8().constData(),
                detect ? 1 : 0, record ? 1 : 0, opt.channels, opt.seconds);

    std::vector<std::unique_ptr<ChannelContext>> contexts;
    std::vector<std::thread> threads;
    std::atomic<bool> stop{false};

    const QString groupDir = QDir(opt.outputDir).filePath(groupName);

    for (int channelId = 1; channelId <= opt.channels; ++channelId) {
        auto ctx = std::make_unique<ChannelContext>();

        if (detect) {
            ctx->detector = std::make_unique<ObjectDetector>();
            QString error;
            if (!ctx->detector->load(opt.modelPath.toStdString(), &error)) {
                std::fprintf(stderr, "[bench] 通道%d 模型加载失败: %s\n", channelId,
                             error.toUtf8().constData());
                return {};
            }
            ctx->detector->setConfidenceThreshold(opt.confidence);
            ctx->mailbox = std::make_unique<LatestFrameMailbox>();
        }

        if (record) {
            // 每通道一个独立目录，避免文件名冲突；段长与间隔取生产默认值
            const QString dir = QDir(groupDir).filePath(QStringLiteral("ch%1").arg(channelId));
            QDir().mkpath(dir);
            ctx->writer = std::make_unique<RecordingWriter>(channelId, dir, 60, 0, opt.fps,
                                                            RecKind::Normal);
        }

        contexts.push_back(std::move(ctx));
    }

    for (size_t i = 0; i < contexts.size(); ++i) {
        ChannelContext* ctx = contexts[i].get();
        if (detect) {
            threads.emplace_back(detectLoop, ctx);
        }
        threads.emplace_back(captureLoop, opt.videoPath, opt.fps, record, ctx, &stop);
    }

    double cpuSum = 0.0;
    int cpuCount  = 0;
    const auto begin = Clock::now();
    for (int second = 1; second <= opt.seconds; ++second) {
        std::this_thread::sleep_for(std::chrono::seconds(1));

        const double mhz = cpuAverageMHz();
        if (mhz > 0.0) {
            cpuSum += mhz;
            ++cpuCount;
        }

        // 每秒打印一次各通道的累计推理数，便于观察实时变化
        std::printf("[bench] t=%2ds cpu=%4.0fMHz |", second, mhz);
        for (size_t i = 0; i < contexts.size(); ++i) {
            std::printf(" ch%zu=%d", i + 1,
                        contexts[i]->stat.infer.load(std::memory_order_relaxed));
        }
        std::printf("\n");
        std::fflush(stdout);
    }
    const double elapsedSec =
        std::chrono::duration<double>(Clock::now() - begin).count();

    stop.store(true);
    for (auto& ctx : contexts) {
        if (ctx->mailbox) {
            ctx->mailbox->stop();
        }
    }
    for (auto& thread : threads) {
        thread.join();
    }
    for (auto& ctx : contexts) {
        if (ctx->writer) {
            static_cast<void>(ctx->writer->finalize());
        }
    }

    GroupResult result;
    result.cpuMHz = cpuCount > 0 ? cpuSum / cpuCount : 0.0;

    if (detect) {
        const int channels = static_cast<int>(contexts.size());
        long long totalInfer = 0;
        long long totalUs    = 0;
        long long maxUs      = 0;
        long long totalCaptured = 0;
        for (auto& ctx : contexts) {
            const int warm    = std::min(kWarmupInfer, ctx->stat.infer.load());
            const int counted = ctx->stat.infer.load() - warm;
            totalInfer += counted > 0 ? counted : 0;
            totalUs += ctx->stat.totalUs.load();
            maxUs = std::max(maxUs, ctx->stat.maxUs.load());
            totalCaptured += ctx->stat.captured.load();
        }
        const int counted = static_cast<int>(totalInfer);
        result.inferRate  = elapsedSec > 0.0
                               ? totalInfer / static_cast<double>(channels) / elapsedSec
                               : 0.0;
        result.avgMs      = counted > 0 ? totalUs / 1000.0 / counted : 0.0;
        result.maxMs      = maxUs / 1000.0;
        result.capFps     = elapsedSec > 0.0
                                ? totalCaptured / elapsedSec / static_cast<double>(channels)
                                : 0.0;
    } else {
        long long totalCaptured = 0;
        for (auto& ctx : contexts) {
            totalCaptured += ctx->stat.captured.load();
        }
        result.capFps = totalCaptured / elapsedSec / static_cast<double>(contexts.size());
    }

    std::printf("[bench] >>> %s: 每路推理 %.2f/s | 平均 %.1fms 峰值 %.1fms | 采集 %.1f fps | CPU 均 %.0f MHz\n",
                groupName.toUtf8().constData(), result.inferRate, result.avgMs, result.maxMs,
                result.capFps, result.cpuMHz);
    std::fflush(stdout);
    return result;
}

void printUsage(const char* program)
{
    std::printf("用法: %s --video <路径> --model <路径> [--channels N] [--seconds N] [--fps N] [--out 目录] [--cv-threads N]\n",
                program);
}

} // namespace

int main(int argc, char* argv[])
{
    // Qt 对象（QDir/QString/RecordingWriter）需要一个应用实例；基准不进入事件循环
    [[maybe_unused]] QCoreApplication app(argc, argv);

    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto next       = [&](const char* name) -> QString {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "参数 %s 缺少值\n", name);
                std::exit(1);
            }
            return QString::fromLocal8Bit(argv[++i]);
        };

        if (arg == "--video") {
            opt.videoPath = next("--video");
        } else if (arg == "--model") {
            opt.modelPath = next("--model");
        } else if (arg == "--channels") {
            opt.channels = next("--channels").toInt();
        } else if (arg == "--seconds") {
            opt.seconds = next("--seconds").toInt();
        } else if (arg == "--fps") {
            opt.fps = next("--fps").toDouble();
        } else if (arg == "--out") {
            opt.outputDir = next("--out");
        } else if (arg == "--cv-threads") {
            opt.cvThreads = next("--cv-threads").toInt();
        } else if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else {
            std::fprintf(stderr, "未知参数: %s\n", arg.c_str());
            printUsage(argv[0]);
            return 1;
        }
    }

    if (opt.videoPath.isEmpty() || opt.modelPath.isEmpty()) {
        printUsage(argv[0]);
        return 1;
    }
    if (!QFileInfo::exists(opt.videoPath) || !QFileInfo::exists(opt.modelPath)) {
        std::fprintf(stderr, "[bench] 视频或模型文件不存在\n");
        return 1;
    }
    if (opt.channels < 1 || opt.channels > 8 || opt.seconds < 3) {
        std::fprintf(stderr, "[bench] 参数范围不合法\n");
        return 1;
    }

    QDir().mkpath(opt.outputDir);

    // 必须在创建任何 Net 之前设置：dnn 的并行后端按全局线程数拉起工作线程
    if (opt.cvThreads > 0) {
        cv::setNumThreads(opt.cvThreads);
        std::printf("[bench] OpenCV 线程数 = %d\n", opt.cvThreads);
    }

    const GroupResult detectOnly = runGroup(opt, true, false, QStringLiteral("detect_only"));
    const GroupResult recordOnly = runGroup(opt, false, true, QStringLiteral("record_only"));
    const GroupResult both       = runGroup(opt, true, true, QStringLiteral("detect_and_record"));

    std::printf("\n[bench] ===== 汇总 =====\n");
    std::printf("%-18s %10s %10s %10s %10s %10s\n", "组", "推理/s", "平均ms", "峰值ms", "采集fps",
                "CPU MHz");
    const auto printRow = [](const char* name, const GroupResult& r) {
        std::printf("%-18s %10.2f %10.1f %10.1f %10.1f %10.0f\n", name, r.inferRate, r.avgMs,
                    r.maxMs, r.capFps, r.cpuMHz);
    };
    printRow("仅推理", detectOnly);
    printRow("仅录制", recordOnly);
    printRow("推理+录制", both);

    return 0;
}
