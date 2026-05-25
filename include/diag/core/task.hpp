#pragma once
// diag/core/task.hpp —— minimal C++20 coroutine Task<T> with ready/await semantics
// and a sync_wait helper that runs a reactor/scheduler until completion.

#include <coroutine>
#include <exception>
#include <optional>
#include <utility>
#include <type_traits>
#include <variant>
#include <atomic>
#include <cassert>

namespace diag::core {

template <class T = void> class Task;

namespace detail {

struct FinalAwaiter {
    bool await_ready() const noexcept { return false; }
    template <class P>
    std::coroutine_handle<> await_suspend(std::coroutine_handle<P> h) noexcept {
        auto& p = h.promise();
        if (p.continuation) return p.continuation;
        return std::noop_coroutine();
    }
    void await_resume() const noexcept {}
};

template <class T>
struct PromiseBase {
    std::coroutine_handle<> continuation{};
    std::exception_ptr      exception{};

    std::suspend_always initial_suspend() noexcept { return {}; }
    FinalAwaiter        final_suspend() noexcept   { return {}; }
    void unhandled_exception() noexcept { exception = std::current_exception(); }
};

} // namespace detail

template <class T>
class Task {
public:
    struct promise_type : detail::PromiseBase<T> {
        std::optional<T> value;
        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        template <class U>
        void return_value(U&& u) { value.emplace(std::forward<U>(u)); }
    };

    using handle_t = std::coroutine_handle<promise_type>;

    Task() = default;
    explicit Task(handle_t h) : h_(h) {}
    Task(Task&& o) noexcept : h_(o.h_) { o.h_ = {}; }
    Task& operator=(Task&& o) noexcept {
        if (this != &o) { if (h_) h_.destroy(); h_ = o.h_; o.h_ = {}; }
        return *this;
    }
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    ~Task() { if (h_) h_.destroy(); }

    bool done() const noexcept { return !h_ || h_.done(); }
    handle_t handle() const noexcept { return h_; }
    handle_t release() noexcept { auto h = h_; h_ = {}; return h; }

    // Awaiter: symmetric transfer to the task, resumes caller on final_suspend.
    struct Awaiter {
        handle_t h;
        bool await_ready() const noexcept { return !h || h.done(); }
        std::coroutine_handle<> await_suspend(std::coroutine_handle<> caller) noexcept {
            h.promise().continuation = caller;
            return h;
        }
        T await_resume() {
            auto& p = h.promise();
            if (p.exception) std::rethrow_exception(p.exception);
            return std::move(*p.value);
        }
    };
    Awaiter operator co_await() && noexcept { return Awaiter{h_}; }
    Awaiter operator co_await() &  noexcept { return Awaiter{h_}; }

private:
    handle_t h_{};
};

template <>
class Task<void> {
public:
    struct promise_type : detail::PromiseBase<void> {
        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        void return_void() noexcept {}
    };
    using handle_t = std::coroutine_handle<promise_type>;

    Task() = default;
    explicit Task(handle_t h) : h_(h) {}
    Task(Task&& o) noexcept : h_(o.h_) { o.h_ = {}; }
    Task& operator=(Task&& o) noexcept {
        if (this != &o) { if (h_) h_.destroy(); h_ = o.h_; o.h_ = {}; }
        return *this;
    }
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    ~Task() { if (h_) h_.destroy(); }

    bool done() const noexcept { return !h_ || h_.done(); }
    handle_t handle() const noexcept { return h_; }
    handle_t release() noexcept { auto h = h_; h_ = {}; return h; }

    struct Awaiter {
        handle_t h;
        bool await_ready() const noexcept { return !h || h.done(); }
        std::coroutine_handle<> await_suspend(std::coroutine_handle<> caller) noexcept {
            h.promise().continuation = caller;
            return h;
        }
        void await_resume() {
            if (auto& e = h.promise().exception) std::rethrow_exception(e);
        }
    };
    Awaiter operator co_await() && noexcept { return Awaiter{h_}; }
    Awaiter operator co_await() &  noexcept { return Awaiter{h_}; }

private:
    handle_t h_{};
};

} // namespace diag::core
