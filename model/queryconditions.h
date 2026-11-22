#ifndef QUERYCONDITIONS_H
#define QUERYCONDITIONS_H

#include "videorecord.h"

#include <QString>
#include <QVariant>
#include <QVariantList>

/**
 * @brief 录像检索的 WHERE 条件构建
 *
 * 单独拆出来的原因有两条：
 *   1. 让「条件拼接」与「参数绑定」出自同一份数据 —— 原本这是两段平行的
 *      代码，加一处条件却漏改绑定、或绑定顺序错位，查询结果会静默错乱且
 *      不报错，是最隐蔽的一类缺陷。合并到 QueryParts 后物理上不可能不一致。
 *   2. 只依赖 Qt Core（QString / QVariantList），不碰 QSqlDatabase，
 *      因此单元测试无需链接 Qt6::Sql，也不必准备真实数据库。
 */
namespace QueryConditions {

/**
 * @struct QueryParts
 * @brief 可直接用于 QSqlQuery::prepare 的子句与绑定值
 * @note bindValues 的顺序必须与 where 中占位符出现的顺序严格一致
 */
struct QueryParts
{
    QString where;           ///< 以 " FROM video WHERE " 开头的子句
    QVariantList bindValues; ///< 顺序：时间起 -> 时间止 -> [通道] -> [类型]
};

/**
 * @brief 按检索条件构造 WHERE 子句与绑定值
 * @param query 检索条件，调用方需保证已通过 validate() 校验
 * @return 子句与绑定值
 * @note 时间段按左闭右开处理，结束时间自动 +1 分钟以包含该分钟
 */
QueryParts build(const VideoQuery& query);

/**
 * @brief 校验检索条件是否可用于查询
 * @param query 待校验的条件
 * @param error 失败原因，可直接展示给用户
 * @return 合法返回 true
 * @note channelId 合法区间为 0..4（0=全部通道），
 *       videoType 合法区间为 -1..1（-1=不限）
 */
bool validate(const VideoQuery& query, QString* error = nullptr);

} // namespace QueryConditions

#endif // QUERYCONDITIONS_H
