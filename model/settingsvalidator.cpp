#include "settingsvalidator.h"

#include <QHash>

QList<FieldError> SettingsValidator::validate(const SettingsDraft &draft) {
  QList<FieldError> errors;

  if (draft.filePath.trimmed().isEmpty()) {
    errors.append({SettingsField::FilePath, -1,
                   QStringLiteral("存储根目录不能为空，请点击浏览选择目录")});
  }

  if (!SettingsDraft::isIntervalAllowed(draft.timeInterval)) {
    errors.append({SettingsField::TimeInterval, -1,
                   QStringLiteral("间隔时间必须是允许的取值之一")});
  }

  // 通道号 -> 首次出现的行号，用于提示重复发生在哪两行
  QHash<int, int> channelRow;
  for (int i = 0; i < draft.cameras.size(); ++i) {
    const CameraInfo &camera = draft.cameras.at(i);

    if (camera.getChannelName().trimmed().isEmpty()) {
      errors.append(
          {SettingsField::ChannelName, i,
           QStringLiteral("第 %1 个摄像头的通道名不能为空").arg(i + 1)});
    }

    const int channelId = camera.getChannelId();
    const auto it = channelRow.constFind(channelId);
    if (it != channelRow.constEnd()) {
      errors.append(
          {SettingsField::ChannelId, i,
           QStringLiteral("第 %1 个摄像头选择的通道号 %2 与第 %3 个重复")
               .arg(i + 1)
               .arg(channelId)
               .arg(*it + 1)});
    } else {
      channelRow.insert(channelId, i);
    }
  }

  return errors;
}
