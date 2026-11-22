#ifndef IMAGEQUERYCONDITIONS_H
#define IMAGEQUERYCONDITIONS_H

#include "imagedto.h"

#include <QString>
#include <QVariant>
#include <QVariantList>

/**
 * @brief 图片检索的 WHERE 条件构建
 *
 * 与 QueryConditions 相同的两条取舍：
 *   1. 条件片段与绑定值出自同一份数据 —— 否则加一个条件却漏改绑定、
 *      或绑定顺序错位时 SQL 不报错、结果静默错乱。
 *   2. 只依赖 Qt Core，不碰 QSqlDatabase，单元测试无需链接 Qt6::Sql。
 *
 * where 以
 *   " FROM feature_image i LEFT JOIN abnormal_event e ON i.event_id = e.event_id WHERE "
 * 开头，调用方直接接在 SELECT 列后面即可。
 */
namespace ImageQueryConditions {

/**
 * @struct QueryParts
 * @brief 可直接用于 QSqlQuery::prepare 的子句与绑定值
 * @note bindValues 的顺序必须与 where 中占位符出现的顺序严格一致
 */
struct QueryParts
{
    QString where;           ///< 以 " FROM feature_image i LEFT JOIN ... WHERE " 开头
    QVariantList bindValues; ///< 顺序：时间起 -> 时间止 -> [通道] -> [类型]
};

/**
 * @brief 按检索条件构造 WHERE 子句与绑定值
 * @param query 检索条件，调用方需保证已通过 validate() 校验
 * @return 子句与绑定值
 * @note 时间段按左闭右开处理，结束时间自动 +1 分钟以包含该分钟
 */
QueryParts build(const ImageQuery& query);

/**
 * @brief 校验检索条件是否可用于查询
 * @param query 待校验的条件
 * @param error 失败原因，可直接展示给用户
 * @return 合法返回 true
 * @note channelId 合法区间 0..4（0=全部通道），
 *       imageType 合法区间 -1..1（-1=不限）
 */
bool validate(const ImageQuery& query, QString* error = nullptr);

} // namespace ImageQueryConditions

#endif // IMAGEQUERYCONDITIONS_H
