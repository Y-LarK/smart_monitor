#include "recordingwriter.h"
#include "recordingtypes.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QSize>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <opencv2/core/types.hpp>
#include <opencv2/videoio.hpp>
#include <optional>
#include <utility>

namespace {
constexpr int kMinSegmentFrames = 1;

// 每 300 帧检查一次是否真的落盘（60fps 约 5 秒）
constexpr int kSizeCheckEveryFrames = 300;

// OpenCV 的 mp4 muxer 有内部缓冲，单次 0 字节不代表失败，连续两次才判定
constexpr int kZeroSizeFailCount = 2;

QString channelTag(int channelId)
{
    return QStringLiteral("通道%1").arg(channelId);
}
} // namespace

RecordingWriter::RecordingWriter(int channelId, QString dir, int segmentSec, int intervalSec,
                                 double fps, RecKind kind)
    : m_channelId(channelId), m_dir(std::move(dir)),
      m_intervalSec(intervalSec >= 0 ? intervalSec : 0), m_fps(fps > 0.0 ? fps : 25.0), m_kind(kind)
{
    // 段长按内容帧数计算：文件真实时长与 video_duration 一致，回放进度条才准
    const int targetSec = segmentSec > 0 ? segmentSec : 60;
    const int frames    = static_cast<int>(std::lround(m_fps * targetSec));
    m_segmentTargetSec  = targetSec;
    m_segmentFrames     = frames > kMinSegmentFrames ? frames : kMinSegmentFrames;
}

RecordingWriter::~RecordingWriter()
{
    if (m_writer) {
        m_writer->release();
    }
}

RecState RecordingWriter::state() const
{
    return m_state;
}

QString RecordingWriter::lastError() const
{
    return m_error;
}

std::optional<SegmentRecord> RecordingWriter::onFrame(const cv::Mat& frame)
{
    if (m_state == RecState::Failed || frame.empty()) {
        return std::nullopt;
    }

    // 首帧或间隔结束；开新段
    if (m_state == RecState::Off || m_state == RecState::Waiting) {
        if (m_state == RecState::Waiting) {
            const auto elapsed = std::chrono::steady_clock::now() - m_waitBegin;
            if (elapsed < std::chrono::seconds(m_intervalSec)) {
                return std::nullopt;
            }
        }

        if (!openSegment(QSize(frame.cols, frame.rows))) {
            // 打开失败，清理状态并置Failed
            static_cast<void>(closeSegment(false, m_error));
            return std::nullopt;
        }
        m_state = RecState::Recording;
    }

    // 采集源分辨率变化时当前文件无法继续写，收尾后下一帧重开
    if (m_frameSize != QSize(frame.cols, frame.rows)) {
        SegmentRecord record = closeSegment(true, QString());
        m_state              = RecState::Waiting;
        m_waitBegin          = std::chrono::steady_clock::now();
        return record;
    }

    m_writer->write(frame);
    ++m_writtenFrames;

    if (!checkWritable()) {
        return std::nullopt;
    }

    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - m_segmentBegin);
    // 主判据：真实录制时间到点；兜底：帧数上限，防止 msleep 失准导致段过长
    if (elapsed.count() < m_segmentTargetSec && m_writtenFrames < m_segmentFrames) {
        return std::nullopt;
    }

    SegmentRecord record = closeSegment(true, QString());
    m_state              = RecState::Waiting;
    m_waitBegin          = std::chrono::steady_clock::now();
    return record;
}

std::optional<SegmentRecord> RecordingWriter::finalize()
{
    if (m_state != RecState::Recording || m_writtenFrames <= 0) {
        m_state = RecState::Off;
        return std::nullopt;
    }

    SegmentRecord record = closeSegment(true, QString());
    m_state              = RecState::Off;
    return record;
}

bool RecordingWriter::openSegment(const QSize& frameSize)
{
    // QDir("") 等价于当前目录，exists() 会返回 true；必须先挡住空路径，
    // 否则配置缺失时录像会静默写进进程工作目录
    if (m_dir.isEmpty() || !QDir(m_dir).exists()) {
        m_error = QStringLiteral("存储目录无效：%1").arg(m_dir);
        markFailed(m_error);
        return false;
    }

    m_segmentStart = QDateTime::currentDateTime();
    m_segmentBegin = std::chrono::steady_clock::now();
    m_segmentFile  = buildFilePath(m_segmentStart);
    m_frameSize    = frameSize;

    auto writer       = std::make_unique<cv::VideoWriter>();
    const int fourcc  = cv::VideoWriter::fourcc('a', 'v', 'c', '1');
    const bool opened = writer->open(m_segmentFile.toStdString(), cv::CAP_FFMPEG, fourcc, m_fps,
                                     cv::Size(frameSize.width(), frameSize.height()));
    if (!opened) {
        m_error = QStringLiteral("H.264 编码器打开失败：%1").arg(m_segmentFile);
        markFailed(m_error);
        return false;
    }

    m_writer         = std::move(writer);
    m_writtenFrames  = 0;
    m_zeroSizeChecks = 0;
    m_error.clear();
    return true;
}

bool RecordingWriter::checkWritable()
{
    if (m_writtenFrames % kSizeCheckEveryFrames != 0) {
        return true;
    }

    // cv::VideoWriter::write 没有返回值，只能靠文件大小判断是否真的落盘
    if (QFileInfo(m_segmentFile).size() > 0) {
        m_zeroSizeChecks = 0;
        return true;
    }

    if (++m_zeroSizeChecks < kZeroSizeFailCount) {
        return true;
    }

    m_error = QStringLiteral("录像写入失败（文件始终为 0 字节）：%1").arg(m_segmentFile);
    markFailed(m_error);
    static_cast<void>(closeSegment(false, m_error));
    return false;
}

SegmentRecord RecordingWriter::closeSegment(bool success, const QString& error)
{
    SegmentRecord record;
    record.channelId   = m_channelId;
    record.fileName    = QFileInfo(m_segmentFile).fileName();
    record.filePath    = m_segmentFile;
    record.startTime   = m_segmentStart;
    record.durationSec = static_cast<int>(std::lround(m_writtenFrames / m_fps));
    record.error       = error;
    record.kind        = m_kind;

    if (m_writer) {
        m_writer->release();
        m_writer.reset();
    }

    if (success) {
        const QFileInfo info(m_segmentFile);
        if (!info.exists() || info.size() == 0) {
            record.error = QStringLiteral("录制文件为空：%1").arg(m_segmentFile);
        }
    }

    m_writtenFrames  = 0;
    m_zeroSizeChecks = 0;
    m_segmentFile.clear();
    return record;
}

QString RecordingWriter::buildFilePath(const QDateTime& start) const
{
    const QString prefix =
        (m_kind == RecKind::Detection) ? QStringLiteral("异常") : QStringLiteral("正常");
    const QString base =
        QStringLiteral("%1_%2_%3")
            .arg(prefix, channelTag(m_channelId), start.toString(QStringLiteral("yyyyMMddHHmmss")));
    QString path = QDir(m_dir).filePath(base + QStringLiteral(".mp4"));
    // 同通道同秒重启时避免覆盖已有文件；不设上限，测试把间隔调到 0 时也能兜住
    for (int suffix = 2; QFileInfo::exists(path); ++suffix) {
        path = QDir(m_dir).filePath(QStringLiteral("%1_%2.mp4").arg(base).arg(suffix));
    }
    return path;
}

void RecordingWriter::markFailed(const QString& error)
{
    m_state = RecState::Failed;
    m_error = error;
}
