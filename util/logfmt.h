// ============================================================================
// logfmt.h —— 日志格式化与类型萃取（纯标准库，header-only）
// ============================================================================
#ifndef LOGFMT_H
#define LOGFMT_H

#include <cstddef>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace logfmt {

// 去掉引用与顶层 cv（不用 decay：会退化数组和函数类型）
template <typename T>
using remove_cvref_t = std::remove_cv_t<std::remove_reference_t<T>>;

// 从 __PRETTY_FUNCTION__ 截类型名（GCC/Clang 格式 "T = <类型>; ...]"）
template <typename T>
constexpr std::string_view rawTypeName()
{
#if defined(__clang__) || defined(__GNUC__)
    const std::string_view pretty = __PRETTY_FUNCTION__;
    std::size_t key               = pretty.find("T = ");
    if (key == std::string_view::npos) {
        return {};
    }
    const std::size_t begin = key + 4;
    std::size_t end         = pretty.find(';', begin);
    if (end == std::string_view::npos) {
        end = pretty.rfind(']');
    }
    return pretty.substr(begin, end - begin);
#else
    return {};
#endif
}

template <typename T>
constexpr std::string_view typeName()
{
    return rawTypeName<remove_cvref_t<T>>();
}

// GCC "int*" / Clang "int *"，比较时忽略空格
constexpr bool typeNameEquals(std::string_view actual, std::string_view expected)
{
    std::size_t i = 0;
    std::size_t j = 0;
    while (true) {
        while (i < actual.size() && actual[i] == ' ') {
            ++i;
        }
        while (j < expected.size() && expected[j] == ' ') {
            ++j;
        }
        if (i == actual.size() || j == expected.size()) {
            break;
        }
        if (actual[i] != expected[j]) {
            return false;
        }
        ++i;
        ++j;
    }
    return i == actual.size() && j == expected.size();
}

// 字符串类别
template <typename T>
struct is_char_array : std::false_type
{
};

template <std::size_t N>
struct is_char_array<char[N]> : std::true_type
{
};

template <std::size_t N>
struct is_char_array<const char[N]> : std::true_type
{
};

template <typename T>
inline constexpr bool is_string_like_v =
    std::is_same_v<remove_cvref_t<T>, std::string> ||
    std::is_same_v<remove_cvref_t<T>, std::string_view> ||
    std::is_same_v<remove_cvref_t<T>, const char*> || std::is_same_v<remove_cvref_t<T>, char*> ||
    is_char_array<remove_cvref_t<T>>::value;

// 成员 toString() 检测（返回值需可转 std::string）
template <typename T, typename = void>
struct has_toString : std::false_type
{
};

template <typename T>
struct has_toString<T, std::void_t<decltype(std::declval<const T&>().toString())>>
    : std::bool_constant<
          std::is_convertible_v<decltype(std::declval<const T&>().toString()), std::string>>
{
};

template <typename T>
inline constexpr bool has_toString_v = has_toString<remove_cvref_t<T>>::value;

// 枚举 → 名字（主模板故意编译失败）
template <typename E>
struct enum_name
{
    static constexpr const char* get(E)
    {
        static_assert(!std::is_enum_v<E>, "该枚举缺少 enum_name<E> 特化");
        return "?";
    }
};

template <class E>
constexpr const char* enumToString(E value)
{
    static_assert(std::is_enum_v<E>, "enumToString 只接受 enum 类型");
    return enum_name<E>::get(value);
}

// 字符串转换
inline std::string toString(const std::string& value)
{
    return value;
}

inline std::string toString(std::string_view value)
{
    return std::string(value);
}

inline std::string toString(const char* value)
{
    return value == nullptr ? std::string("nullptr") : std::string(value);
}

inline std::string toString(char* value)
{
    return toString(static_cast<const char*>(value));
}

template <std::size_t N>
inline std::string toString(const char (&value)[N])
{
    return std::string(value, N - 1);
}

inline std::string quoted(const std::string& value)
{
    return '"' + value + '"';
}

inline std::string floatingToString(double value)
{
    std::ostringstream out;
    out << std::setprecision(6) << std::defaultfloat << value;
    return out.str();
}

inline std::string pointerToString(const void* value)
{
    if (value == nullptr) {
        return "nullptr";
    }
    std::ostringstream out;
    out << value;
    return out.str();
}

// toLogString
template <typename T>
std::string toLogString(const T& value)
{
    using U = remove_cvref_t<T>;
    if constexpr (std::is_same_v<U, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_same_v<U, char>) {
        return std::string(1, value);
    } else if constexpr (std::is_enum_v<U>) {
        return std::string(enumToString(value));
    } else if constexpr (std::is_floating_point_v<U>) {
        return floatingToString(static_cast<double>(value));
    } else if constexpr (std::is_integral_v<U>) {
        if constexpr (std::is_signed_v<U>) {
            return std::to_string(static_cast<long long>(value));
        } else {
            return std::to_string(static_cast<unsigned long long>(value));
        }
    } else if constexpr (is_string_like_v<U>) {
        if constexpr (std::is_pointer_v<U>) {
            if (value == nullptr) {
                return "nullptr";
            }
        }
        return quoted(toString(value));
    } else if constexpr (has_toString_v<U>) {
        return value.toString();
    } else if constexpr (std::is_pointer_v<U>) {
        return pointerToString(static_cast<const void*>(value));
    } else {
        static_assert(std::is_void_v<U>,
                      "该类型不支持日志格式化，请提供 std::string toString() const");
        return {};
    }
}

// 参数包拼接（空包合法）
template <typename... Ts>
std::string formatFields(const Ts&... args)
{
    std::string out;
    std::size_t index            = 0;
    [[maybe_unused]] auto append = [&out, &index](const auto& value) {
        if (index++ > 0) {
            out += ' ';
        }
        out += toLogString(value);
    };
    (append(args), ...);
    return out;
}

// 可记录性
template <typename T>
inline constexpr bool is_loggable_v =
    std::is_arithmetic_v<remove_cvref_t<T>> || std::is_enum_v<remove_cvref_t<T>> ||
    is_string_like_v<T> || std::is_pointer_v<remove_cvref_t<T>> || has_toString_v<T>;

// UTF-8 工具：VARCHAR(n) 计字符数，std::string 计字节数，截断必须按码点
inline std::size_t utf8SequenceLength(std::string_view text, std::size_t pos)
{
    const auto byte    = static_cast<unsigned char>(text[pos]);
    std::size_t length = 1;
    if ((byte & 0xE0) == 0xC0) {
        length = 2;
    } else if ((byte & 0xF0) == 0xE0) {
        length = 3;
    } else if ((byte & 0xF8) == 0xF0) {
        length = 4;
    }
    if (pos + length > text.size()) {
        return text.size() - pos;
    }
    return length;
}
inline std::size_t utf8Length(std::string_view text)
{
    std::size_t count = 0;
    std::size_t pos   = 0;
    while (pos < text.size()) {
        pos += utf8SequenceLength(text, pos);
        ++count;
    }
    return count;
}

inline std::string truncateUtf8(std::string_view text, std::size_t maxChars)
{
    if (maxChars == 0) {
        return {};
    }

    std::size_t pos          = 0;
    std::size_t chars        = 0;
    std::size_t lastBoundary = 0;
    while (pos < text.size() && chars < maxChars) {
        lastBoundary = pos;
        pos += utf8SequenceLength(text, pos);
        ++chars;
    }

    if (pos >= text.size()) {
        return std::string(text);
    }
    // 超长：保留 maxChars-1 个字符 + 省略号（U+2026 的 UTF-8 编码）
    return std::string(text.substr(0, lastBoundary)) + "\xE2\x80\xA6";
}

} // namespace logfmt

#endif // LOGFMT_H
