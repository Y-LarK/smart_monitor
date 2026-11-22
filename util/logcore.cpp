#include "logcore.h"
#include "logfmt.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <functional>
#include <mutex>
#include <sstream>
#include <system_error>
#include <thread>
#include <utility>

namespace logcore {
namespace {

constexpr std::size_t kMaxQueueSize = 4096;

std::string formatTimeStamp(TimePoint tp)
{
    const auto totalMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch());
    const auto msPart    = totalMs % 1000;
    const std::time_t tt = TimePoint::clock::to_time_t(tp);

    // localtime 返回静态缓冲，多线程会互相覆盖；用可重入版本
    // MSVC / MinGW 提供参数顺序相反的 localtime_s，POSIX 用 localtime_r
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &tt);
#else
    localtime_r(&tt, &local);
#endif

    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d %H:%M:%S") << '.' << std::setfill('0') << std::setw(3)
        << msPart.count();
    return out.str();
}

std::string currentThreadTag()
{
    const std::size_t id = std::hash<std::thread::id>{}(std::this_thread::get_id());
    std::ostringstream out;
    out << 't' << std::hex << id;
    return out.str();
}

} // namespace

// ---------------------------------------------------------------------------
// FileWriter
// ---------------------------------------------------------------------------
void FileWriter::configure(std::string path, std::size_t maxBytes)
{
    m_path     = std::move(path);
    m_maxBytes = maxBytes;
}

bool FileWriter::open()
{
    if (m_path.empty()) {
        return false;
    }

    std::error_code ec;
    const std::filesystem::path path(m_path);
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            std::fprintf(stderr, "日志目录创建失败：%s\n", parent.string().c_str());
            return false;
        }
    }

    m_file.open(m_path, std::ios::out | std::ios::app | std::ios::binary);
    return m_file.is_open();
}

void FileWriter::rollIfNeeded(std::size_t incomingBytes)
{
    if (!m_file.is_open() || m_maxBytes == 0) {
        return;
    }

    std::error_code ec;
    const auto size           = std::filesystem::file_size(m_path, ec);
    const std::size_t current = ec ? 0 : static_cast<std::size_t>(size);
    if (current + incomingBytes <= m_maxBytes)
        return;

    // 两文件轮转：xxx.log -> xxx.log.1（覆盖上一份）
    m_file.close();
    const std::string backup = m_path + ".1";
    std::filesystem::remove(backup, ec);
    std::filesystem::rename(m_path, backup, ec);
    if (ec) {
        std::fprintf(stderr, "日志轮转失败：%s\n", m_path.c_str());
    }
    static_cast<void>(open());
}

void FileWriter::write(const Record& record)
{
    if (!m_file.is_open() && !open()) {
        // 文件后端不可用时退回 stderr，至少不丢信息
        std::fprintf(stderr, "[%s] [%s] %s\n", logfmt::enumToString(record.level),
                     record.category.c_str(), record.message.c_str());
        return;
    }

    std::ostringstream line;
    line << '[' << formatTimeStamp(record.time) << "] [" << logfmt::enumToString(record.level)
         << "] [" << (record.category.empty() ? "-" : record.category) << "] [" << record.threadTag
         << "]" << record.message << "\n";

    const std::string text = line.str();
    // 先按「现有大小 + 本条大小」判断轮转，避免写完后文件才超限
    rollIfNeeded(text.size());
    m_file << text;

    // 错误级日志立即落盘：崩溃前最后几条往往就在缓冲里，丢了最难查；
    // 其余级别留给 flush()/close() 批量刷，避免 worker 每条都触发系统调用
    if (record.level == Level::Error) {
        m_file.flush();
    }
}

void FileWriter::flush()
{
    if (m_file.is_open()) {
        m_file.flush();
    }
}

void FileWriter::close()
{
    if (m_file.is_open()) {
        m_file.flush();
        m_file.close();
    }
}

// ---------------------------------------------------------------------------
// Logger
// ---------------------------------------------------------------------------
Logger::Logger() = default;

Logger::~Logger()
{
    shutdown();
}

void Logger::configureFile(std::string path, std::size_t maxBytes)
{
    std::lock_guard<std::mutex> lock(m_configMutex);
    m_path     = std::move(path);
    m_maxBytes = maxBytes;
    // 版本号只增不减：worker 靠它发现配置变化后重新打开文件
    m_configVersion.fetch_add(1, std::memory_order_release);
}

void Logger::setMinimumLevel(Level level)
{
    m_minimumLevel.store(level);
}

Level Logger::minimumLevel() const
{
    return m_minimumLevel.load();
}

void Logger::log(Level level, std::string category, std::string message)
{
    if (level < m_minimumLevel.load()) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        startLocked();

        if (m_queue.size() >= kMaxQueueSize) {
            ++m_dropped; // 队列满：丢日志也绝不阻塞业务线程
            return;
        }
        m_queue.push_back(Record{level, std::move(category), std::move(message), currentThreadTag(),
                                 std::chrono::system_clock::now()});
    }
    m_cond.notify_one();
}

void Logger::startLocked()
{
    if (m_started) {
        return;
    }
    m_started = true;
    // shutdown() 会把 m_stopping 置真；重新启动前必须复位，
    // 否则新 worker 看到停止标志会立刻退出，后续日志只入队不落盘
    m_stopping = false;
    m_worker   = std::thread([this] { workerLoop(); });
}

void Logger::flush()
{
    std::unique_lock<std::mutex> lock(m_mutex);
    if (!m_started)
        return;

    m_idle.wait(lock, [this] { return m_queue.empty() && !m_writing; });
}

void Logger::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_started) {
            return;
        }
        m_stopping = true;
    }
    m_cond.notify_all();

    if (m_worker.joinable()) {
        m_worker.join();
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    m_started = false;
}

std::size_t Logger::droppedCount() const
{
    return m_dropped.load();
}

void Logger::workerLoop()
{
    while (true) {
        Record record;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cond.wait(lock, [this] { return m_stopping || !m_queue.empty(); });
            if (m_stopping && m_queue.empty()) {
                break; // 停止时把队列排空再退出
            }
            record = std::move(m_queue.front());
            m_queue.pop_front();
            m_writing = true;
        }

        writeRecord(record);

        bool shouldNotifyIdle = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            // 只在队列排空时刷盘，逐条刷会让缓冲失去意义；
            // 且必须发生在 m_writing 置假之前：flush() 的等待谓词一旦成立，
            // 调用方就认为数据已经落到磁盘，这里不能只满足「队列空」这一半
            if (m_queue.empty()) {
                m_file.flush();
            }
            m_writing        = false;
            shouldNotifyIdle = m_queue.empty();
        }
        if (shouldNotifyIdle) {
            m_idle.notify_one();
        }
    }

    m_file.close();
}

void Logger::writeRecord(const Record& record)
{
    // 配置可能在运行期变化（启动早期先用兜底目录、拿到正式存储根后再重配），
    // 版本号一变就关掉旧文件并按新路径重开
    const std::uint64_t version = m_configVersion.load(std::memory_order_acquire);
    if (version != m_appliedVersion) {
        std::lock_guard<std::mutex> lock(m_configMutex);
        m_file.close();
        m_file.configure(m_path, m_maxBytes);
        m_appliedVersion = version;
    }
    m_file.write(record);
}

} // namespace logcore
