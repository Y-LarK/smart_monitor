#ifndef USBDETECTOR_H
#define USBDETECTOR_H

#include <QObject>
#include <QString>
#include <QStringList>

class QTimer;

/**
 * @brief  从 /dev 设备路径归一化出内核块设备名
 * @param devicePath 形如 /dev/sdb1、/dev/nvme0n1p1 的设备路径
 * @return 块设备名（sdb / nvme0n1 / mmcblk0 / sda）；非法路径返回空串
 *
 * 抽出为自由函数是为了能在不接触真实硬件的情况下单测 sysfs 命名规则。
 */
QString sysfsDiskName(const QString& devicePath);

/**
 * @brief  读取 <sysfsRoot>/<disk>/removable，内容为 "1" 视为可移动设备
 * @param sysfsRoot sysfs 根目录（正式运行为 /sys，测试可传临时目录）
 * @param devicePath 设备路径，用于推导块设备名
 * @return 可移动返回 true；文件缺失、读取失败或内容非 "1" 返回 false
 */
bool readRemovableFlag(const QString& sysfsRoot, const QString& devicePath);

/**
 * @class UsbDetector
 * @brief 轮询 QStorageInfo 检测 USB 可移动存储
 *
 * 只做轮询而不监听 udev：需求只要求「检测到 USB 后可导出」，
 * 2 秒一次 QStorageInfo 查询开销可忽略，且免去额外依赖与权限要求。
 */
class UsbDetector : public QObject
{
    Q_OBJECT

public:
    explicit UsbDetector(QObject* parent = nullptr);

    /// 启动轮询；intervalMs <= 0 时沿用当前间隔
    void start(int intervalMs = 2000);
    void stop();

    bool hasUsb() const;
    QStringList removableRoots() const; ///< 当前可移动卷挂载点

signals:
    /// 仅在可用状态或挂载点集合变化时发出（首轮轮询除外）
    void usbChanged(bool present, const QStringList& roots);

private:
    void poll();

    QTimer* m_timer = nullptr;
    bool m_present  = false;
    QStringList m_roots;
    bool m_hasEmitted = false; ///< 首轮无基准，必须发一次初始状态
};

#endif // USBDETECTOR_H
