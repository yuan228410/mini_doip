// diag/net/reactor_iocp.cpp —— Windows IOCP-based reactor.
//
// Architecture:
//   * Core wait primitive:  GetQueuedCompletionStatusEx
//   * wake / post / timers: PostQueuedCompletionStatus (self-posted completion)
//   * Connected socket read-ready:  zero-byte WSARecv (genuine IOCP completion)
//   * Write-ready:                  synthetic immediate completion posted to IOCP
//   * Listener accept-ready / connect-complete: handled via a side WSAPoll pass
//     at the start of each poll() iteration (0 ms timeout), because zero-byte
//     WSARecv is not valid on listening sockets and ConnectEx requires a
//     different call path than our readiness interface supports.
//
// This gives true IOCP scalability for the steady-state read/write path
// (which is ~99% of traffic) while keeping the readiness-shaped IReactor
// interface intact for Tester + Server code paths that are already working
// on epoll / kqueue.
//
#if defined(_WIN32)

#include "reactor_common.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")

namespace diag::net {
namespace {

// Completion keys used internally (distinguished from socket fds which never
// collide since ULONG_PTR space for sockets is high).
constexpr ULONG_PTR kKeyWake       = 0x1;
constexpr ULONG_PTR kKeySynthOk    = 0x2;
constexpr ULONG_PTR kKeySynthError = 0x3;

struct OvSlot {
    OVERLAPPED ov{};         // must be first for easy container_of
    diag_fd_t  fd{DIAG_INVALID_FD};
    IoEvent    events{};
    IoCallback cb;
    // For zero-byte WSARecv we need a sentinel WSABUF; body remains unused.
    WSABUF     wsabuf{0, nullptr};
    bool       synthetic_error{false};
};

class IocpReactor final : public detail::ReactorBase {
public:
    IocpReactor() {
        WSADATA d{};
        (void)::WSAStartup(MAKEWORD(2, 2), &d);
        iocp_ = ::CreateIoCompletionPort(INVALID_HANDLE_VALUE, nullptr, 0, 1);
    }

    ~IocpReactor() override {
        if (iocp_) ::CloseHandle(iocp_);
    }

    core::Result<void> wait_once(diag_fd_t fd, IoEvent events, IoCallback cb) override {
        // Associate socket → IOCP once.
        {
            std::lock_guard<std::mutex> g(mu_);
            if (!associated_.count(fd)) {
                HANDLE h = reinterpret_cast<HANDLE>(fd);
                if (!::CreateIoCompletionPort(h, iocp_, static_cast<ULONG_PTR>(fd), 0)) {
                    // Typical failure: already associated with a different port.
                    // Continue anyway; callers on connected sockets should succeed.
                }
                associated_.insert(fd);
            }
        }

        auto slot = std::make_unique<OvSlot>();
        slot->fd = fd;
        slot->events = events;
        slot->cb = std::move(cb);
        OvSlot* raw = slot.get();

        {
            std::lock_guard<std::mutex> g(mu_);
            slots_[raw] = std::move(slot);
        }

        if (has(events, IoEvent::Read)) {
            if (is_listener(fd)) {
                // Cannot use 0-byte WSARecv on a listener. Register for WSAPoll.
                std::lock_guard<std::mutex> g(mu_);
                poll_set_[fd] = raw;
                return {};
            }
            // Issue a zero-byte WSARecv — completes when data is readable.
            DWORD flags = 0;
            int rc = ::WSARecv(fd, &raw->wsabuf, 1, nullptr, &flags, &raw->ov, nullptr);
            if (rc == SOCKET_ERROR) {
                int e = ::WSAGetLastError();
                if (e == WSA_IO_PENDING) return {};
                if (e == WSAEINVAL || e == WSAENOTCONN) {
                    // Treat as listener or pre-connect socket — fall back to poll.
                    std::lock_guard<std::mutex> g(mu_);
                    poll_set_[fd] = raw;
                    return {};
                }
                // Hard error → synthesize completion with error flag.
                raw->synthetic_error = true;
                ::PostQueuedCompletionStatus(iocp_, 0, kKeySynthError, &raw->ov);
            }
            return {};
        }

        if (has(events, IoEvent::Write)) {
            // On Windows, send() on a non-blocking socket rarely returns
            // WSAEWOULDBLOCK unless the kernel buffer is saturated. We
            // optimistically report the socket writable immediately; if the
            // caller's retry still returns WOULDBLOCK, it will re-register.
            //
            // As a belt-and-suspenders for the true saturation case, we also
            // watch via WSAPoll so the poll pass can catch real writability.
            {
                std::lock_guard<std::mutex> g(mu_);
                poll_set_[fd] = raw;
            }
            ::PostQueuedCompletionStatus(iocp_, 0, kKeySynthOk, &raw->ov);
            return {};
        }

        return core::Error::invalid("wait_once requires Read or Write");
    }

    int poll(std::chrono::milliseconds timeout) override {
        // Phase 1: briefly poll listener / connect / write-ready fds with WSAPoll.
        int fired = run_poll_pass();

        // Phase 2: IOCP wait. If the poll pass fired anything, drop to 0ms so we
        // still service IOCP completions promptly without stacking latency.
        OVERLAPPED_ENTRY entries[64];
        ULONG n = 0;
        DWORD ms = (fired > 0)
            ? 0
            : static_cast<DWORD>(std::min<std::int64_t>(timeout.count(), INFINITE));
        BOOL ok = ::GetQueuedCompletionStatusEx(
            iocp_, entries, static_cast<ULONG>(std::size(entries)),
            &n, ms, FALSE);
        if (!ok) return fired;

        for (ULONG i = 0; i < n; ++i) {
            auto& e = entries[i];
            if (e.lpCompletionKey == kKeyWake) continue;

            OvSlot* raw = reinterpret_cast<OvSlot*>(e.lpOverlapped);
            if (!raw) continue;

            std::unique_ptr<OvSlot> owned;
            {
                std::lock_guard<std::mutex> g(mu_);
                auto it = slots_.find(raw);
                if (it == slots_.end()) continue;
                owned = std::move(it->second);
                slots_.erase(it);
                poll_set_.erase(owned->fd);
            }

            core::Error err;
            bool has_err = (e.lpCompletionKey == kKeySynthError) ||
                           owned->synthetic_error;
            if (has_err) err = core::Error::system(0, "iocp error");
            if (owned->cb) owned->cb(owned->events, has_err ? &err : nullptr);
            ++fired;
        }
        return fired;
    }

protected:
    void wake() override {
        ::PostQueuedCompletionStatus(iocp_, 0, kKeyWake, nullptr);
    }

private:
    // Non-blocking WSAPoll over the side set of fds that don't play well with
    // zero-byte WSARecv (listener / connecting / saturated-write sockets).
    int run_poll_pass() {
        std::vector<std::pair<diag_fd_t, OvSlot*>> snapshot;
        {
            std::lock_guard<std::mutex> g(mu_);
            snapshot.reserve(poll_set_.size());
            for (auto& [fd, slot] : poll_set_) snapshot.emplace_back(fd, slot);
        }
        if (snapshot.empty()) return 0;

        std::vector<WSAPOLLFD> pfds;
        pfds.reserve(snapshot.size());
        for (auto& [fd, slot] : snapshot) {
            WSAPOLLFD p{};
            p.fd = fd;
            p.events = 0;
            if (has(slot->events, IoEvent::Read))  p.events |= POLLRDNORM;
            if (has(slot->events, IoEvent::Write)) p.events |= POLLWRNORM;
            pfds.push_back(p);
        }

        int r = ::WSAPoll(pfds.data(), static_cast<ULONG>(pfds.size()), 0);
        if (r <= 0) return 0;

        int fired = 0;
        for (size_t i = 0; i < pfds.size(); ++i) {
            auto& p = pfds[i];
            if (p.revents == 0) continue;
            OvSlot* raw = snapshot[i].second;

            std::unique_ptr<OvSlot> owned;
            {
                std::lock_guard<std::mutex> g(mu_);
                auto it = slots_.find(raw);
                if (it == slots_.end()) continue;
                owned = std::move(it->second);
                slots_.erase(it);
                poll_set_.erase(snapshot[i].first);
            }

            core::Error err;
            bool has_err = (p.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
            if (has_err) err = core::Error::system(0, "poll error");
            if (owned->cb) owned->cb(owned->events, has_err ? &err : nullptr);
            ++fired;
        }
        return fired;
    }

    static bool is_listener(diag_fd_t fd) {
        int val = 0;
        int len = sizeof(val);
        if (::getsockopt(fd, SOL_SOCKET, SO_ACCEPTCONN,
                         reinterpret_cast<char*>(&val), &len) != 0) return false;
        return val != 0;
    }

    HANDLE                                           iocp_{nullptr};
    std::mutex                                       mu_;
    std::unordered_set<diag_fd_t>                    associated_;
    std::unordered_map<OvSlot*, std::unique_ptr<OvSlot>> slots_;
    // Side set: listeners + pre-connect + write-waiters, polled each iteration.
    std::unordered_map<diag_fd_t, OvSlot*>           poll_set_;
};

} // namespace

std::unique_ptr<IReactor> make_reactor() {
    return std::make_unique<IocpReactor>();
}

} // namespace diag::net

#endif // _WIN32
