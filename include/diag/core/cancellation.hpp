#pragma once
// diag/core/cancellation.hpp —— cooperative cancellation token.

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace diag::core {

class CancellationSource;

class CancellationToken {
public:
    CancellationToken() = default;

    bool cancelled() const noexcept {
        return state_ && state_->flag.load(std::memory_order_acquire);
    }

    // Register a callback invoked on cancellation. Returns an id for unregistration.
    std::size_t on_cancel(std::function<void()> cb) {
        if (!state_) return 0;
        std::lock_guard<std::mutex> g(state_->mu);
        if (state_->flag.load(std::memory_order_relaxed)) {
            cb();
            return 0;
        }
        state_->callbacks.emplace_back(++state_->next_id, std::move(cb));
        return state_->callbacks.back().first;
    }

    void unregister(std::size_t id) noexcept {
        if (!state_ || id == 0) return;
        std::lock_guard<std::mutex> g(state_->mu);
        for (auto it = state_->callbacks.begin(); it != state_->callbacks.end(); ++it) {
            if (it->first == id) { state_->callbacks.erase(it); return; }
        }
    }

private:
    friend class CancellationSource;
    struct State {
        std::atomic<bool> flag{false};
        std::mutex        mu;
        std::size_t       next_id{0};
        std::vector<std::pair<std::size_t, std::function<void()>>> callbacks;
    };
    explicit CancellationToken(std::shared_ptr<State> s) : state_(std::move(s)) {}
    std::shared_ptr<State> state_;
};

class CancellationSource {
public:
    CancellationSource() : state_(std::make_shared<CancellationToken::State>()) {}

    CancellationToken token() const { return CancellationToken{state_}; }

    void cancel() noexcept {
        if (!state_) return;
        std::vector<std::function<void()>> cbs;
        {
            std::lock_guard<std::mutex> g(state_->mu);
            if (state_->flag.exchange(true, std::memory_order_release)) return;
            cbs.reserve(state_->callbacks.size());
            for (auto& p : state_->callbacks) cbs.emplace_back(std::move(p.second));
            state_->callbacks.clear();
        }
        for (auto& cb : cbs) cb();
    }

private:
    std::shared_ptr<CancellationToken::State> state_;
};

} // namespace diag::core
