#ifndef SETTINGSVALIDATOR_H
#define SETTINGSVALIDATOR_H

#include "settingsdata.h"

#include <QList>

/**
 * @brief 设置数据的纯规则校验
 * 目录可写性属于 I/O，通过本层校验后另做
 */
namespace SettingsValidator {

/// 返回全部错误，空表示通过；一次收集完便于界面一次列清
QList<FieldError> validate(const SettingsDraft& draft);

} // namespace SettingsValidator

#endif // SETTINGSVALIDATOR_H
