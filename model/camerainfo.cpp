#include "camerainfo.h"

CameraInfo::CameraInfo()
{
}

int CameraInfo::getChannelId() const
{
    return m_channelId;
}

void CameraInfo::setChannelId(int channelId)
{
    m_channelId = channelId;
}

QString CameraInfo::getChannelName() const
{
    return m_channelName;
}

void CameraInfo::setChannelName(const QString& channelName)
{
    m_channelName = channelName;
}

QString CameraInfo::getCameraName() const
{
    return m_cameraName;
}

void CameraInfo::setCameraName(const QString& cameraName)
{
    m_cameraName = cameraName;
}

QString CameraInfo::getDeviceId() const
{
    return m_deviceId;
}

void CameraInfo::setDeviceId(const QString& deviceId)
{
    m_deviceId = deviceId;
}
