#ifndef STYLEHELPER_H
#define STYLEHELPER_H

#include <QObject>
#include <QWidget>
class StyleHelper
{
public:
    /**
     * @brief  读取 QSS 并应用到目标 widget
     * @param filePath
     * @param widget
     * @return false 表示文件打开失败
     */
    static bool initQSS(const QString& filePath, QWidget* widget);
};

#endif // STYLEHELPER_H
