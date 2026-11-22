#ifndef PHOTOPAGING_H
#define PHOTOPAGING_H

/**
 * @namespace PhotoPaging
 * @brief 图片九宫格的分页计算（纯逻辑，不依赖 Qt 与数据库）
 * @note 抽成独立模块的目的与 QueryConditions 相同：页码边界是最容易写错、
 *       又最难在界面上复现的地方，独立出来后可以脱离数据库直接单测。
 */
namespace PhotoPaging {

/// 每页条数：3 行 × 3 列
constexpr int kPageSize = 9;

/**
 * @brief 总页数
 * @param totalCount 满足条件的总条数
 * @return 页数，至少为 1
 * @note 0 条也返回 1，页面才能显示「第 1/1 页」而不是「第 1/0 页」
 */
int totalPages(int totalCount);

/**
 * @brief 把页码夹取到 [1, totalPages] 区间
 * @param page       待夹取的页码
 * @param totalPages 总页数
 * @return 合法页码
 * @note 筛选后总数变少时，原页码可能越界，夹取后需要重查一次
 */
int clampPage(int page, int totalPages);

/**
 * @brief 页码换算成 SQL OFFSET
 * @param page 页码，小于 1 按 1 处理
 * @return (page - 1) * kPageSize
 */
int offsetOf(int page);

} // namespace PhotoPaging

#endif // PHOTOPAGING_H
