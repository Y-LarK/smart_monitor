#ifndef PLAYBACKENGINE_H
#define PLAYBACKENGINE_H

/**
 * @class PlaybackEngine
 * @brief 单路录像文件读取器，封装 VideoCapture
 * @note
 * 只负责文件与帧：不持有定时器
 * 播放节拍与状态机由 PlaybackController 驱动
 * 所有接口只在主线程调用
 */
#include <QObject>
#include <opencv2/core/mat.hpp>
#include <opencv2/videoio.hpp>
#include <qtypes.h>
class PlaybackEngine
{
public:
    PlaybackEngine() = default;
    ~PlaybackEngine();

    PlaybackEngine(const PlaybackEngine&)            = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    /**
     * @brief  打开录像文件
     * @param filePath
     * @param error
     * @return 成功返回true，失败 error 为原因
     */
    bool open(const QString& filePath, QString* error = nullptr);

    void close();

    bool isOpen() const;

    /**
     * @brief  文件帧率；
     * @return 无合法值时回退 25
     */
    double fps() const;

    /**
     * @brief  按帧推算的总时长
     * @return 帧未知返回 0
     */
    qint64 durationMs() const;

    /**
     * @brief  读取下一帧
     * @param frame
     * @return 失败时返回 false
     */
    bool readNext(cv::Mat* frame);

    bool seekToMs(qint64 ms, cv::Mat* frame = nullptr);

private:
    static constexpr double kFallbackFps = 25.0;

    cv::VideoCapture m_capture;
    double m_fps     = kFallbackFps;
    int m_frameCount = 0;
};

#endif // PLAYBACKENGINE_H
