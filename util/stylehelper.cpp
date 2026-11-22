#include "stylehelper.h"

#include <QDebug>
#include <QFile>
#include <QObject>
#include <QtLogging>
#include <qlogging.h>

bool StyleHelper::initQSS(const QString& filePath, QWidget* widget)
{
    if (widget == nullptr) {
        qWarning() << "目标控件为空指针";
        return false;
    }

    QFile file(filePath);
    if (!file.open(QFile::ReadOnly)) {
        qWarning() << "无法打开 QSS 文件" << filePath;
        return false;
    }

    widget->setStyleSheet(file.readAll());
    return true;
}
