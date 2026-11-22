#include "filehelper.h"

/**
 * @brief  探测目录是否能创建文件
 * @param dirPath 目标路径
 * @param reason 失败原因，可忽略
 * @return true 为可以创建
 */
bool FileHelper::isDirWritable(const QString& dirPath, QString* reason)
{
    // 探测目录是否能创建文件
    const QFileInfo info(dirPath);
    if (!info.exists()) {
        if (reason)
            *reason = QString("路径不存在：%1").arg(dirPath);
        return false;
    }
    if (!info.isDir()) {
        if (reason)
            *reason = QString("不是目录：%1").arg(dirPath);
        return false;
    }

    // XXXXXX 位于模板末尾，由 T File 替换随机串
    QTemporaryFile probe(QDir(dirPath).filePath(".smart_monitor_probe_XXXXXX"));
    probe.setAutoRemove(true);
    if (!probe.open()) {
        if (reason)
            *reason = probe.errorString();
        return false;
    }

    // open成功说明目录能建,写1字节测试
    if (probe.write("x") != 1) {
        if (reason)
            *reason = probe.errorString();
        return false;
    }
    return true;
}
