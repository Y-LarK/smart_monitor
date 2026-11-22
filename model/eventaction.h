#ifndef EVENTACTION_H
#define EVENTACTION_H

#include <cstdint>

/**
 * @enum EventAction
 * @brief 删除异常图片后对 abnormal_event 行采取的动作
 * @note 与 UserController::Result 一致，用 uint8_t 作底层类型，只有两个取值
 */
enum class EventAction : std::uint8_t
{
    Update, ///< 事件下仍有剩余图片，只同步 image_count
    Remove  ///< 最后一张图片被删，整条事件记录一并删除
};

/**
 * @brief 按事件下剩余图片数决定动作
 * @param remaining 删除后剩余的图片数
 * @return 剩余 <= 0 时为 Remove，否则为 Update
 * @note 抽成不依赖 Qt 与数据库的纯函数：删除流程的事务顺序无法在单测里铺开，
 *       但「剩余几张 → 更新还是删事件」这条判断可以独立钉住边界。
 *       负数按 0 处理，避免上游统计出错时留下 image_count 为负的孤儿事件。
 */
inline EventAction decideAction(int remaining)
{
    return remaining <= 0 ? EventAction::Remove : EventAction::Update;
}

#endif // EVENTACTION_H
