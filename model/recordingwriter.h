#ifndef RECORDINGWRITER_H
#define RECORDINGWRITER_H

/**
 * @class RecordingWriter
 * @brief  单通道分段录制：录 segmentSec -> 停 intervalSec -> 循环
 * @note 所有接口只在采集线程内调用，不跨线程
 * onFrame 返回非空表示刚结束这一段，由调用方发信号并入库
 */
#include "recordingtypes.h"
#include <QDateTime>
#include <QObject>
#include <QSize>
#include <chrono>
#include <memory>
#include <opencv2/videoio.hpp>
#include <optional>

class RecordingWriter
{
public:
    RecordingWriter(int channelId, QString dir, int segmentSec, int intervalSec, double fps,
                    RecKind kind = RecKind::Normal);
    ~RecordingWriter();

    RecordingWriter(const RecordingWriter&)            = delete;
    RecordingWriter& operator=(const RecordingWriter&) = delete;

    RecState state() const;
    QString lastError() const;

    /**
     * @brief 喂一帧，本帧导致一段结束时返回该段记录
     * @param frame BGR 原图
     * @return
     * 有值=刚收尾一段，需由调用方发信号并入库；
     * nullopt=本帧未结束任何段（绝大多数帧都是这种情况），
     * nullopt 时内部不会构造 SegmentRecord，无额外开销
     * @note
     * 用 optional 而非「返回 SegmentRecord 靠字段判空」：
     * 后者需要调用方记住「哪个字段表示无效」这种隐性约定，
     * 漏判就会把空记录入库；optional 的 has_value() 语义自明，
     * 且空态下不存在一个「字段合法但内容无意义」的对象。
     */
    std::optional<SegmentRecord> onFrame(const cv::Mat& frame);

    /**
     * @brief  收尾当前段，停止录制/线程退出时调用
     */
    std::optional<SegmentRecord> finalize();

private:
    bool openSegment(const QSize& frameSize);
    /// 每若干帧检查一次文件是否真的在增长，写盘失败时置 Failed
    bool checkWritable();
    SegmentRecord closeSegment(bool success, const QString& error);
    QString buildFilePath(const QDateTime& start) const;
    void markFailed(const QString& error);

    int m_channelId = 0;
    QString m_dir;
    int m_intervalSec    = 30;
    double m_fps         = 25.0;
    int m_segmentFrames  = 0; ///< 本段目标帧数 = fps x segmentSec
    int m_writtenFrames  = 0;
    int m_zeroSizeChecks = 0;         ///< 连续检查到文件为 0 字节的次数
    QSize m_frameSize;                ///< 当前文件的画面尺寸
    RecKind m_kind = RecKind::Normal; ///< 决定文件名前缀与 segmentRecord.kind

    std::unique_ptr<cv::VideoWriter> m_writer;
    QDateTime m_segmentStart;
    QString m_segmentFile;
    std::chrono::steady_clock::time_point m_waitBegin;
    std::chrono::steady_clock::time_point m_segmentBegin;
    int m_segmentTargetSec = 60;

    RecState m_state = RecState::Off;
    QString m_error;
};

#endif // RECORDINGWRITER_H
