#include "../util/logcore.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <unistd.h>

// 异步文件日志的可见结果只有两类：落盘内容与轮转文件。
// 每个用例用独立临时目录，避免状态串扰，也不污染仓库。

namespace {

class LogCoreTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // 同一进程内多次运行同名用例时目录会重复，先清掉再建
        static int sequence = 0;
        m_dir = std::filesystem::temp_directory_path() /
                ("sm_logcore_" + std::to_string(::getpid()) + "_" + std::to_string(++sequence));
        std::error_code ec;
        std::filesystem::remove_all(m_dir, ec);
        std::filesystem::create_directories(m_dir);
        m_path = m_dir / "app.log";
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(m_dir, ec);
    }

    static std::string readAll(const std::filesystem::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        std::ostringstream buffer;
        buffer << input.rdbuf();
        return buffer.str();
    }

    std::filesystem::path m_dir;
    std::filesystem::path m_path;
};

} // namespace

TEST_F(LogCoreTest, WritesFormattedLinesAfterFlush)
{
    logcore::Logger logger;
    logger.configureFile(m_path.string());
    logger.setMinimumLevel(logcore::Level::Debug);

    logger.log(logcore::Level::Info, "test", "普通消息");
    logger.logf(logcore::Level::Warn, "test", "计数", 42);
    logger.logf(logcore::Level::Error, "test", "错误码", 500);
    logger.flush();

    const std::string text = readAll(m_path);
    ASSERT_FALSE(text.empty());

    EXPECT_NE(text.find("[INFO ] [test]"), std::string::npos);
    EXPECT_NE(text.find("普通消息"), std::string::npos);
    EXPECT_NE(text.find("[WARN ] [test]"), std::string::npos);
    EXPECT_NE(text.find("\"计数\" 42"), std::string::npos);
    EXPECT_NE(text.find("[ERROR] [test]"), std::string::npos);
    EXPECT_NE(text.find("\"错误码\" 500"), std::string::npos);
    // 一条日志一行，flush 返回时三条都应已落盘
    EXPECT_EQ(std::count(text.begin(), text.end(), '\n'), 3);
}

TEST_F(LogCoreTest, EmptyCategoryIsRenderedAsDash)
{
    logcore::Logger logger;
    logger.configureFile(m_path.string());
    logger.log(logcore::Level::Info, "", "无分类");
    logger.flush();

    const std::string text = readAll(m_path);
    EXPECT_NE(text.find("[-]"), std::string::npos);
}

TEST_F(LogCoreTest, MinimumLevelFiltersLowerLevels)
{
    logcore::Logger logger;
    logger.configureFile(m_path.string());
    logger.setMinimumLevel(logcore::Level::Warn);

    logger.log(logcore::Level::Debug, "test", "不应出现-Debug");
    logger.log(logcore::Level::Info, "test", "不应出现-Info");
    logger.log(logcore::Level::Warn, "test", "应出现-Warn");
    logger.flush();

    const std::string text = readAll(m_path);
    EXPECT_EQ(text.find("不应出现"), std::string::npos);
    EXPECT_NE(text.find("应出现-Warn"), std::string::npos);
    EXPECT_EQ(logger.droppedCount(), 0u);
}

TEST_F(LogCoreTest, RotatesIntoBackupFileWhenExceedingMaxBytes)
{
    constexpr std::size_t kMaxBytes = 250;

    logcore::Logger logger;
    logger.configureFile(m_path.string(), kMaxBytes);
    for (int i = 0; i < 12; ++i) {
        logger.logf(logcore::Level::Info, "rotate", "padding padding padding", i);
        // 等 worker 写完这一条，轮转判断读到的文件大小才是最新的
        logger.flush();
    }

    const std::filesystem::path backup = std::filesystem::path(m_path.string() + ".1");
    EXPECT_TRUE(std::filesystem::exists(m_path));
    EXPECT_TRUE(std::filesystem::exists(backup));
    EXPECT_LE(std::filesystem::file_size(m_path), kMaxBytes);
    EXPECT_FALSE(readAll(backup).empty());
}

TEST_F(LogCoreTest, ShutdownIsIdempotentAndFlushesPending)
{
    logcore::Logger logger;
    logger.configureFile(m_path.string());
    logger.log(logcore::Level::Info, "test", "shutdown 前");
    logger.shutdown();
    // 重复调用不应崩溃或重复 join
    logger.shutdown();

    const std::string text = readAll(m_path);
    EXPECT_NE(text.find("shutdown 前"), std::string::npos);
}
