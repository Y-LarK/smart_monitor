#include "applogger.h"

#include "operationlogrepository.h"

#include <QCoreApplication>
#include <QThread>
#include <QString>

namespace {

/// operation_log.action 是 VARCHAR(128)，按码点截断而不是按字节
constexpr std::size_t kMaxActionChars = 128;

/// 主线程判断：写库必须在有事件循环且持有 DbConn 的线程上执行
bool isMainThread()
{
    const QCoreApplication* app = QCoreApplication::instance();
    return app == nullptr || QThread::currentThread() == app->thread();
}

} // namespace

AppLogger& AppLogger::instance()
{
    // 函数内静态变量初始化是线程安全的
    static AppLogger s_instance;
    return s_instance;
}

AppLogger::AppLogger(QObject* parent) : QObject(parent)
{
}

void AppLogger::configure(const QString& filePath)
{
    m_logger.configureFile(filePath.toStdString());
}

void AppLogger::setUserIdProvider(std::function<int()> provider)
{
    m_userIdProvider = std::move(provider);
}

void AppLogger::logOperation(const QString& action)
{
    // 表字段按字符计长度，std::string 按字节，交给 truncateUtf8 按码点处理
    const QString text =
        QString::fromStdString(logfmt::truncateUtf8(action.toStdString(), kMaxActionChars));

    m_logger.log(logcore::Level::Info, std::string("operation"), text.toStdString());

    if (!isMainThread()) {
        // 主线程可能正在退出，qApp 仍存活到进程结束，用它做投递上下文
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [this, text] {
                const int userId = currentUserId();
                if (userId > 0) {
                    insertOperation(userId, text);
                }
            },
            Qt::QueuedConnection);
        return;
    }

    const int userId = currentUserId();
    if (userId > 0) {
        insertOperation(userId, text);
    }
}

void AppLogger::logEvent(qint64 eventId, int channelId, const QString& eventType, int imageCount,
                         const QString& videoPath, const QDateTime& triggerTime)
{
    // 文件日志的目标就是脱离数据库排查，时间与通道必须自带，不能只给事件ID
    const QString text =
        QStringLiteral("事件ID=%1 触发时间=%2 通道=%3 类型=%4 图片=%5 视频=%6")
            .arg(eventId)
            .arg(triggerTime.isValid()
                     ? triggerTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                     : QStringLiteral("-"))
            .arg(channelId)
            .arg(eventType)
            .arg(imageCount)
            .arg(videoPath.isEmpty() ? QStringLiteral("-") : videoPath);
    m_logger.log(logcore::Level::Info, std::string("abnormal"), text.toStdString());
}

void AppLogger::logMessage(logcore::Level level, const QString& category, const QString& message)
{
    m_logger.log(level, category.toStdString(), message.toStdString());
}

void AppLogger::shutdown()
{
    m_logger.shutdown();
}

int AppLogger::currentUserId() const
{
    return m_userIdProvider ? m_userIdProvider() : 0;
}

void AppLogger::insertOperation(int userId, const QString& action)
{
    QString error;
    if (!OperationLogRepository::insert(userId, action, &error)) {
        // 业务动作已经完成，日志入库失败只能留痕，不能反过来把操作报告成失败
        m_logger.log(logcore::Level::Warn, std::string("operation"),
                     QStringLiteral("操作日志入库失败：%1（%2）").arg(error, action).toStdString());
    }
}
