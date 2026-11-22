#include "settingscontroller.h"

#include "../model/applogger.h"
#include "../model/settingsstore.h"
#include "../model/settingsvalidator.h"
#include "../model/storagepaths.h"
#include "../util/filehelper.h"

#include <algorithm>
#include <qlogging.h>

bool SettingsController::load()
{
    // 兜底快照：配置文件不存在或损坏时界面仍能按 Channels 行正常显示
    SettingsDraft loaded = SettingsDraft::makeDefault();

    const bool fileLoaded = SettingsStore::load(&loaded);

    // 旧配置把 file_path 直接当录像目录用，可能停在 .../videos 或 .../pictures；
    // 新规则会在其下再派生同名子目录，故载入时上溯一级并标记需要回写
    const QString normalizedBase = StoragePaths::normalizeLegacyBase(loaded.filePath);
    const bool baseMigrated      = normalizedBase != loaded.filePath;
    if (baseMigrated) {
        qInfo() << "存储路径按新规则规范化:" << loaded.filePath << "->" << normalizedBase;
        loaded.filePath = normalizedBase;
    }

    // 设备枚举必须无条件执行：首次启动没有配置时，靠它把真实设备填进通道
    // 设备枚举顺序可能变化，按 deviceId 还原通道
    const bool devicesChanged = SettingsStore::syncDevices(&loaded);
    const bool changed        = devicesChanged || baseMigrated;

    // 回写要求 fileLoaded：首次启动时保存路径尚未填写，此时落盘会留下空路径配置，
    // 下次启动 load 成功后会误判为"已配置"而跳过初次设置对话框
    if (fileLoaded && changed && !SettingsStore::save(loaded)) {
        qWarning() << "设备同步后配置回写失败";
    }

    // 已有配置的目录布局在这里补齐，升级后无需手动进设置页保存一次。
    // 失败不致命：启动自检会再验一次，并弹窗指明具体哪个目录
    if (fileLoaded && !loaded.filePath.isEmpty()) {
        QString layoutError;
        if (!StoragePaths::ensureLayout(loaded.filePath, &layoutError)) {
            qWarning() << "存储目录布局创建失败:" << layoutError;
        }
    }

    m_draft = loaded;
    return fileLoaded;
}

const SettingsDraft& SettingsController::draft() const
{
    return m_draft;
}

QString SettingsController::filePath() const
{
    return m_draft.filePath;
}

QList<FieldError> SettingsController::apply(const SettingsDraft& next)
{
    // 1. 纯规则校验：不摸磁盘，先挡住必然失败的输入
    QList<FieldError> errors = SettingsValidator::validate(next);
    if (!errors.isEmpty()) {
        return errors;
    }

    // 按channelId升序
    SettingsDraft normalized = next;
    std::sort(normalized.cameras.begin(), normalized.cameras.end(),
              [](const CameraInfo& lhs, const CameraInfo& rhs) {
                  return lhs.getChannelId() < rhs.getChannelId();
              });

    // 2. 目录布局与可写性：属于 I/O，只在规则通过后才做。
    //    先建 videos/pictures 子目录，再验根目录可写；子目录建不出来时
    //    错误文案已经带上具体目录名，比笼统的「无法写入」更好定位
    QString reason;
    if (!StoragePaths::ensureLayout(normalized.filePath, &reason)) {
        return {
            {SettingsField::FilePath, -1, QStringLiteral("存储目录初始化失败：%1").arg(reason)}};
    }
    if (!FileHelper::isDirWritable(normalized.filePath, &reason)) {
        return {{SettingsField::FilePath, -1, QStringLiteral("所选目录无法写入：%1").arg(reason)}};
    }

    // 3. 落盘先于改内存：失败时 m_draft 根本没动，不需要备份与回滚
    if (!SettingsStore::save(normalized)) {
        return {
            {SettingsField::FilePath, -1, QStringLiteral("配置保存失败，请检查程序目录写入权限")}};
    }

    m_draft = normalized;

    // 保存用例成功即记一条操作日志；初次设置时尚未登录，
    // AppLogger 只让它落在文件侧，不会因 user_id 为 0 而报错
    AppLogger::instance().logOperation(QStringLiteral("保存系统设置"));
    return {};
}
