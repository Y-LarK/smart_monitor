#ifndef FILEHELPER_H
#define FILEHELPER_H

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QTemporaryFile>

namespace FileHelper {

/**
 * @brief  探测目录是否能创建文件
 * @param dirPath 目标路径
 * @param reason 失败原因，可忽略
 * @return true 为可以创建
 */
bool isDirWritable(const QString& dirPath, QString* reason = nullptr);

}; // namespace FileHelper

#endif // FILEHELPER_H
