#ifndef SETTINGSDATA_H
#define SETTINGSDATA_H

#include "camerainfo.h"

#include <QList>
#include <QString>
#include <array>
#include <cstdint>

/**
 * @brief 设置页的完整数据快照
 * 传给 store 落盘、传给 validator 校验，避免各层各自读全局状态
 */
struct SettingsDraft
{
    static constexpr int Channels        = 4;
    static constexpr int DefaultInterval = 30;

    /// 下拉框候选值，设置页与校验器共用，避免两处各写一份
    static constexpr std::array<int, 4> AllowedIntervals = {10, 30, 60, 120};

    QString filePath;
    int timeInterval = DefaultInterval;
    QList<CameraInfo> cameras; ///< 恒为 Channels 条，按 channelId 1..4 有序

    static bool isIntervalAllowed(int interval)
    {
        for (int allowed : AllowedIntervals) {
            if (allowed == interval) {
                return true;
            }
        }
        return false;
    }

    /**
     * @brief 首次启动 / 配置损坏时的兜底快照
     * 恒含 Channels 条虚拟通道，界面可以无条件按 0..3 取用
     */
    static SettingsDraft makeDefault()
    {
        SettingsDraft draft;
        draft.cameras.reserve(Channels);
        for (int channelId = 1; channelId <= Channels; ++channelId) {
            CameraInfo cam;
            cam.setChannelId(channelId);
            cam.setDeviceId(QString());
            cam.setCameraName(QStringLiteral("virtual camera"));
            draft.cameras.append(cam);
        }
        return draft;
    }
};

/**
 * @brief 出错的字段，供 View 定位到具体控件
 */
enum class SettingsField : std::uint8_t
{
    FilePath,
    TimeInterval,
    ChannelName,
    ChannelId
};

/**
 * @brief 一条校验错误
 * index 为摄像头下标；FilePath / TimeInterval 时为 -1
 */
struct FieldError
{
    SettingsField field;
    int index = -1;
    QString message;
};

#endif // SETTINGSDATA_H
