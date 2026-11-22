#ifndef OBJECTDETECTOR_H_
#define OBJECTDETECTOR_H_

#include <QObject>
#include <opencv2/core/mat.hpp>
#include <opencv2/core/types.hpp>
#include <opencv2/dnn.hpp>
#include <string>
#include <vector>

/**
 * @struct Detection
 * @brief 一个人体检测结果
 * @note box 是原图坐标系，已从 letterbox 的 640x640 反算回来
 */
struct Detection
{
    cv::Rect box;
    float confidence = 0.f;
};

/**
 * @class ObjectDetector
 * @brief YOLOv8n(COCO) 的人体检测器，只取 class 0 = person
 * @note
 * 纯 C++，不依赖 Qt 线程/信号，便于独立验证。
 * 所有接口非线程安全：一个实例只在一个线程里用。
 * 模型输出 [1,84,8400]，84 = 4(box) + 80(class)，无 objectness，
 * 框为中心点式 cx,cy,w,h，需做 letterbox 反算。
 */
class ObjectDetector
{
public:
    static constexpr int kPersonClassId = 0; ///< COCO 里 person 的类别下标

    /// 模型输入边长。导出时用 imgsz=512：相对 640 单帧耗时约降 35%，
    /// 而主目标置信度基本不变（0.871 vs 0.890）；416 虽然更快，但远处小目标
    /// 从 0.436 掉到 0.292，漏检风险偏大。改这里必须同步换 onnx 模型
    static constexpr int kInputSize = 512;

    ObjectDetector()  = default;
    ~ObjectDetector() = default;

    ObjectDetector(const ObjectDetector&)            = delete;
    ObjectDetector& operator=(const ObjectDetector&) = delete;

    /**
     * @brief 加载 onnx 模型
     * @param modelPath
     * @param error
     * @return 成功返回 true, error为失败原因
     */
    bool load(const std::string& modelPath, QString* error = nullptr);

    bool isLoaded() const;

    /**
     * @brief 置信度阈值
     * @param threshold (0,1] 越界忽略
     */
    void setConfidenceThreshold(float threshold);

    /**
     * @brief NMS的 IoU 阈值
     * @param threshold (0,1] 越界忽略
     */
    void setNmsThreshold(float threshold);

    float confidenceThreshold() const;
    float nmsThreshold() const;

    /**
     * @brief 检测一帧里的人体
     * @param frame BGR 三通道原图
     * @param res 输出
     * @return 成功返回 true
     */
    bool detect(const cv::Mat& frame, std::vector<Detection>* res);

private:
    /// 等比缩放到 640x640 并居中填充 114 灰边
    static cv::Mat letterBox(const cv::Mat& frame, float* scale, int* padW, int* padH);

    /// 单调性裁剪：把阈值限制到合法区间，避免传入 0 或 1 之外的值
    static float clampThreshold(float value);

    cv::dnn::Net m_net;
    bool m_loaded               = false;
    float m_confidenceThreshold = 0.45f;
    float m_nmsThreshold        = 0.5f;

    /// 输出转置缓冲：复用可避免每帧分配约 2.8MB，长期运行减少内存压力
    cv::Mat m_transposed;
};

#endif // OBJECTDETECTOR_H_
