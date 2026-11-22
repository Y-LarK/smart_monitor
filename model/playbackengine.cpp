#include "playbackengine.h"

#include <QFileInfo>
#include <QtMinMax>
#include <cmath>
#include <opencv2/core/mat.hpp>
#include <opencv2/videoio.hpp>
#include <qtypes.h>
#include <utility>

namespace {
// 合法帧率区间：低于 1 或高于 240 一律视为容器脏数据
constexpr double kMinValidFps = 1.0;
constexpr double kMaxValidFps = 240.0;
} // namespace

PlaybackEngine::~PlaybackEngine()
{
    close();
}

bool PlaybackEngine::open(const QString& filePath, QString* error)
{
    close();
    if (filePath.isEmpty()) {
        if (error != nullptr) {
            *error = QStringLiteral("录像路径为空");
        }
        return false;
    }

    if (!QFileInfo::exists(filePath)) {
        if (error != nullptr) {
            *error = QStringLiteral("录像文件不存在或已被删除");
        }
        return false;
    }

    // 不指定后端，让 OpenCV 按扩展名选择（mp4 一般走 FFMPEG）
    if (!m_capture.open(filePath.toStdString())) {
        if (error != nullptr) {
            *error = QStringLiteral("录像文件无法打开：%1").arg(filePath);
        }
        return false;
    }

    const double fps = m_capture.get(cv::CAP_PROP_FPS);
    m_fps = (std::isfinite(fps) && fps >= kMinValidFps && fps <= kMaxValidFps) ? fps : kFallbackFps;

    const double count = m_capture.get(cv::CAP_PROP_FRAME_COUNT);
    m_frameCount       = (std::isfinite(count) && count > 0.0) ? static_cast<int>(count) : 0;
    return true;
}

void PlaybackEngine::close()
{
    if (m_capture.isOpened()) {
        m_capture.release();
    }
    m_fps        = kFallbackFps;
    m_frameCount = 0;
}

bool PlaybackEngine::isOpen() const
{
    return m_capture.isOpened();
}

double PlaybackEngine::fps() const
{
    return m_fps;
}

qint64 PlaybackEngine::durationMs() const
{
    if (m_frameCount <= 0 || m_fps <= 0.0) {
        return 0;
    }
    return static_cast<qint64>(m_frameCount * 1000.0 / m_fps);
}

bool PlaybackEngine::readNext(cv::Mat* frame)
{
    if (frame == nullptr || !m_capture.isOpened()) {
        return false;
    }

    cv::Mat next;
    if (!m_capture.read(next) || next.empty()) {
        // 解码到末尾时 read 返回 false，位置留在最后一帧
        return false;
    }
    *frame = std::move(next);
    return true;
}

bool PlaybackEngine::seekToMs(qint64 ms, cv::Mat* frame)
{
    if (!m_capture.isOpened()) {
        return false;
    }

    qint64 targetMs      = qMax<qint64>(0, ms);
    const qint64 totalMs = durationMs();
    if (totalMs > 0) {
        targetMs = qMin(targetMs, totalMs);
    }

    int targetFrame = static_cast<int>(static_cast<double>(targetMs) * m_fps / 1000.0);
    if (m_frameCount > 0) {
        targetFrame = qBound(0, targetFrame, m_frameCount - 1);
    }

    if (!m_capture.set(cv::CAP_PROP_POS_FRAMES, targetFrame) &&
        !m_capture.set(cv::CAP_PROP_POS_MSEC, static_cast<double>(targetMs))) {
        return false;
    }

    if (frame == nullptr) {
        return true;
    }

    cv::Mat located;
    if (!m_capture.read(located) || located.empty()) {
        return false;
    }
    *frame = std::move(located);
    return true;
}
