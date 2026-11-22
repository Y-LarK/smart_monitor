#ifndef RECORDINGTYPES_H
#define RECORDINGTYPES_H

#include <QDateTime>
#include <QObject>
#include <cstdint>

enum class RecState : std::uint8_t
{
    Off,       ///< 未启用录制（未登录）
    Recording, ///< 正在写当前段
    Waiting,   ///< 两段之间的间隔
    Failed     ///< 打开或写入失败
};

enum class RecKind : std::uint8_t
{
    Normal    = 0,
    Detection = 1
};

/**
 * @struct SegmentRecord
 * @brief  一段视频的结果
 * @note error 非空表示该段失败，不入库
 */
struct SegmentRecord
{
    int channelId = 0;
    QString fileName;
    QString filePath;
    QDateTime startTime;
    int durationSec = 0;
    QString error;
    RecKind kind = RecKind::Normal; ///< 入库时写 video_type
};

/**
 * @struct RecordingConfig
 * @brief  录制参数
 */
struct RecordingConfig
{
    QString dir;                ///< 存储目录（<base>/videos）
    QString abnormalPictureDir; ///< 异常截图目录（<base>/pictures/异常），空表示未配置
    int segmentSec  = 60;       ///< 单段时长
    int intervalSec = 30;       ///< 段与段之间的间隔
};

Q_DECLARE_METATYPE(RecState)
Q_DECLARE_METATYPE(SegmentRecord)

#endif // RECORDINGTYPES_H
