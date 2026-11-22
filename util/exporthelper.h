#ifndef EXPORTHELPER_H
#define EXPORTHELPER_H

#include <QString>
#include <QStringList>

#include <functional>

/**
 * @struct ExportReport
 * @brief 批量导出的结果汇总，界面据此展示成功/失败数量与失败文件名
 */
struct ExportReport
{
    int successCount = 0;
    QStringList failedFiles;   ///< 失败项文件名（非完整路径）
    QStringList exportedPaths; ///< 实际写出的目标路径
};

/**
 * @brief  检测目录是否可写
 * @param dir 目标目录
 * @param error 失败原因，可直接展示；可传 nullptr
 * @return 可写返回 true
 *
 * 实现为在目录内创建并删除一个临时文件：access() 只看权限位，
 * 无法发现只读挂载、配额耗尽等实际情况。
 */
bool isDirWritable(const QString& dir, QString* error = nullptr);

/**
 * @brief  批量导出文件到目标目录
 * @param sourcePaths 源文件路径列表
 * @param targetDir 目标目录（须已存在且可写）
 * @param onProgress 进度回调，参数为已处理数与总数；可为 nullptr
 * @return 导出结果汇总
 *
 * 单个文件失败不中断整批：缺失/复制失败的文件记入 failedFiles 后继续，
 * 这样用户一次导出能看到全部失败项，而不是修一个再导一次。
 */
ExportReport exportFiles(const QStringList& sourcePaths,
                         const QString& targetDir,
                         std::function<void(int done, int total)> onProgress = nullptr);

#endif // EXPORTHELPER_H
