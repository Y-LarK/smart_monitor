#include "abnormaleventrecord.h"

QString abnormalImageName(int channelId, const QDateTime& triggerTime, int index)
{
    return QStringLiteral("异常_通道%1_%2_%3.jpg")
        .arg(channelId)
        .arg(triggerTime.toString(QStringLiteral("yyyyMMddHHmmss")))
        .arg(index);
}
