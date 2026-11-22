#include "../util/usbdetector.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <gtest/gtest.h>

// 设备名归一化与 removable 标志读取是 USB 检测的全部硬件相关逻辑，
// 用临时目录伪造 sysfs，可在无 U 盘接入的 CI 环境里稳定验证。

namespace {

bool writeFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    return file.write(content) == content.size();
}

/// 伪造 <sysfsRoot>/<disk>/removable
bool writeRemovableFlag(const QString& sysfsRoot, const QString& disk, const QByteArray& content)
{
    const QDir root(sysfsRoot);
    if (!root.mkpath(disk)) {
        return false;
    }
    return writeFile(root.filePath(disk + QStringLiteral("/removable")), content);
}

} // namespace

TEST(SysfsDiskNameTest, SdPartition)
{
    EXPECT_EQ(sysfsDiskName(QStringLiteral("/dev/sdb1")), QStringLiteral("sdb"));
}

TEST(SysfsDiskNameTest, NvmePartition)
{
    EXPECT_EQ(sysfsDiskName(QStringLiteral("/dev/nvme0n1p1")), QStringLiteral("nvme0n1"));
}

TEST(SysfsDiskNameTest, MmcblkPartition)
{
    EXPECT_EQ(sysfsDiskName(QStringLiteral("/dev/mmcblk0p1")), QStringLiteral("mmcblk0"));
}

TEST(SysfsDiskNameTest, WholeDiskKeepsName)
{
    EXPECT_EQ(sysfsDiskName(QStringLiteral("/dev/sda")), QStringLiteral("sda"));
    // 不带分区号的 NVMe 整盘不能被削成 nvme0n
    EXPECT_EQ(sysfsDiskName(QStringLiteral("/dev/nvme0n1")), QStringLiteral("nvme0n1"));
}

TEST(SysfsDiskNameTest, RejectsInvalidPaths)
{
    EXPECT_TRUE(sysfsDiskName(QString()).isEmpty());
    EXPECT_TRUE(sysfsDiskName(QStringLiteral("/dev/")).isEmpty());
    // 缺少 /dev/ 前缀
    EXPECT_TRUE(sysfsDiskName(QStringLiteral("sdb1")).isEmpty());
    // 逻辑卷/别名路径无法映射到 /sys/block
    EXPECT_TRUE(sysfsDiskName(QStringLiteral("/dev/mapper/vg-root")).isEmpty());
    EXPECT_TRUE(sysfsDiskName(QStringLiteral("/dev/disk/by-id/usb-disk")).isEmpty());
}

TEST(ReadRemovableFlagTest, FlagOneMeansRemovable)
{
    QTemporaryDir sysfs;
    ASSERT_TRUE(sysfs.isValid());
    ASSERT_TRUE(writeRemovableFlag(sysfs.path(), QStringLiteral("sdb"), "1\n"));

    EXPECT_TRUE(readRemovableFlag(sysfs.path(), QStringLiteral("/dev/sdb1")));
}

TEST(ReadRemovableFlagTest, FlagZeroMeansFixed)
{
    QTemporaryDir sysfs;
    ASSERT_TRUE(sysfs.isValid());
    ASSERT_TRUE(writeRemovableFlag(sysfs.path(), QStringLiteral("sdb"), "0\n"));

    EXPECT_FALSE(readRemovableFlag(sysfs.path(), QStringLiteral("/dev/sdb1")));
}

TEST(ReadRemovableFlagTest, MissingFlagFileReturnsFalse)
{
    QTemporaryDir sysfs;
    ASSERT_TRUE(sysfs.isValid());
    // 只有目录没有 removable 文件，模拟虚拟设备
    ASSERT_TRUE(QDir(sysfs.path()).mkpath(QStringLiteral("nvme0n1")));

    EXPECT_FALSE(readRemovableFlag(sysfs.path(), QStringLiteral("/dev/nvme0n1p1")));
}

TEST(ReadRemovableFlagTest, InvalidDevicePathReturnsFalse)
{
    QTemporaryDir sysfs;
    ASSERT_TRUE(sysfs.isValid());

    EXPECT_FALSE(readRemovableFlag(sysfs.path(), QStringLiteral("/dev/mapper/vg-root")));
}
