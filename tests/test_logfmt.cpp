#include "../util/logcore.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

// logfmt 是纯标准库的格式化层，日志字段怎么落文本全靠它；
// 这里钉住数值/字符串/枚举的输出形态，以及按 UTF-8 码点截断的边界。

namespace {

// 省略号 U+2026 的 UTF-8 编码
constexpr std::string_view kEllipsis = "\xE2\x80\xA6";

struct CustomStringify
{
    std::string toString() const
    {
        return "custom";
    }
};

struct NotLoggable
{
};

static_assert(logfmt::is_loggable_v<int>);
static_assert(logfmt::is_loggable_v<double>);
static_assert(logfmt::is_loggable_v<bool>);
static_assert(logfmt::is_loggable_v<std::string>);
static_assert(logfmt::is_loggable_v<std::string_view>);
static_assert(logfmt::is_loggable_v<const char*>);
static_assert(logfmt::is_loggable_v<logcore::Level>);
static_assert(logfmt::is_loggable_v<CustomStringify>);
static_assert(!logfmt::is_loggable_v<NotLoggable>);
static_assert(!logfmt::is_loggable_v<std::vector<int>>);

} // namespace

// ---------------------------------------------------------------------------
// UTF-8 长度与截断
// ---------------------------------------------------------------------------
TEST(LogFmtUtf8Test, LengthCountsCodePoints)
{
    EXPECT_EQ(logfmt::utf8Length(""), 0u);
    EXPECT_EQ(logfmt::utf8Length("hello"), 5u);
    // 中文每字 3 字节，但只算 1 个字符
    EXPECT_EQ(logfmt::utf8Length("移动目标侦测"), 6u);
    // emoji 是 4 字节
    EXPECT_EQ(logfmt::utf8Length("\xF0\x9F\x98\x80"), 1u);
    EXPECT_EQ(logfmt::utf8Length("a\xE7\xA7\xBB\xF0\x9F\x98\x80"), 3u);
}

TEST(LogFmtUtf8Test, TruncateZeroCharsGivesEmpty)
{
    EXPECT_TRUE(logfmt::truncateUtf8("hello", 0).empty());
    EXPECT_TRUE(logfmt::truncateUtf8("移动目标侦测", 0).empty());
}

TEST(LogFmtUtf8Test, TruncateKeepsTextWhenNotTooLong)
{
    EXPECT_EQ(logfmt::truncateUtf8("hello", 10), "hello");
    // 正好等长时不应加省略号
    EXPECT_EQ(logfmt::truncateUtf8("hello", 5), "hello");
    EXPECT_EQ(logfmt::truncateUtf8("移动", 2), "移动");
    EXPECT_EQ(logfmt::truncateUtf8("", 3), "");
}

TEST(LogFmtUtf8Test, TruncateAsciiEndsWithEllipsis)
{
    const std::string result = logfmt::truncateUtf8("hello", 3);
    EXPECT_EQ(result, "he" + std::string(kEllipsis));
    EXPECT_EQ(logfmt::utf8Length(result), 3u);
}

TEST(LogFmtUtf8Test, TruncateChineseKeepsCodePointBoundary)
{
    const std::string result = logfmt::truncateUtf8("移动目标侦测", 4);
    EXPECT_EQ(result, "移动目" + std::string(kEllipsis));
    // 总字符数必须等于 maxChars，且不能把半个汉字切出来
    EXPECT_EQ(logfmt::utf8Length(result), 4u);
}

TEST(LogFmtUtf8Test, TruncateEmojiKeepsFourByteSequence)
{
    const std::string text = "\xF0\x9F\x98\x80\xF0\x9F\x98\x80\xF0\x9F\x98\x80";
    const std::string result = logfmt::truncateUtf8(text, 2);
    EXPECT_EQ(result, "\xF0\x9F\x98\x80" + std::string(kEllipsis));
    EXPECT_EQ(logfmt::utf8Length(result), 2u);
}

TEST(LogFmtUtf8Test, TruncateToSingleCharIsOnlyEllipsis)
{
    const std::string result = logfmt::truncateUtf8("hello", 1);
    EXPECT_EQ(result, std::string(kEllipsis));
    EXPECT_EQ(logfmt::utf8Length(result), 1u);
}

// ---------------------------------------------------------------------------
// toLogString / formatFields
// ---------------------------------------------------------------------------
TEST(LogFmtValueTest, IntegersAndBool)
{
    EXPECT_EQ(logfmt::toLogString(42), "42");
    EXPECT_EQ(logfmt::toLogString(-7), "-7");
    EXPECT_EQ(logfmt::toLogString(7u), "7");
    EXPECT_EQ(logfmt::toLogString(true), "true");
    EXPECT_EQ(logfmt::toLogString(false), "false");
}

TEST(LogFmtValueTest, FloatingPoint)
{
    EXPECT_EQ(logfmt::toLogString(1.5), "1.5");
    // defaultfloat 去掉无意义的小数位
    EXPECT_EQ(logfmt::toLogString(1.0), "1");
    EXPECT_EQ(logfmt::toLogString(0.25f), "0.25");
}

TEST(LogFmtValueTest, CharIsNotQuoted)
{
    EXPECT_EQ(logfmt::toLogString('A'), "A");
}

TEST(LogFmtValueTest, StringsAreQuoted)
{
    EXPECT_EQ(logfmt::toLogString(std::string("abc")), "\"abc\"");
    EXPECT_EQ(logfmt::toLogString(std::string_view("abc")), "\"abc\"");
    EXPECT_EQ(logfmt::toLogString("abc"), "\"abc\"");
}

TEST(LogFmtValueTest, NullCStringBecomesNullptr)
{
    const char* nullText = nullptr;
    EXPECT_EQ(logfmt::toLogString(nullText), "nullptr");
}

TEST(LogFmtValueTest, EnumUsesSpecialization)
{
    // logcore.h 为 Level 提供了 enum_name 特化，INFO/WARN 带尾空格用于对齐
    EXPECT_EQ(logfmt::toLogString(logcore::Level::Debug), "DEBUG");
    EXPECT_EQ(logfmt::toLogString(logcore::Level::Info), "INFO ");
    EXPECT_EQ(logfmt::toLogString(logcore::Level::Warn), "WARN ");
    EXPECT_EQ(logfmt::toLogString(logcore::Level::Error), "ERROR");
}

TEST(LogFmtValueTest, CustomToStringIsNotQuoted)
{
    EXPECT_EQ(logfmt::toLogString(CustomStringify{}), "custom");
}

TEST(LogFmtValueTest, FormatFieldsJoinsWithSpace)
{
    EXPECT_EQ(logfmt::formatFields(), "");
    EXPECT_EQ(logfmt::formatFields(1, "two", true), "1 \"two\" true");
    EXPECT_EQ(logfmt::formatFields(std::string("x"), 2.5, logcore::Level::Error),
              "\"x\" 2.5 ERROR");
}
