#pragma once
// diag/net/reactor.hpp —— unified reactor interface for all platforms.

#include <chrono>
#include <coroutine>
#include <cstdint>
#include <functional>
#include <memory>
#include "diag/core/result.hpp"
#include "diag/core/task.hpp"
#include "socket.hpp"

namespace diag::net {

enum class IoEvent : uint8_t {
    Read  = 1 << 0,
    Write = 1 << 1,
};

inline IoEvent operator|(IoEvent a, IoEvent b) {
    return static_cast<IoEvent>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b));
}
inline bool has(IoEvent a, IoEvent b) {
    return (static_cast<uint8_t>(a) & static_cast<uint8_t>(b)) != 0;
}

using IoCallback = std::function<void(IoEvent /*triggered*/, const core::Error* /*err*/)>;

class IReactor {
public:
    virtual ~IReactor() = default;

    // One-shot registration: callback is fired exactly once when any requested event
    // is ready (or on error); must re-register for subsequent events.
    virtual core::Result<void> wait_once(diag_fd_t fd, IoEvent events, IoCallback cb) = 0;

    // Run one iteration of the event loop with an optional timeout.
    // Returns number of events dispatched.
    virtual int poll(std::chrono::milliseconds timeout) = 0;

    // Run until stop() is called.
    virtual void run() = 0;
    virtual void stop() = 0;

    // Queue a callable to run in reactor thread.
    virtual void post(std::function<void()> fn) = 0;

    // Post after a timeout (ms). id returned allows cancel.
    virtual std::uint64_t schedule(std::chrono::milliseconds after, std::function<void()> fn) = 0;
    virtual void cancel_timer(std::uint64_t id) = 0;
};

// Factory — returns the platform default reactor.
std::unique_ptr<IReactor> make_reactor();

// ------- Async awaiters -------

struct AsyncIoAwaiter {
    IReactor*  reactor;
    diag_fd_t  fd;
    IoEvent    events;
    core::Error error{};
    bool       done = false;

    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<> h) {
        auto r = reactor->wait_once(fd, events, [this, h](IoEvent, const core::Error* e) {
            if (e) error = *e;
            done = true;
            h.resume();
        });
        if (!r) {
            error = r.error();
            done = true;
            h.resume();
        }
    }
    core::Error await_resume() noexcept { return error; }
};

inline AsyncIoAwaiter wait_readable(IReactor& r, diag_fd_t fd) {
    return {&r, fd, IoEvent::Read, {}, false};
}
inline AsyncIoAwaiter wait_writable(IReactor& r, diag_fd_t fd) {
    return {&r, fd, IoEvent::Write, {}, false};
}

struct SleepAwaiter {
    IReactor* reactor;
    std::chrono::milliseconds dur;
    bool await_ready() const noexcept { return dur.count() <= 0; }
    void await_suspend(std::coroutine_handle<> h) {
        reactor->schedule(dur, [h]{ h.resume(); });
    }
    void await_resume() const noexcept {}
};

inline SleepAwaiter sleep_for(IReactor& r, std::chrono::milliseconds d) {
    return {&r, d};
}

// Read at most buf.size() bytes; returns bytes read (0 = EOF) or Error.
core::Task<core::Result<std::size_t>> async_read_some(IReactor& r, Socket& s,
                                                      std::span<std::byte> buf,
                                                      std::chrono::milliseconds deadline);
// Writes all bytes, retrying on partial writes.
core::Task<core::Result<std::size_t>> async_write_all(IReactor& r, Socket& s,
                                                      std::span<const std::byte> buf,
                                                      std::chrono::milliseconds deadline);
// Fill buf exactly or fail.
core::Task<core::Result<void>> async_read_exact(IReactor& r, Socket& s,
                                                std::span<std::byte> buf,
                                                std::chrono::milliseconds deadline);
core::Task<core::Result<void>> async_connect(IReactor& r, Socket& s,
                                             const Endpoint& ep,
                                             std::chrono::milliseconds deadline);
core::Task<core::Result<Socket>> async_accept(IReactor& r, Socket& listener,
                                              Endpoint* peer,
                                              std::chrono::milliseconds deadline);

} // namespace diag::net
