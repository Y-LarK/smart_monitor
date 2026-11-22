#include "diskalertcontroller.h"
#include "../model/exceptionlogrepository.h"
#include "settingscontroller.h"

#include <QFileInfo>
#include <QObject>
#include <QStorageInfo>
#include <QTimer>
#include <qtmetamacros.h>
#include <qtypes.h>

DiskAlertController::DiskAlertController(const SettingsController& settings, QObject* parent)
    : QObject(parent), m_settings(settings)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(kCheckIntervalMs);
    connect(m_timer, &QTimer::timeout, this, &DiskAlertController::checkNow);
}

DiskAlertController::~DiskAlertController() = default;

void DiskAlertController::start()
{
    if (!m_timer->isActive()) {
        m_timer->start();
    }
    checkNow();
}

bool DiskAlertController::queryRemainingPercent(const QString& path, int* remainingPercent)
{
    if (remainingPercent == nullptr) {
        return false;
    }

    // 目录可能暂时不可用（SATA 盘未挂载 / 被拔掉），上溯到最近的已存在目录，
    // 至少能判断它所在分区的剩余空间，而不是直接放弃检测
    QFileInfo probe(path);
    while (!probe.exists()) {
        const QString parent = probe.absolutePath();
        if (parent.isEmpty() || parent == probe.absolutePath()) {
            break;
        }
        probe.setFile(parent);
    }

    if (!probe.exists()) {
        return false;
    }

    QStorageInfo storage(probe.absoluteFilePath());
    storage.refresh();

    const qint64 total     = storage.bytesTotal();
    const qint64 available = storage.bytesAvailable();
    if (!storage.isValid() || !storage.isReady() || total <= 0 || available < 0) {
        return false;
    }

    // 截断向下取整
    *remainingPercent = static_cast<int>(available * 100 / total);
    return true;
}

void DiskAlertController::checkNow()
{
    int remainingPercent = 0;
    if (!queryRemainingPercent(m_settings.filePath(), &remainingPercent)) {
        // 无法判断时保持原状态
        qWarning() << "磁盘空间检测失败，存储路径:" << m_settings.filePath();
        return;
    }

    if (remainingPercent < kLowThresholdPercent) {
        if (m_alerting) {
            return;
        }

        m_alerting = true;
        emit diskLow(remainingPercent);

        // 一次告警只记一条，百分比继续下降不重复刷库
        const QString message = QStringLiteral("视频存储盘剩余空间不足：%1（剩余 %2%）")
                                    .arg(m_settings.filePath())
                                    .arg(remainingPercent);
        QString error;
        if (!ExceptionLogRepository::insert(QStringLiteral("disk_low"), message, &error)) {
            qWarning() << "磁盘告警日志写入失败:" << error;
        }
        return;
    }

    if (m_alerting) {
        m_alerting = false;
        emit diskRecovered();
    }
}
