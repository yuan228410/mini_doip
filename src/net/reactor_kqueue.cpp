// diag/net/reactor_kqueue.cpp —— macOS/BSD kqueue reactor.
#if defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)

#include "reactor_common.hpp"

#include <sys/event.h>
#include <sys/types.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <cerrno>
#include <mutex>
#include <unordered_map>

namespace diag::net {

namespace {

constexpr uintptr_t kWakeIdent = 0xDEADBEEF;

class KqueueReactor final : public detail::ReactorBase {
public:
    KqueueReactor() {
        kq_ = ::kqueue();
        // user event for wake()
        struct kevent ev;
        EV_SET(&ev, kWakeIdent, EVFILT_USER, EV_ADD | EV_CLEAR, 0, 0, nullptr);
        ::kevent(kq_, &ev, 1, nullptr, 0, nullptr);
    }
    ~KqueueReactor() override { if (kq_ >= 0) ::close(kq_); }

    core::Result<void> wait_once(diag_fd_t fd, IoEvent events, IoCallback cb) override {
        struct kevent changes[2];
        int n = 0;
        if (has(events, IoEvent::Read))
            EV_SET(&changes[n++], fd, EVFILT_READ, EV_ADD | EV_ONESHOT, 0, 0, nullptr);
        if (has(events, IoEvent::Write))
            EV_SET(&changes[n++], fd, EVFILT_WRITE, EV_ADD | EV_ONESHOT, 0, 0, nullptr);

        {
            std::lock_guard<std::mutex> g(mu_);
            map_[fd] = std::move(cb);
        }
        if (::kevent(kq_, changes, n, nullptr, 0, nullptr) != 0) {
            int err = errno;
            std::lock_guard<std::mutex> g(mu_);
            map_.erase(fd);
            return core::Error::system(err, std::strerror(err));
        }
        return {};
    }

    int poll(std::chrono::milliseconds timeout) override {
        constexpr int kMax = 64;
        struct kevent evs[kMax];
        struct timespec ts;
        ts.tv_sec  = timeout.count() / 1000;
        ts.tv_nsec = (timeout.count() % 1000) * 1000000;
        int n = ::kevent(kq_, nullptr, 0, evs, kMax, &ts);
        if (n <= 0) return 0;
        int fired = 0;
        for (int i = 0; i < n; ++i) {
            if (evs[i].filter == EVFILT_USER && evs[i].ident == kWakeIdent) continue;
            int fd = static_cast<int>(evs[i].ident);
            IoCallback cb;
            {
                std::lock_guard<std::mutex> g(mu_);
                auto it = map_.find(fd);
                if (it == map_.end()) continue;
                cb = std::move(it->second);
                map_.erase(it);
            }
            IoEvent triggered = (evs[i].filter == EVFILT_READ) ? IoEvent::Read : IoEvent::Write;
            core::Error err{};
            bool has_err = false;
            if (evs[i].flags & EV_ERROR) {
                err = core::Error::system(static_cast<int>(evs[i].data),
                                          std::strerror(static_cast<int>(evs[i].data)));
                has_err = true;
            }
            if (cb) { cb(triggered, has_err ? &err : nullptr); ++fired; }
        }
        return fired;
    }

protected:
    void wake() override {
        struct kevent ev;
        EV_SET(&ev, kWakeIdent, EVFILT_USER, 0, NOTE_TRIGGER, 0, nullptr);
        ::kevent(kq_, &ev, 1, nullptr, 0, nullptr);
    }

private:
    int                                  kq_ = -1;
    std::mutex                           mu_;
    std::unordered_map<int, IoCallback>  map_;
};

} // namespace

std::unique_ptr<IReactor> make_reactor() {
    return std::make_unique<KqueueReactor>();
}

} // namespace diag::net

#endif
