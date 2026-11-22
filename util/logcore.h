// ============================================================================
// logcore.h —— 通用异步文件日志
//
//  分级过滤、格式化、异步排队、写文件、大小轮转
//
// 线程模型：
//   任意线程 --log()--> [队列] --worker 线程--> FileWriter
//   log() 只入队，绝不阻塞调用方；队列满时丢日志并计数
// ============================================================================
#ifndef LOGCORE_H_
#define LOGCORE_H_

#include "logfmt.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>

namespace logcore {

enum class Level : std::uint8_t
{
    Debug = 0,
    Info  = 1,
    Warn  = 2,
    Error = 3
};

using TimePoint = std::chrono::system_clock::time_point;

/// 默认单文件上限 4 MB
inline constexpr std::size_t kDefaultMaxFileBytes = std::size_t{4} * 1024 * 1024;

/// 一条待落盘的日志
struct Record
{
    Level level = Level::Info;
    std::string category;
    std::string message;
    std::string threadTag;
    TimePoint time{};
};

/// 文件后端：只在 Logger 的 worker 线程里使用，不需要内部加锁
class FileWriter
{
public:
    FileWriter()                             = default;
    FileWriter(const FileWriter&)            = delete;
    FileWriter& operator=(const FileWriter&) = delete;

    void configure(std::string path, std::size_t maxBytes);
    void write(const Record& record);
    /// 把底层缓冲刷到磁盘，只在 worker 线程调用
    void flush();
    void close();

private:
    bool open();
    void rollIfNeeded(std::size_t incomingBytes);

    std::string m_path;
    std::size_t m_maxBytes = kDefaultMaxFileBytes;
    std::ofstream m_file;
};

class Logger
{
public:
    Logger();
    ~Logger();

    Logger(const Logger&)            = delete;
    Logger& operator=(const Logger&) = delete;

    /**
     * @brief 配置文件日志路径
     * @note 可在运行期重复调用：worker 会检测到配置版本变化并重新打开文件，
     *       因此「启动早期先写几条、拿到正式路径后再重配」也是安全的
     */
    void configureFile(std::string path, std::size_t maxBytes = kDefaultMaxFileBytes);
    void setMinimumLevel(Level level);
    Level minimumLevel() const;

    /// 任意线程可调
    void log(Level level, std::string category, std::string message);

    template <typename... Ts>
    void logf(Level level, std::string category, const Ts&... args)
    {
        static_assert(sizeof...(Ts) > 0, "logf 至少需要一个参数");
        static_assert((logfmt::is_loggable_v<Ts> && ...), "有参数不支持日志格式化");
        log(level, std::move(category), logfmt::formatFields(args...));
    }

    /// 等待队列排空
    void flush();

    /// 停止 worker 并关闭文件，可重复调用
    void shutdown();

    std::size_t droppedCount() const;

private:
    void startLocked();
    void workerLoop();
    void writeRecord(const Record& record);

    mutable std::mutex m_configMutex;
    std::string m_path;
    std::size_t m_maxBytes = kDefaultMaxFileBytes;
    /// 每次 configureFile 自增；worker 据此判断是否需要重新打开文件
    std::atomic<std::uint64_t> m_configVersion{0};
    std::atomic<Level> m_minimumLevel{Level::Info};

    mutable std::mutex m_mutex;
    std::condition_variable m_cond;
    std::condition_variable m_idle;
    std::deque<Record> m_queue;
    std::thread m_worker;
    bool m_started  = false;
    bool m_stopping = false;
    bool m_writing  = false;
    std::atomic<std::size_t> m_dropped{0};

    // worker 线程独占
    FileWriter m_file;
    std::uint64_t m_appliedVersion = 0; ///< 已应用到 FileWriter 的配置版本
};

}; // namespace logcore

// Level 的枚举名特化：让 logfmt::toLogString(Level) 直接可用
namespace logfmt {

template <>
struct enum_name<logcore::Level>
{
    static constexpr const char* get(logcore::Level value)
    {
        switch (value) {
        case logcore::Level::Debug:
            return "DEBUG";
        case logcore::Level::Info:
            return "INFO ";
        case logcore::Level::Warn:
            return "WARN ";
        case logcore::Level::Error:
            return "ERROR";
        }
        return "?";
    }
};

} // namespace logfmt

#endif // LOGCORE_H_
