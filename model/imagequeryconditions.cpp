#include "imagequeryconditions.h"

#include <QDateTime>

namespace ImageQueryConditions {

namespace {
/// 通道上限，与 SettingsDraft::Channels 一致
constexpr int kMaxChannelId = 4;
} // namespace

bool validate(const ImageQuery& query, QString* error)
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
    // 单个日期 + 精确到分钟的区间，开始晚于结束无法构造查询范围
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
    // -1=不限，0=手动截图，1=异常截图；其他值说明调用方传错了
    if (query.imageType < -1 || query.imageType > 1) {
        if (error != nullptr) {
            *error = QStringLiteral("图片类型无效");
        }
        return false;
    }
    return true;
}

QueryParts build(const ImageQuery& query)
{
    // 时间段按左闭右开处理：结束时间+1分钟，使「结束于 10:05」包含 10:05 这一分钟。
    // 库里的 DATETIME 由 QMYSQL 驱动按 UTC 写入，检索边界也要先转 UTC 再格式化，
    // 否则本地时间边界会与库中值差一个时区偏移，查不到刚拍下的图片
    const QString startBound = QDateTime(query.date, query.startTime)
                                   .toUTC()
                                   .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    const QString endBound = QDateTime(query.date, query.endTime)
                                 .addSecs(60)
                                 .toUTC()
                                 .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));

    // 手动截图的 event_id 为 NULL，必须 LEFT JOIN：用 INNER JOIN 会把手动截图整批丢掉
    QueryParts parts;
    parts.where = QStringLiteral(" FROM feature_image i LEFT JOIN abnormal_event e "
                                 "ON i.event_id = e.event_id WHERE ");
    parts.where += QStringLiteral("i.create_time >= ? AND i.create_time < ?");
    parts.bindValues << startBound << endBound;

    // 通道 0 表示全部，此时不加条件
    if (query.channelId > 0) {
        parts.where += QStringLiteral(" AND i.channel_id = ?");
        parts.bindValues << query.channelId;
    }

    // imageType 为负表示不限，此时不加条件；0 是合法类型，不能被当成「未设置」
    if (query.imageType >= 0) {
        parts.where += QStringLiteral(" AND i.image_type = ?");
        parts.bindValues << query.imageType;
    }

    return parts;
}

} // namespace ImageQueryConditions
