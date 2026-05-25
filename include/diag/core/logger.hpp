#pragma once
// diag/core/logger.hpp —— thread-safe leveled logger to stderr.

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string_view>
#include <utility>

namespace diag::core {

enum class LogLevel : int {
    Trace = 0, Debug = 1, Info = 2, Warn = 3, Error = 4, Off = 5
};

class Logger {
public:
    static Logger& instance() noexcept;

    void set_level(LogLevel lvl) noexcept { level_.store(lvl, std::memory_order_relaxed); }
    LogLevel level() const noexcept { return level_.load(std::memory_order_relaxed); }

#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 5, 6)))
#endif
    void log(LogLevel lvl, const char* file, int line, const char* fmt, ...) noexcept;

    // Raw hex dump (e.g. for wire traces).
    void hex(LogLevel lvl, const char* tag, const void* data, std::size_t n) noexcept;

private:
    Logger() = default;
    std::atomic<LogLevel> level_{LogLevel::Info};
    std::mutex mu_;
};

const char* level_name(LogLevel l) noexcept;

} // namespace diag::core

#define DIAG_LOG(lvl, ...) \
    do { \
        auto& _lg = ::diag::core::Logger::instance(); \
        if (static_cast<int>(lvl) >= static_cast<int>(_lg.level())) { \
            _lg.log((lvl), __FILE__, __LINE__, __VA_ARGS__); \
        } \
    } while (0)

#define DIAG_LOG_TRACE(...) DIAG_LOG(::diag::core::LogLevel::Trace, __VA_ARGS__)
#define DIAG_LOG_DEBUG(...) DIAG_LOG(::diag::core::LogLevel::Debug, __VA_ARGS__)
#define DIAG_LOG_INFO(...)  DIAG_LOG(::diag::core::LogLevel::Info,  __VA_ARGS__)
#define DIAG_LOG_WARN(...)  DIAG_LOG(::diag::core::LogLevel::Warn,  __VA_ARGS__)
#define DIAG_LOG_ERROR(...) DIAG_LOG(::diag::core::LogLevel::Error, __VA_ARGS__)
