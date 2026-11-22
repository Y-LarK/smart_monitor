#include "objectdetector.h"

#include <QDebug>
#include <QLocale>
#include <cstddef>
#include <mutex>
#include <opencv2/core.hpp>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/types.hpp>
#include <opencv2/dnn/dnn.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>
#include <vector>

namespace {
// YOLOv8 官方预处理用 114 灰边填充；用 0（纯黑）会让模型把边框当真实内容
constexpr int kPadValue = 114;

// 模型输出第二维：4(box) + 80(COCO 类)，无 objectness
constexpr int kBoxDims    = 4;
constexpr int kClassCount = 80;
constexpr int kOutputDims = kBoxDims + kClassCount;

// 每帧最多保留的候选框数，防止极端场景下 NMS 前候选爆炸拖慢处理
constexpr int kMaxCandidates = 300;

/**
 * @brief 进程级的检测互斥锁，保证同一时刻只有一路在跑检测
 * @note
 * 多路共用 OpenCV 的全局线程池。letterbox 的 resize、blobFromImage、forward
 * 和 NMS 都会并行调度，若允许四路同时进入，工作线程数随路数成倍增长，
 * 实测 24 核上四路 + 四路录制的单帧从 57ms 劣化到 190-310ms。
 * 只锁 forward 不够：预处理与后处理同样争抢线程池。因此整个 detect 串行，
 * 配合 main 里限制的线程数，四路单帧稳定在 57-65ms。
 * 单路场景下无竞争，加锁开销为纳秒级。
 */
std::mutex s_detectMutex;
} // namespace

bool ObjectDetector::load(const std::string& modelPath, QString* error)
{
    m_loaded = false;

    if (modelPath.empty()) {
        if (error != nullptr) {
            *error = QStringLiteral("模型路径为空");
        }
        return false;
    }

    // readNetFromONNX 在文件缺失/格式错误时抛 cv::Exception，必须接住，
    // 否则启动自检阶段会直接把程序带崩
    try {
        m_net = cv::dnn::readNetFromONNX(modelPath);
    } catch (const cv::Exception& e) {
        if (error != nullptr) {
            *error = QStringLiteral("检测模型加载失败：%1").arg(QString::fromStdString(e.what()));
            qWarning() << "YOLO 模型加载失败:" << e.what();
        }
        return false;
    }

    if (m_net.empty()) {
        if (error != nullptr) {
            *error = QStringLiteral("检测模型为空：%1").arg(QString::fromStdString(modelPath));
        }
        return false;
    }

    // 单线程推理：检测线程自己就是一条线程，再开并行反而抢核
    m_net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
    m_net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);

    m_loaded = true;
    return true;
}

bool ObjectDetector::isLoaded() const
{
    return m_loaded;
}

void ObjectDetector::setConfidenceThreshold(float threshold)
{
    m_confidenceThreshold = clampThreshold(threshold);
}

void ObjectDetector::setNmsThreshold(float threshold)
{
    m_nmsThreshold = clampThreshold(threshold);
}

float ObjectDetector::confidenceThreshold() const
{
    return m_confidenceThreshold;
}

float ObjectDetector::nmsThreshold() const
{
    return m_nmsThreshold;
}

bool ObjectDetector::detect(const cv::Mat& frame, std::vector<Detection>* res)
{
    if (res == nullptr) {
        return false;
    }
    res->clear();

    if (!m_loaded || frame.empty() || frame.channels() != 3) {
        return false;
    }

    // 串行化整个检测（预处理 + forward + 后处理），原因见 s_detectMutex 的说明
    std::lock_guard<std::mutex> detectLock(s_detectMutex);

    float scale    = 1.0f;
    int padW       = 0;
    int padH       = 0;
    cv::Mat padded = letterBox(frame, &scale, &padW, &padH);

    // swapRB = true：OpenCV 原图是 BGR，模型训练用 RGB
    cv::Mat blob = cv::dnn::blobFromImage(padded, 1.0 / 255.0, cv::Size(kInputSize, kInputSize),
                                          cv::Scalar(), true, false);
    m_net.setInput(blob);

    cv::Mat output;
    try {
        output = m_net.forward();
    } catch (const cv::Exception& exception) {
        qWarning() << "YOLO 推理失败:" << exception.what();
        return false;
    }

    // 期望 [1, 84, 8400]；形状不符说明模型不是这个导出规格，直接判失败
    if (output.dims != 3 || output.size[1] != kOutputDims) {
        qWarning() << "YOLO 输出形状异常，期望 [1,84,N]，实际维度" << output.dims
                   << "size1 =" << (output.dims == 3 ? output.size[1] : -1);
        return false;
    }

    const int numAnchors = output.size[2];

    // 输出是 [1,84,N]（通道在前），逐 anchor 取第 4+classId 列更直观，
    // 但跨行访问步长等于 N，缓存不友好；这里转成 [N,84] 连续布局后再遍历。
    // 缓冲复用：每帧新建 Mat 会反复分配约 2.8MB，长期运行带来无谓的内存压力
    if (m_transposed.rows != numAnchors || m_transposed.cols != kOutputDims) {
        m_transposed.create(numAnchors, kOutputDims, CV_32F);
    }
    cv::Mat flat(output.size[1], output.size[2], CV_32F, output.ptr<float>());
    cv::transpose(flat, m_transposed);

    std::vector<cv::Rect> boxes;
    std::vector<float> confidences;
    boxes.reserve(64);
    confidences.reserve(64);

    for (int i = 0; i < numAnchors; ++i) {
        const float* row = m_transposed.ptr<float>(i);

        // YOLOv8 无 objectness，类别分数已含置信含义，直接取 person 那一列
        const float confidence = row[kBoxDims + kPersonClassId];
        if (confidence < m_confidenceThreshold) {
            continue;
        }

        // 中心点式 -> 左上角式，再除掉 letterbox 的缩放与边距还原到原图坐标
        const float cx = row[0];
        const float cy = row[1];
        const float w  = row[2];
        const float h  = row[3];

        const float x1 = (cx - w * 0.5f - static_cast<float>(padW)) / scale;
        const float y1 = (cy - h * 0.5f - static_cast<float>(padH)) / scale;
        const float bw = w / scale;
        const float bh = h / scale;

        // 裁到原图边界：letterbox 边距会让框越界，直接画会画出画面外
        const cv::Rect box(static_cast<int>(x1), static_cast<int>(y1), static_cast<int>(bw),
                           static_cast<int>(bh));
        const cv::Rect clipped = box & cv::Rect(0, 0, frame.cols, frame.rows);
        if (clipped.width <= 0 || clipped.height <= 0) {
            continue;
        }

        boxes.push_back(clipped);
        confidences.push_back(confidence);

        if (static_cast<int>(boxes.size()) >= kMaxCandidates) {
            break;
        }
    }

    if (boxes.empty()) {
        return true;
    }

    std::vector<int> keep;
    cv::dnn::NMSBoxes(boxes, confidences, m_confidenceThreshold, m_nmsThreshold, keep);

    res->reserve(keep.size());
    for (int index : keep) {
        Detection detection;
        detection.box        = boxes[static_cast<size_t>(index)];
        detection.confidence = confidences[static_cast<size_t>(index)];
        res->push_back(detection);
    }
    return true;
}

cv::Mat ObjectDetector::letterBox(const cv::Mat& frame, float* scale, int* padW, int* padH)
{
    const float ratioW = static_cast<float>(kInputSize) / static_cast<float>(frame.cols);
    const float ratioH = static_cast<float>(kInputSize) / static_cast<float>(frame.rows);
    const float ratio  = ratioW < ratioH ? ratioW : ratioH;

    const int newW = static_cast<int>(static_cast<float>(frame.cols) * ratio);
    const int newH = static_cast<int>(static_cast<float>(frame.rows) * ratio);

    cv::Mat resized;
    cv::resize(frame, resized, cv::Size(newW, newH), 0.0, 0.0, cv::INTER_LINEAR);

    cv::Mat padded(kInputSize, kInputSize, frame.type(), cv::Scalar::all(kPadValue));

    // 左右/上下边距可能奇数差 1，统一把多出来的那 1 像素放右下
    const int top  = (kInputSize - newH) / 2;
    const int left = (kInputSize - newW) / 2;

    resized.copyTo(padded(cv::Rect(left, top, newW, newH)));
    if (scale != nullptr) {
        *scale = ratio;
    }
    if (padW != nullptr) {
        *padW = left;
    }
    if (padH != nullptr) {
        *padH = top;
    }
    return padded;
}

float ObjectDetector::clampThreshold(float value)
{
    // NaN 同样落到默认值：NaN 参与比较恒为 false，不处理会让后续过滤全部失效
    if (!(value > 0.0f && value <= 1.0f)) {
        return 0.45f;
    }
    return value;
}
