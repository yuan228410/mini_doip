// diag/net/reactor_epoll.cpp —— Linux epoll reactor.
#if defined(__linux__)

#include "reactor_common.hpp"

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <cerrno>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace diag::net {

namespace {

class EpollReactor final : public detail::ReactorBase {
public:
    EpollReactor() {
        ep_ = ::epoll_create1(EPOLL_CLOEXEC);
        wake_fd_ = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        epoll_event ev{};
        ev.events  = EPOLLIN;
        ev.data.fd = wake_fd_;
        ::epoll_ctl(ep_, EPOLL_CTL_ADD, wake_fd_, &ev);
    }
    ~EpollReactor() override {
        if (wake_fd_ >= 0) ::close(wake_fd_);
        if (ep_ >= 0) ::close(ep_);
    }

    core::Result<void> wait_once(diag_fd_t fd, IoEvent events, IoCallback cb) override {
        uint32_t ev = 0;
        if (has(events, IoEvent::Read))  ev |= EPOLLIN;
        if (has(events, IoEvent::Write)) ev |= EPOLLOUT;
        ev |= EPOLLONESHOT | EPOLLRDHUP;

        std::lock_guard<std::mutex> g(mu_);
        auto& slot = map_[fd];
        slot.cb = std::move(cb);
        slot.events = events;

        epoll_event e{};
        e.events   = ev;
        e.data.fd  = fd;
        int op = slot.registered ? EPOLL_CTL_MOD : EPOLL_CTL_ADD;
        if (::epoll_ctl(ep_, op, fd, &e) != 0) {
            int err = errno;
            if (err == EEXIST) {
                if (::epoll_ctl(ep_, EPOLL_CTL_MOD, fd, &e) != 0) {
                    return core::Error::system(errno, std::strerror(errno));
                }
            } else if (err == ENOENT && op == EPOLL_CTL_MOD) {
                if (::epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &e) != 0) {
                    return core::Error::system(errno, std::strerror(errno));
                }
            } else {
                return core::Error::system(err, std::strerror(err));
            }
        }
        slot.registered = true;
        return {};
    }

    int poll(std::chrono::milliseconds timeout) override {
        constexpr int kMax = 64;
        epoll_event evs[kMax];
        int n = ::epoll_wait(ep_, evs, kMax, static_cast<int>(timeout.count()));
        if (n <= 0) return 0;
        int fired = 0;
        for (int i = 0; i < n; ++i) {
            int fd = evs[i].data.fd;
            if (fd == wake_fd_) {
                uint64_t v; (void)::read(wake_fd_, &v, sizeof(v));
                continue;
            }
            IoCallback cb;
            {
                std::lock_guard<std::mutex> g(mu_);
                auto it = map_.find(fd);
                if (it == map_.end()) continue;
                cb = std::move(it->second.cb);
                map_.erase(it);
            }
            IoEvent triggered = IoEvent::Read;
            if (evs[i].events & (EPOLLIN | EPOLLHUP | EPOLLRDHUP)) triggered = IoEvent::Read;
            if (evs[i].events & EPOLLOUT) triggered = IoEvent::Write;
            core::Error err{};
            bool has_err = false;
            if (evs[i].events & EPOLLERR) { err = core::Error::system(0, "EPOLLERR"); has_err = true; }
            if (cb) { cb(triggered, has_err ? &err : nullptr); ++fired; }
        }
        return fired;
    }

protected:
    void wake() override {
        uint64_t v = 1;
        (void)::write(wake_fd_, &v, sizeof(v));
    }

private:
    struct Slot {
        IoCallback cb;
        IoEvent    events{};
        bool       registered = false;
    };
    int                                  ep_ = -1;
    int                                  wake_fd_ = -1;
    std::mutex                           mu_;
    std::unordered_map<int, Slot>        map_;
};

} // namespace

std::unique_ptr<IReactor> make_reactor() {
    return std::make_unique<EpollReactor>();
}

} // namespace diag::net

#endif // __linux__
