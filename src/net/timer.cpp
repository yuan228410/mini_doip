// diag/net/timer.cpp
#include "diag/net/timer.hpp"

namespace diag::net {

void TimerHeap::sift_up(std::size_t i) {
    while (i > 0) {
        std::size_t p = (i - 1) / 2;
        if (heap_[p].when <= heap_[i].when) break;
        std::swap(heap_[p], heap_[i]);
        i = p;
    }
}

void TimerHeap::sift_down(std::size_t i) {
    std::size_t n = heap_.size();
    while (true) {
        std::size_t l = 2*i + 1, r = 2*i + 2, m = i;
        if (l < n && heap_[l].when < heap_[m].when) m = l;
        if (r < n && heap_[r].when < heap_[m].when) m = r;
        if (m == i) break;
        std::swap(heap_[m], heap_[i]);
        i = m;
    }
}

std::uint64_t TimerHeap::add(TimeP when, std::function<void()> fn) {
    std::lock_guard<std::mutex> g(mu_);
    std::uint64_t id = next_id_++;
    heap_.push_back({when, id, std::move(fn)});
    sift_up(heap_.size() - 1);
    return id;
}

void TimerHeap::cancel(std::uint64_t id) {
    std::lock_guard<std::mutex> g(mu_);
    cancelled_[id] = true;
}

std::chrono::milliseconds TimerHeap::next_timeout(TimeP now) const {
    std::lock_guard<std::mutex> g(mu_);
    if (heap_.empty()) return std::chrono::milliseconds(-1);
    if (heap_.front().when <= now) return std::chrono::milliseconds(0);
    return std::chrono::duration_cast<std::chrono::milliseconds>(
            heap_.front().when - now);
}

int TimerHeap::tick(TimeP now) {
    int fired = 0;
    while (true) {
        std::function<void()> fn;
        {
            std::lock_guard<std::mutex> g(mu_);
            if (heap_.empty() || heap_.front().when > now) break;
            auto e = std::move(heap_.front());
            heap_.front() = std::move(heap_.back());
            heap_.pop_back();
            if (!heap_.empty()) sift_down(0);
            auto it = cancelled_.find(e.id);
            if (it != cancelled_.end()) { cancelled_.erase(it); continue; }
            fn = std::move(e.fn);
        }
        if (fn) { fn(); ++fired; }
    }
    return fired;
}

} // namespace diag::net
