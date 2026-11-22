#include "settingsstore.h"

#include <QCameraDevice>
#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QList>
#include <QMediaDevices>
#include <QSaveFile>
#include <QSet>
#include <qlogging.h>

#include <algorithm>

namespace {

QString deviceIdOf(const QCameraDevice& device)
{
    return QString::fromUtf8(device.id());
}

bool sameCamera(const CameraInfo& lhs, const CameraInfo& rhs)
{
    return lhs.getChannelId() == rhs.getChannelId() &&
           lhs.getChannelName() == rhs.getChannelName() &&
           lhs.getCameraName() == rhs.getCameraName() && lhs.getDeviceId() == rhs.getDeviceId();
}

/// 把摄像头列表修改为：恰好 Channels 条、通道号 1..Channels 唯一、按通道号升序
/// 首次出现的合法通道号原样保留，越界或重复的与补齐的条目一起按升序领空位
void normalizeChannels(QList<CameraInfo>* cameras)
{
    // 多出来的条目直接丢弃，下游按固定 Channels 行取用时不会越界
    if (cameras->size() > SettingsDraft::Channels) {
        cameras->erase(cameras->begin() + SettingsDraft::Channels, cameras->end());
    }

    // 第一趟：首次出现的合法通道号保留，其余置 0 作待分配标记
    QSet<int> used;
    for (CameraInfo& camera : *cameras) {
        const int id = camera.getChannelId();
        if (id >= 1 && id <= SettingsDraft::Channels && !used.contains(id)) {
            used.insert(id);
        } else {
            camera.setChannelId(0);
        }
    }

    // 第二趟：待分配的条目按列表顺序领空位
    int nextFree = 1;
    for (CameraInfo& camera : *cameras) {
        if (camera.getChannelId() != 0) {
            continue;
        }
        while (used.contains(nextFree)) {
            ++nextFree;
        }
        camera.setChannelId(nextFree);
        used.insert(nextFree);
    }

    // 第三趟：不足 Channels 条时补虚拟通道，同样只领空位
    while (cameras->size() < SettingsDraft::Channels) {
        while (used.contains(nextFree)) {
            ++nextFree;
        }
        CameraInfo cam;
        cam.setChannelId(nextFree);
        cam.setDeviceId(QString());
        cam.setCameraName(QStringLiteral("virtual camera"));
        used.insert(nextFree);
        cameras->append(cam);
    }

    // 列表顺序与通道号一致，可按 index + 1 反推通道号
    std::sort(cameras->begin(), cameras->end(), [](const CameraInfo& lhs, const CameraInfo& rhs) {
        return lhs.getChannelId() < rhs.getChannelId();
    });
}

} // namespace

QString SettingsStore::configFilePath()
{
    static const QString path = QCoreApplication::applicationDirPath() + "/config.json";
    return path;
}

bool SettingsStore::save(const SettingsDraft& draft)
{
    // QSaveFile 先写临时文件，commit 成功才替换，写一半崩溃不会破坏原文件
    QSaveFile file(configFilePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << "配置文件打开失败:" << file.errorString();
        return false;
    }

    QJsonObject rootObj;
    rootObj["file_path"]    = draft.filePath;
    rootObj["timeInterval"] = draft.timeInterval;

    QJsonArray camArray;
    for (const CameraInfo& cam : draft.cameras) {
        QJsonObject camObj;
        camObj["cameraName"]  = cam.getCameraName();
        camObj["channelName"] = cam.getChannelName();
        camObj["channelId"]   = cam.getChannelId();
        camObj["deviceId"]    = cam.getDeviceId();
        camArray.append(camObj);
    }
    rootObj["cameras"] = camArray;

    const QByteArray data = QJsonDocument(rootObj).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        qWarning() << "配置写入不完整:" << file.errorString();
        file.cancelWriting();
        return false;
    }

    // commit 内部会 fsync 并原子替换；失败时原文件保持不变
    if (!file.commit()) {
        qWarning() << "配置提交失败:" << file.errorString();
        return false;
    }
    return true;
}

bool SettingsStore::load(SettingsDraft* out)
{
    if (out == nullptr) {
        return false;
    }

    QFile file(configFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }

    const QByteArray jsonData = file.readAll();
    QJsonParseError jsonError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonData, &jsonError);
    if (jsonError.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject rootObj = doc.object();

    SettingsDraft draft;
    draft.filePath     = rootObj["file_path"].toString();
    draft.timeInterval = rootObj["timeInterval"].toInt();

    // 非法或缺失的间隔回落到默认值，避免下拉框拿到 -1 落出空选项
    if (!SettingsDraft::isIntervalAllowed(draft.timeInterval)) {
        draft.timeInterval = SettingsDraft::DefaultInterval;
    }

    // 超出的条目由 normalizeChannels 统一截断，这里不做二次判断
    const QJsonArray camArray = rootObj["cameras"].toArray();
    for (const auto& value : camArray) {
        const QJsonObject camObj = value.toObject();

        CameraInfo cam;
        cam.setCameraName(camObj["cameraName"].toString());
        cam.setChannelName(camObj["channelName"].toString());
        cam.setChannelId(camObj["channelId"].toInt());
        cam.setDeviceId(camObj["deviceId"].toString());
        draft.cameras.append(cam);
    }

    // 补齐到 Channels 条、通道号唯一有序
    normalizeChannels(&draft.cameras);

    *out = draft;
    return true;
}

bool SettingsStore::syncDevices(SettingsDraft* draft)
{
    if (draft == nullptr) {
        return false;
    }

    const QList<CameraInfo> oldCameras = draft->cameras;

    // 枚举设备, 跳过红外
    QList<QCameraDevice> devices;
    const QList<QCameraDevice> allDevices = QMediaDevices::videoInputs();
    for (const QCameraDevice& device : allDevices) {
        if (devices.size() >= SettingsDraft::Channels) {
            break;
        }
        if (device.description().contains("IR")) {
            continue;
        }
        devices.append(device);
    }

    // 旧配置 deviceId-> 通道号 通道号-> 用户起的摄像头名
    QHash<QString, int> idToChannel;
    QHash<int, QString> oldChannelNames;
    for (const CameraInfo& camera : oldCameras) {
        oldChannelNames.insert(camera.getChannelId(), camera.getChannelName());
        if (!camera.getDeviceId().isEmpty()) {
            idToChannel.insert_or_assign(camera.getDeviceId(), camera.getChannelId());
        }
    }

    // 匹配：按 deviceId 原位还原
    // 设备枚举顺序变化时不会把通道串到别的摄像头上
    QHash<int, int> channelToDeviceIdx;
    QSet<int> usedChannels;
    QList<int> pendingIdx;
    for (int i = 0; i < devices.size(); ++i) {
        const QString deviceId = deviceIdOf(devices.at(i));
        const auto it          = idToChannel.constFind(deviceId);
        if (it != idToChannel.constEnd() && !usedChannels.contains(it.value())) {
            usedChannels.insert(it.value());
            channelToDeviceIdx.insert(it.value(), i);
        } else {
            // 这是新插入的设备
            pendingIdx.append(i);
        }
    }

    // 匹配 剩余设备按通道号升序领空位
    int nextChannel = 1;
    for (int deviceIdx : pendingIdx) {
        while (nextChannel <= SettingsDraft::Channels && usedChannels.contains(nextChannel)) {
            ++nextChannel;
        }
        if (nextChannel > SettingsDraft::Channels) {
            break;
        }
        usedChannels.insert(nextChannel);
        channelToDeviceIdx.insert(nextChannel, deviceIdx);
    }

    // 组装结果
    QList<CameraInfo> res;
    res.reserve(SettingsDraft::Channels);

    for (int channelId = 1; channelId <= SettingsDraft::Channels; ++channelId) {
        CameraInfo camera;
        camera.setChannelId(channelId);

        const auto devIt = channelToDeviceIdx.constFind(channelId);
        if (devIt != channelToDeviceIdx.constEnd()) {
            const QCameraDevice& device = devices.at(devIt.value());
            camera.setDeviceId(deviceIdOf(device));
            camera.setCameraName(device.description());
        } else {
            // 该通道没有可用设备，用虚拟
            camera.setDeviceId(QString());
            camera.setCameraName("virtual camera");
        }

        // 用户改过名字的保留, 为空用设备描述
        const auto nameIt  = oldChannelNames.constFind(channelId);
        const bool hasName = nameIt != oldChannelNames.constEnd() && !nameIt.value().isEmpty();
        camera.setChannelName(hasName ? nameIt.value() : camera.getCameraName());
        res.append(camera);
    }

    draft->cameras = res;
    if (oldCameras.size() != res.size()) {
        return true;
    }
    for (int i = 0; i < res.size(); ++i) {
        if (!sameCamera(oldCameras.at(i), res.at(i))) {
            return true;
        }
    }
    return false;
}
