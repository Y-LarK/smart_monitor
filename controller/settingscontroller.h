#ifndef SETTINGSCONTROLLER_H
#define SETTINGSCONTROLLER_H

#include "../model/settingsdata.h"

#include <QList>

/**
 * @brief 设置模块的用例编排
 * 持有当前生效的快照；View 只通过它读状态、提交修改，不直接碰存储层。
 *
 * 不使用信号槽：保存流程需要"校验失败即中止、落盘失败即回滚"这种
 * 依赖返回值的顺序决策，信号无法表达，因此全部用同步返回值驱动。
 */
class SettingsController
{
public:
    SettingsController() = default;

    /**
     * @brief 读取配置并同步硬件设备
     * 内部顺序：读文件 → 同步设备 → 有变化则回写
     * @return 配置读取成功返回 true；文件缺失或损坏返回 false
     */
    bool load();

    const SettingsDraft& draft() const;

    /// 当前配置的保存路径，供启动自检使用
    QString filePath() const;

    /**
     * @brief 校验并保存一份新配置
     * 顺序：纯规则校验 → 目录可写性 → 落盘 → 成功后才提交内存。
     * 任一步失败时 draft() 保持原值，调用方无需自行回滚。
     * @return 空表示成功；非空为全部错误
     */
    QList<FieldError> apply(const SettingsDraft& next);

private:
    /// 初始即为合法快照，读取失败时界面仍能按 4 通道正常显示
    SettingsDraft m_draft = SettingsDraft::makeDefault();
};

#endif // SETTINGSCONTROLLER_H
