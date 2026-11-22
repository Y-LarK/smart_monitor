#include "usbdetector.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QStorageInfo>
#include <QTimer>

namespace {

// nvme / mmcblk 的设备名本身带数字，分区后缀是 pN，不能像 sdX 那样直接砍尾部数字，
// 否则 nvme0n1 会被削成 nvme0n，指向不存在的 sysfs 目录。
const QRegularExpression kNvmePartition(QStringLiteral("^(nvme\\d+n\\d+)(?:p\\d+)?$"));
const QRegularExpression kMmcPartition(QStringLiteral("^(mmcblk\\d+)(?:p\\d+)?$"));
const QRegularExpression kTrailingDigits(QStringLiteral("\\d+$"));

} // namespace

QString sysfsDiskName(const QString& devicePath)
{
    const QString prefix = QStringLiteral("/dev/");
    if (!devicePath.startsWith(prefix) || devicePath.size() == prefix.size()) {
        return {};
    }

    const QString name = devicePath.mid(prefix.size());
    // /dev/mapper/xxx、/dev/disk/by-id/... 不是物理块设备，无法映射到 /sys/block
    if (name.contains(QLatin1Char('/'))) {
        return {};
    }

    QRegularExpressionMatch match = kNvmePartition.match(name);
    if (match.hasMatch()) {
        return match.captured(1);
    }
    match = kMmcPartition.match(name);
    if (match.hasMatch()) {
        return match.captured(1);
    }

    // sdX / vdX / hdX 的分区号直接拼在设备名后，去掉尾部数字即可；
    // 不带分区号的整盘（sda）没有尾部数字，保持不变。
    QString disk = name;
    disk.remove(kTrailingDigits);
    return disk;
}

bool readRemovableFlag(const QString& sysfsRoot, const QString& devicePath)
{
    const QString disk = sysfsDiskName(devicePath);
    if (disk.isEmpty()) {
        return false;
    }

    // 文件缺失（虚拟设备、蓝牙设备、已拔出等）或读取失败一律按不可移动处理，
    // 宁可漏报也不把固定磁盘当成导出目标。
    QFile flag(QDir(sysfsRoot).filePath(disk + QStringLiteral("/removable")));
    if (!flag.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false;
    }
    return flag.readAll().trimmed() == QByteArrayLiteral("1");
}

UsbDetector::UsbDetector(QObject* parent) : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(2000);
    connect(m_timer, &QTimer::timeout, this, &UsbDetector::poll);
}

void UsbDetector::start(int intervalMs)
{
    if (intervalMs > 0) {
        m_timer->setInterval(intervalMs);
    }
    if (!m_timer->isActive()) {
        m_timer->start();
    }
    // 立即查一次，避免界面在第一个轮询周期内空等
    poll();
}

void UsbDetector::stop()
{
    m_timer->stop();
}

bool UsbDetector::hasUsb() const
{
    return m_present;
}

QStringList UsbDetector::removableRoots() const
{
    return m_roots;
}

void UsbDetector::poll()
{
    QStringList roots;
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo& volume : volumes) {
        if (!volume.isValid() || !volume.isReady()) {
            continue;
        }
        // Qt6 的 QStorageInfo::device() 返回 QByteArray，按本地文件名编码转换；
        // 设备路径为 ASCII，fromLocal8Bit 与系统实际命名保持一致。
        const QString device = QString::fromLocal8Bit(volume.device());
        // device 为 /dev/ 开头才可能是可挂载块设备；
        // 网络盘、overlay、tmpfs 等在这里被排除。
        if (!device.startsWith(QStringLiteral("/dev/"))) {
            continue;
        }
        if (!readRemovableFlag(QStringLiteral("/sys"), device)) {
            continue;
        }

        const QString root = volume.rootPath();
        if (!root.isEmpty() && !roots.contains(root)) {
            roots.append(root);
        }
    }
    // QStorageInfo 的返回顺序不保证稳定，排序后才能用 QStringList 直接比较集合。
    roots.sort();

    const bool present = !roots.isEmpty();
    // 首轮没有基准，必须发一次初始状态；之后只在状态或挂载点集合变化时发，
    // 否则每 2 秒刷同一条信号，会让界面反复重启导出流程。
    if (!m_hasEmitted || present != m_present || roots != m_roots) {
        m_present    = present;
        m_roots      = roots;
        m_hasEmitted = true;
        emit usbChanged(m_present, m_roots);
    }
}
