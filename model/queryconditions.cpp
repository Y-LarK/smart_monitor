#include "queryconditions.h"

#include <QDateTime>

namespace QueryConditions {

namespace {
/// 通道上限，与 SettingsDraft::Channels 一致
constexpr int kMaxChannelId = 4;
} // namespace

bool validate(const VideoQuery& query, QString* error)
{
    if (!query.date.isValid()) {
        if (error != nullptr) {
            *error = QStringLiteral("请选择日期");
        }
        return false;
    }
    if (!query.startTime.isValid() || !query.endTime.isValid()) {
        if (error != nullptr) {
            *error = QStringLiteral("时间格式无效");
        }
        return false;
    }
    // 单元日期+精确到分钟的时间段，开始晚于结束时间无法构造查询区间
    if (query.startTime > query.endTime) {
        if (error != nullptr) {
            *error = QStringLiteral("开始时间不能晚于结束时间");
        }
        return false;
    }
    if (query.channelId < 0 || query.channelId > kMaxChannelId) {
        if (error != nullptr) {
            *error = QStringLiteral("通道号无效");
        }
        return false;
    }
    // -1=不限，0=正常录制，1=侦测录制；其他值说明调用方传错了
    if (query.videoType < -1 || query.videoType > 1) {
        if (error != nullptr) {
            *error = QStringLiteral("录像类型无效");
        }
        return false;
    }
    return true;
}

QueryParts build(const VideoQuery& query)
{
    // 时间段按左闭右开处理：结束时间+1分钟，使「结束于 10:05」包含 10:05 这一分钟。
    // 库里的 DATETIME 由 QMYSQL 驱动按 UTC 写入，检索边界也要先转 UTC 再格式化，
    // 否则本地时间边界会与库中值差一个时区偏移，查不到刚录完的内容
    const QString startBound = QDateTime(query.date, query.startTime)
                                   .toUTC()
                                   .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QString endBound = QDateTime(query.date, query.endTime)
                                 .addSecs(60)
                                 .toUTC()
                                 .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

    QueryParts parts;
    parts.where = QStringLiteral(" FROM video WHERE create_time >= ? AND create_time < ?");
    parts.bindValues << startBound << endBound;

    // 通道 0 表示全部，此时不加条件
    if (query.channelId > 0) {
        parts.where += QStringLiteral(" AND channel_id = ?");
        parts.bindValues << query.channelId;
    }

    // 普通回看与移动侦测回看共用 video 表，靠类型条件分开；
    // videoType 为负表示不限，此时不加条件
    if (query.hasVideoTypeFilter()) {
        parts.where += QStringLiteral(" AND video_type = ?");
        parts.bindValues << query.videoType;
    }

    return parts;
}

} // namespace QueryConditions
