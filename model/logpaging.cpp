#include "logpaging.h"

namespace LogPaging {

int totalPages(int totalCount, int pageSize)
{
    // 非法条数按 1 处理：分页参数来自常量，但边界不能靠调用方保证
    const int safeSize = pageSize < 1 ? 1 : pageSize;
    if (totalCount <= 0) {
        return 1;
    }
    // 向上取整，最后一页不满也计入
    return (totalCount + safeSize - 1) / safeSize;
}

int clampPage(int page, int totalPages)
{
    const int maxPage = totalPages < 1 ? 1 : totalPages;
    if (page < 1) {
        return 1;
    }
    return page > maxPage ? maxPage : page;
}

int offsetOf(int page, int pageSize)
{
    // 负数页码会算出负 OFFSET，MySQL 直接报语法错误
    const int safePage = page < 1 ? 1 : page;
    const int safeSize = pageSize < 1 ? 1 : pageSize;
    return (safePage - 1) * safeSize;
}

} // namespace LogPaging
