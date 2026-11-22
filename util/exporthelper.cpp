#include "exporthelper.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>

namespace {

/// 同名冲突时的最大探测次数，防止在异常目录（例如 FUSE 挂载返回假存在）里死循环
constexpr int kMaxNameAttempts = 10000;

/**
 * @brief 在目标目录内生成不冲突的目标路径
 * @return 可用路径；探测次数耗尽返回空串
 *
 * 约定加 _1、_2 后缀且绝不覆盖已有文件，避免导出动作毁掉 U 盘上的旧数据。
 */
QString uniqueTargetPath(const QString& targetDir, const QString& fileName)
{
    const QDir dir(targetDir);
    const QString first = dir.filePath(fileName);
    if (!QFile::exists(first)) {
        return first;
    }

    const QFileInfo info(fileName);
    const QString base = info.completeBaseName();
    const QString suffix = info.suffix();
    const QString tail = suffix.isEmpty() ? QString() : QStringLiteral(".") + suffix;
    for (int index = 1; index <= kMaxNameAttempts; ++index) {
        const QString candidate =
            dir.filePath(QStringLiteral("%1_%2%3").arg(base).arg(index).arg(tail));
        if (!QFile::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

} // namespace

bool isDirWritable(const QString& dir, QString* error)
{
    // 与 FileHelper::isDirWritable 逻辑相近，但不复用：测试目标只编译
    // exporthelper.cpp，不能额外拖入 filehelper.cpp 及其依赖链。
    const QFileInfo info(dir);
    if (!info.exists()) {
        if (error) {
            *error = QStringLiteral("导出路径不可用，请重新选择：目录不存在");
        }
        return false;
    }
    if (!info.isDir()) {
        if (error) {
            *error = QStringLiteral("导出路径不可用，请重新选择：不是目录");
        }
        return false;
    }

    // 模板末尾的 XXXXXX 会被替换成随机串，autoRemove 保证探测失败也不留垃圾文件
    QTemporaryFile probe(QDir(dir).filePath(QStringLiteral(".smart_monitor_export_XXXXXX")));
    probe.setAutoRemove(true);
    if (!probe.open()) {
        if (error) {
            *error = QStringLiteral("导出路径不可用，请重新选择：%1").arg(probe.errorString());
        }
        return false;
    }
    if (probe.write("x") != 1) {
        if (error) {
            *error = QStringLiteral("导出路径不可用，请重新选择：%1").arg(probe.errorString());
        }
        return false;
    }
    return true;
}

ExportReport exportFiles(const QStringList& sourcePaths,
                         const QString& targetDir,
                         std::function<void(int done, int total)> onProgress)
{
    ExportReport report;
    const int total = sourcePaths.size();

    QString error;
    if (!isDirWritable(targetDir, &error)) {
        // 目录不可写时逐项复制必然全失败，直接整批判定并走完进度：
        // 一来省掉 N 次无意义的 QFile::copy，二来界面能立刻拿到明确结论。
        for (const QString& source : sourcePaths) {
            const QString name = QFileInfo(source).fileName();
            report.failedFiles.append(name.isEmpty() ? source : name);
        }
        for (int done = 1; done <= total; ++done) {
            if (onProgress) {
                onProgress(done, total);
            }
        }
        return report;
    }

    int done = 0;
    for (const QString& source : sourcePaths) {
        const QFileInfo sourceInfo(source);
        const QString displayName =
            sourceInfo.fileName().isEmpty() ? source : sourceInfo.fileName();

        if (!sourceInfo.exists() || !sourceInfo.isFile()) {
            // 源文件在导出前被删除/移动：记录后继续，不影响其余文件
            report.failedFiles.append(displayName);
        } else {
            const QString targetPath = uniqueTargetPath(targetDir, sourceInfo.fileName());
            if (targetPath.isEmpty()) {
                report.failedFiles.append(displayName);
            } else if (!QFile::copy(source, targetPath)) {
                // 磁盘满、目标被占用、无权限等由 copy 返回失败，统一计入失败项
                report.failedFiles.append(displayName);
            } else {
                ++report.successCount;
                report.exportedPaths.append(targetPath);
            }
        }

        ++done;
        if (onProgress) {
            onProgress(done, total);
        }
    }
    return report;
}
