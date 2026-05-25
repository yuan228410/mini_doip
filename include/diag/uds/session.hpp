#pragma once
// diag/uds/session.hpp —— session & security access state.

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include "services.hpp"

namespace diag::uds {

class SessionState {
public:
    SessionType current() const noexcept {
        std::lock_guard<std::mutex> g(mu_);
        return sess_;
    }
    void set(SessionType s) noexcept {
        std::lock_guard<std::mutex> g(mu_);
        sess_ = s;
        last_activity_ = std::chrono::steady_clock::now();
    }
    void touch() noexcept {
        std::lock_guard<std::mutex> g(mu_);
        last_activity_ = std::chrono::steady_clock::now();
    }
    // Return ms since last activity.
    std::chrono::milliseconds idle() const noexcept {
        std::lock_guard<std::mutex> g(mu_);
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - last_activity_);
    }

    // Security access state.
    uint8_t security_level() const noexcept { return sec_level_.load(); }
    void    set_security_level(uint8_t l) noexcept { sec_level_.store(l); }

private:
    mutable std::mutex mu_;
    SessionType sess_ = SessionType::Default;
    std::chrono::steady_clock::time_point last_activity_ = std::chrono::steady_clock::now();
    std::atomic<uint8_t> sec_level_{0};
};

} // namespace diag::uds
