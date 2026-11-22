#include "storagepaths.h"

#include <QDir>
#include <QFileInfo>

namespace StoragePaths
{

namespace
{
/// 拼接子目录，base 为空时返回空串而不是相对路径
QString join(const QString &base, const char *child)
{
    if (base.isEmpty())
    {
        return {};
    }
    return QDir(base).filePath(QString::fromUtf8(child));
}

/// 建目录并回填具体失败原因
bool makeDir(const QString &dir, QString *error)
{
    if (QDir().mkpath(dir))
    {
        return true;
    }
    if (error != nullptr)
    {
        *error = QStringLiteral("无法创建目录：%1").arg(dir);
    }
    return false;
}
} // namespace

QString videoDir(const QString &base)
{
    return join(base, kVideoDirName);
}

QString logDir(const QString &base)
{
    return join(base, kLogDirName);
}

QString pictureDir(const QString &base)
{
    return join(base, kPictureDirName);
}

QString manualPictureDir(const QString &base)
{
    if (base.isEmpty())
    {
        return {};
    }
    return QDir(pictureDir(base)).filePath(QString::fromUtf8(kManualDirName));
}

QString abnormalPictureDir(const QString &base)
{
    if (base.isEmpty())
    {
        return {};
    }
    return QDir(pictureDir(base)).filePath(QString::fromUtf8(kAbnormalDirName));
}

bool ensureLayout(const QString &base, QString *error)
{
    // 空路径不在这里判断：上层有「保存路径不能为空」的专门提示，
    // 这里只保证不把相对路径当成功
    if (base.trimmed().isEmpty())
    {
        if (error != nullptr)
        {
            *error = QStringLiteral("存储根目录为空");
        }
        return false;
    }

    if (!makeDir(videoDir(base), error))
    {
        return false;
    }
    if (!makeDir(pictureDir(base), error))
    {
        return false;
    }
    if (!makeDir(manualPictureDir(base), error))
    {
        return false;
    }
    return makeDir(abnormalPictureDir(base), error);
}

QString normalizeLegacyBase(const QString &path)
{
    if (path.isEmpty())
    {
        return path;
    }

    // 只认末级目录名恰好是 videos / pictures 的情况；其他目录一律视为基础路径，
    // 避免把用户自己起名的「my_videos」误判
    const QFileInfo info(path);
    const QString name = info.fileName();
    if (name != QString::fromUtf8(kVideoDirName) && name != QString::fromUtf8(kPictureDirName))
    {
        return path;
    }

    QString parent = info.absolutePath();
    // 上溯结果为文件系统根（/videos -> /）时不迁移：
    // 那样会把 recordings 写到 / ，既无意义又可能因无权限在自检阶段卡住启动
    if (parent.isEmpty() || parent == info.absoluteFilePath() || QDir(parent).isRoot())
    {
        return path;
    }
    return parent;
}

} // namespace StoragePaths
