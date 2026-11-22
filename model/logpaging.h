#ifndef LOGPAGING_H
#define LOGPAGING_H

/**
 * @namespace LogPaging
 * @brief 日志页的分页计算（纯逻辑，不依赖 Qt 与数据库）
 * @note 与 PhotoPaging 拆开是因为每页条数不同：九宫格由布局钉死为 9，
 *       日志表格按行数算，条数作为参数传入才能单独验证边界
 */
namespace LogPaging {

/// 日志页每页条数
constexpr int kPageSize = 10;

/**
 * @brief 总页数
 * @param totalCount 满足条件的总条数
 * @param pageSize   每页条数，必须 > 0
 * @return 页数，至少为 1
 * @note 0 条也返回 1，页面才能显示「第 1/1 页」
 */
int totalPages(int totalCount, int pageSize = kPageSize);

/**
 * @brief 把页码夹取到 [1, totalPages]
 * @param page       待夹取的页码
 * @param totalPages 总页数，小于 1 时按 1 处理
 * @return 合法页码
 */
int clampPage(int page, int totalPages);

/**
 * @brief 页码换算成 SQL OFFSET
 * @param page     页码，小于 1 按 1 处理
 * @param pageSize 每页条数，小于 1 按 1 处理
 * @return (page - 1) * pageSize
 */
int offsetOf(int page, int pageSize = kPageSize);

} // namespace LogPaging

#endif // LOGPAGING_H
