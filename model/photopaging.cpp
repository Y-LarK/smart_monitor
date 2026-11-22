#include "photopaging.h"

namespace PhotoPaging {

int totalPages(int totalCount)
{
    // 空结果仍占一页：界面统一按「第 1/1 页」显示，避免出现 0 页这种非法状态
    if (totalCount <= 0) {
        return 1;
    }
    // 向上取整，最后一页不满也计入
    return (totalCount + kPageSize - 1) / kPageSize;
}

int clampPage(int page, int totalPages)
{
    // totalPages 理论上恒 >= 1；这里仍做兜底，防止调用方传入 0 时得到 0 页
    const int maxPage = totalPages < 1 ? 1 : totalPages;
    if (page < 1) {
        return 1;
    }
    return page > maxPage ? maxPage : page;
}

int offsetOf(int page)
{
    // 负数页码会算出负 OFFSET，MySQL 直接报语法错误，先按第 1 页兜底
    const int safePage = page < 1 ? 1 : page;
    return (safePage - 1) * kPageSize;
}

} // namespace PhotoPaging
