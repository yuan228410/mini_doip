// diag/core/logger.cpp

#include "diag/core/logger.hpp"

#include <chrono>
#include <cstdarg>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <thread>

namespace diag::core {

const char* level_name(LogLevel l) noexcept {
    switch (l) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info:  return "INFO ";
        case LogLevel::Warn:  return "WARN ";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Off:   return "OFF  ";
    }
    return "?????";
}

Logger& Logger::instance() noexcept {
    static Logger inst;
    return inst;
}

static const char* basename(const char* p) noexcept {
    const char* r = p;
    for (const char* c = p; *c; ++c) {
        if (*c == '/' || *c == '\\') r = c + 1;
    }
    return r;
}

void Logger::log(LogLevel lvl, const char* file, int line, const char* fmt, ...) noexcept {
    char body[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(body, sizeof(body), fmt, ap);
    va_end(ap);

    using namespace std::chrono;
    auto now   = system_clock::now();
    auto t_c   = system_clock::to_time_t(now);
    auto ms    = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t_c);
#else
    localtime_r(&t_c, &tm);
#endif

    std::lock_guard<std::mutex> g(mu_);
    std::fprintf(stderr,
        "%02d:%02d:%02d.%03lld [%s] %s:%d  %s\n",
        tm.tm_hour, tm.tm_min, tm.tm_sec, static_cast<long long>(ms),
        level_name(lvl), basename(file), line, body);
    std::fflush(stderr);
}

void Logger::hex(LogLevel lvl, const char* tag, const void* data, std::size_t n) noexcept {
    if (static_cast<int>(lvl) < static_cast<int>(level())) return;
    const auto* p = static_cast<const unsigned char*>(data);
    char line[16 * 3 + 1];
    std::lock_guard<std::mutex> g(mu_);
    std::fprintf(stderr, "[%s] hex %zu bytes:\n", tag, n);
    for (std::size_t i = 0; i < n; i += 16) {
        std::size_t row = std::min<std::size_t>(16, n - i);
        char* out = line;
        for (std::size_t j = 0; j < row; ++j) {
            std::snprintf(out, 4, "%02X ", p[i + j]);
            out += 3;
        }
        *out = 0;
        std::fprintf(stderr, "  %04zx  %s\n", i, line);
    }
    std::fflush(stderr);
}

} // namespace diag::core
