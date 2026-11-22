#ifndef APPLOGGER_H
#define APPLOGGER_H

#include "../util/logcore.h"

#include <QDateTime>
#include <QObject>
#include <QString>
#include <functional>
#include <qtmetamacros.h>
#include <qtypes.h>

/**
 * @class AppLogger
 * @brief 本项目日志统一入口：异步写文件 + 同步写 operation_log
 *
 * 线程模型：
 *   文件侧交给 logcore::Logger 的 worker 线程，调用方只入队；
 *   数据库侧必须发生在主线程 —— DbConn 是单连接，跨线程使用会触发
 *   Qt 的连接告警甚至崩溃。非主线程调用 logOperation() 时，写库动作被
 *   排队回主线程执行，文件日志仍立即入队，因此既串行又不阻塞业务线程。
 *
 * 单例由 main 首次访问创建（主线程）。注意不要把它当 QObject 传给
 * 其他线程做父对象：它没有父对象，生命周期覆盖整个进程。
 */
class AppLogger : public QObject
{
    Q_OBJECT
public:
    static AppLogger& instance();

    /**
     * @brief 配置文件日志路径，启动时调用一次
     * @param filePath 完整文件路径，父目录不存在时自动创建
     * @note 必须在第一次写日志之前调用；未配置时文件日志退化为 stderr
     */
    void configure(const QString& filePath);

    /**
     * @brief 注入当前登录用户ID的读取函数
     * @param provider 返回 user_id，0 表示未登录
     * @note 与 ImageController 一致用函数注入而非持有 UserController：
     *       登录态运行期才变化，注入函数不会把两者生命周期绑死
     */
    void setUserIdProvider(std::function<int()> provider);

    /**
     * @brief 写一条操作日志：文件 + operation_log
     * @param action 操作内容，超长按 UTF-8 码点截断到表字段长度
     * @note 未登录时只写文件：表上 user_id 为非空外键，0 无法入库
     */
    void logOperation(const QString& action);

    /**
     * @brief 写一条异常事件日志（数据库记录由 AbnormalEventRepository 负责）
     * @param eventId     abnormal_event.event_id
     * @param channelId   触发通道
     * @param eventType   事件类型标识
     * @param imageCount  关联图片数量
     * @param videoPath   关联录像路径，空表示录制失败或尚未收尾
     * @param triggerTime 事件触发时间
     */
    void logEvent(qint64 eventId, int channelId, const QString& eventType, int imageCount,
                  const QString& videoPath, const QDateTime& triggerTime);

    /// 通用日志，只落文件
    void logMessage(logcore::Level level, const QString& category, const QString& message);

    /// 等待文件队列排空并关闭文件，进程退出前调用
    void shutdown();

private:
    explicit AppLogger(QObject* parent = nullptr);

    /// 未注入 provider 或未登录时返回 0
    int currentUserId() const;
    void insertOperation(int userId, const QString& action);

    logcore::Logger m_logger;
    std::function<int()> m_userIdProvider;
};

#endif // APPLOGGER_H
