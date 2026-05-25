// diag/net/reactor_common.hpp (internal)
#pragma once
#include <atomic>
#include <deque>
#include <mutex>
#include "diag/net/reactor.hpp"
#include "diag/net/timer.hpp"

namespace diag::net::detail {

class ReactorBase : public IReactor {
public:
    void post(std::function<void()> fn) override {
        {
            std::lock_guard<std::mutex> g(post_mu_);
            posted_.push_back(std::move(fn));
        }
        wake();
    }
    std::uint64_t schedule(std::chrono::milliseconds after, std::function<void()> fn) override {
        auto when = TimerHeap::Clock::now() + after;
        auto id = timers_.add(when, std::move(fn));
        wake();
        return id;
    }
    void cancel_timer(std::uint64_t id) override { timers_.cancel(id); }

    void stop() override {
        stop_.store(true, std::memory_order_release);
        wake();
    }
    void run() override {
        stop_.store(false, std::memory_order_release);
        while (!stop_.load(std::memory_order_acquire)) {
            auto now = TimerHeap::Clock::now();
            auto to  = timers_.next_timeout(now);
            if (to.count() < 0) to = std::chrono::milliseconds(50);
            poll(to);
            timers_.tick(TimerHeap::Clock::now());
            drain_posted();
        }
    }

protected:
    virtual void wake() = 0;

    void drain_posted() {
        std::deque<std::function<void()>> tmp;
        {
            std::lock_guard<std::mutex> g(post_mu_);
            tmp.swap(posted_);
        }
        for (auto& f : tmp) f();
    }

    TimerHeap timers_;

private:
    std::atomic<bool>                  stop_{false};
    std::mutex                         post_mu_;
    std::deque<std::function<void()>>  posted_;
};

} // namespace diag::net::detail
