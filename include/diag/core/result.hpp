#pragma once
// diag/core/result.hpp —— Error + Result<T> (std::expected polyfill aware).

#include <string>
#include <utility>
#include <variant>
#include <cstdint>
#include <ostream>

namespace diag::core {

enum class ErrorCategory : uint8_t {
    Ok         = 0,
    System     = 1,
    DoIP       = 2,
    UDS        = 3,
    Timeout    = 4,
    Cancelled  = 5,
    Protocol   = 6,
    Tls        = 7,
    Invalid    = 8,
    Unknown    = 9,
};

struct Error {
    ErrorCategory category = ErrorCategory::Unknown;
    int           code     = 0;
    std::string   message;

    Error() = default;
    Error(ErrorCategory c, int k, std::string m) noexcept
        : category(c), code(k), message(std::move(m)) {}

    static Error system(int code, std::string msg) {
        return {ErrorCategory::System, code, std::move(msg)};
    }
    static Error timeout(std::string msg = "timeout") {
        return {ErrorCategory::Timeout, 0, std::move(msg)};
    }
    static Error cancelled(std::string msg = "cancelled") {
        return {ErrorCategory::Cancelled, 0, std::move(msg)};
    }
    static Error protocol(std::string msg) {
        return {ErrorCategory::Protocol, 0, std::move(msg)};
    }
    static Error doip(int code, std::string msg) {
        return {ErrorCategory::DoIP, code, std::move(msg)};
    }
    static Error uds(int nrc, std::string msg) {
        return {ErrorCategory::UDS, nrc, std::move(msg)};
    }
    static Error invalid(std::string msg) {
        return {ErrorCategory::Invalid, 0, std::move(msg)};
    }
};

inline const char* to_string(ErrorCategory c) noexcept {
    switch (c) {
        case ErrorCategory::Ok:        return "Ok";
        case ErrorCategory::System:    return "System";
        case ErrorCategory::DoIP:      return "DoIP";
        case ErrorCategory::UDS:       return "UDS";
        case ErrorCategory::Timeout:   return "Timeout";
        case ErrorCategory::Cancelled: return "Cancelled";
        case ErrorCategory::Protocol:  return "Protocol";
        case ErrorCategory::Tls:       return "Tls";
        case ErrorCategory::Invalid:   return "Invalid";
        case ErrorCategory::Unknown:   return "Unknown";
    }
    return "Unknown";
}

// Lightweight polyfill (we target C++20 broadly, std::expected is C++23).
template <class T>
class Result {
public:
    Result(T v) : v_(std::move(v)) {}
    Result(Error e) : v_(std::move(e)) {}

    bool        ok() const noexcept { return std::holds_alternative<T>(v_); }
    explicit    operator bool() const noexcept { return ok(); }
    const T&    value() const& { return std::get<T>(v_); }
    T&          value()       & { return std::get<T>(v_); }
    T&&         value()      && { return std::get<T>(std::move(v_)); }
    const Error& error() const& { return std::get<Error>(v_); }
    Error&      error()       & { return std::get<Error>(v_); }

private:
    std::variant<T, Error> v_;
};

template <>
class Result<void> {
public:
    Result() : err_{ErrorCategory::Ok, 0, {}} {}
    Result(Error e) : err_(std::move(e)) {}

    bool ok() const noexcept { return err_.category == ErrorCategory::Ok; }
    explicit operator bool() const noexcept { return ok(); }
    const Error& error() const noexcept { return err_; }

private:
    Error err_;
};

} // namespace diag::core
