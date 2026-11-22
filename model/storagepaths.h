#ifndef STORAGEPATHS_H
#define STORAGEPATHS_H

#include <QString>

/**
 * @class StoragePaths
 * @brief 存储根目录下的子目录布局
 * @note
 * config.json 里的 file_path 存的是「基础存储路径」（用户选的目录），
 * 程序内部派生两个子目录：
 *   <base>/videos   正常录像与侦测录像
 *   <base>/pictures 特征图片，其下再分「手动」/「异常」
 * 所有派生规则集中在这里，避免各层各自拼路径导致不一致。
 */
namespace StoragePaths {

/// 子目录名，界面提示与启动自检共用
inline constexpr const char* kVideoDirName   = "videos";
inline constexpr const char* kPictureDirName = "pictures";
inline constexpr const char* kManualDirName  = "手动";
inline constexpr const char* kAbnormalDirName = "异常";
inline constexpr const char* kLogDirName     = "logs";

/**
 * @brief <base>/videos
 * @param base 基础存储路径，为空时返回空串
 */
QString videoDir(const QString& base);

/**
 * @brief <base>/logs
 * @param base 基础存储路径，为空时返回空串
 * @note 运行日志不参与启动自检的目录布局，文件写入时会自动创建
 */
QString logDir(const QString& base);

/**
 * @brief <base>/pictures
 * @param base
 */
QString pictureDir(const QString& base);

/**
 * @brief <base>/pictures/手动
 * @param base
 */
QString manualPictureDir(const QString& base);

/**
 * @brief <base>/pictures/异常
 * @param base
 */
QString abnormalPictureDir(const QString& base);

/**
 * @brief 建立 base 下的 videos、pictures、pictures/手动、pictures/异常
 * @param base
 * @param error 失败原因，含具体目录名
 * @return 全部建成返回 true
 */
bool ensureLayout(const QString& base, QString* error = nullptr);

/**
 * @brief 旧配置迁移：末级目录名是 videos / pictures 时上溯一级
 * 早期版本把 file_path 直接当录像目录用，用户可能选了 .../videos。
 * 若按新规则派生会得到 .../videos/videos，故载入时先规范化。
 * @param path 配置里的原始路径
 * @return 规范化后的基础路径；无需迁移时原样返回
 */
QString normalizeLegacyBase(const QString& path);

} // namespace StoragePaths

#endif // STORAGEPATHS_H
