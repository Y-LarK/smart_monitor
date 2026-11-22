#ifndef SETTINGSSTORE_H
#define SETTINGSSTORE_H

#include "settingsdata.h"

#include <QString>

/**
 * @brief 设置数据的持久化与外部设备同步
 * 只负责文件 / 硬件
 */
namespace SettingsStore {

/// config.json 的绝对路径，与可执行文件同目录
QString configFilePath();

/**
 * @brief 从 config.json 读入，并配置为合法设置
 * 文件不存在或解析失败时返回 false，out 保持原样
 */
bool load(SettingsDraft* out);

/// 原子写入 config.json，失败时不会留下残缺文件
bool save(const SettingsDraft& draft);

/**
 * @brief 枚举当前设备，按 deviceId 把通道还原到同一设备上
 * @param draft 输入旧配置，输出同步后的配置
 * @return 与同步前相比是否有变化，true 时需要回写 config.json
 */
bool syncDevices(SettingsDraft* draft);

} // namespace SettingsStore

#endif // SETTINGSSTORE_H
