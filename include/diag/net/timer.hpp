#pragma once
// diag/net/timer.hpp —— hierarchical timer wheel shared across reactors.

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace diag::net {

class TimerHeap {
public:
    using Clock  = std::chrono::steady_clock;
    using TimeP  = Clock::time_point;

    std::uint64_t add(TimeP when, std::function<void()> fn);
    void          cancel(std::uint64_t id);

    // Returns milliseconds until next timer, or -1 if empty.
    std::chrono::milliseconds next_timeout(TimeP now) const;

    // Run due timers; returns number fired.
    int tick(TimeP now);

private:
    struct Entry {
        TimeP                  when;
        std::uint64_t          id;
        std::function<void()>  fn;
    };
    struct Greater {
        bool operator()(const Entry& a, const Entry& b) const { return a.when > b.when; }
    };

    mutable std::mutex mu_;
    std::vector<Entry> heap_;
    std::unordered_map<std::uint64_t, bool> cancelled_;
    std::uint64_t next_id_ = 1;

    void sift_up(std::size_t i);
    void sift_down(std::size_t i);
};

} // namespace diag::net
