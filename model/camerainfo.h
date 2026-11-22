#ifndef CAMERAINFO_H
#define CAMERAINFO_H

#include <QObject>
class CameraInfo
{
public:
    CameraInfo();

    int getChannelId() const;
    void setChannelId(int channelId);

    QString getChannelName() const;
    void setChannelName(const QString& channelName);

    QString getCameraName() const;
    void setCameraName(const QString& cameraName);

    QString getDeviceId() const;
    void setDeviceId(const QString& deviceId);

private:
    int m_channelId = 0;
    QString m_channelName;
    QString m_cameraName;
    QString m_deviceId;
};

#endif // CAMERAINFO_H
