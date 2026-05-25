// diag/net/socket.cpp

#include "diag/net/socket.hpp"

#include <cstring>
#include <cerrno>

#if defined(_WIN32)
  #include <ws2tcpip.h>
  #pragma comment(lib, "Ws2_32.lib")
  using socklen_t_ = int;
#else
  #include <fcntl.h>
  #include <unistd.h>
  #include <netinet/tcp.h>
  using socklen_t_ = socklen_t;
#endif

namespace diag::net {

using core::Error;
using core::ErrorCategory;
using core::Result;

// ---------- Endpoint ----------
std::optional<Endpoint> Endpoint::parse(std::string_view host, uint16_t port) {
    std::string h(host);
    Endpoint ep;
    ep.port = port;
    in_addr a4{};
    if (inet_pton(AF_INET, h.c_str(), &a4) == 1) {
        ep.family = Family::V4;
        std::memcpy(ep.addr.data(), &a4, 4);
        return ep;
    }
    in6_addr a6{};
    if (inet_pton(AF_INET6, h.c_str(), &a6) == 1) {
        ep.family = Family::V6;
        std::memcpy(ep.addr.data(), &a6, 16);
        return ep;
    }
    return std::nullopt;
}

std::string Endpoint::to_string() const {
    char buf[INET6_ADDRSTRLEN] = {0};
    if (family == Family::V4) {
        in_addr a{}; std::memcpy(&a, addr.data(), 4);
        inet_ntop(AF_INET, &a, buf, sizeof(buf));
        return std::string(buf) + ":" + std::to_string(port);
    }
    in6_addr a{}; std::memcpy(&a, addr.data(), 16);
    inet_ntop(AF_INET6, &a, buf, sizeof(buf));
    return std::string("[") + buf + "]:" + std::to_string(port);
}

int Endpoint::to_sockaddr(sockaddr_storage& out) const {
    std::memset(&out, 0, sizeof(out));
    if (family == Family::V4) {
        auto* s = reinterpret_cast<sockaddr_in*>(&out);
        s->sin_family = AF_INET;
        s->sin_port = htons(port);
        std::memcpy(&s->sin_addr, addr.data(), 4);
        return sizeof(sockaddr_in);
    }
    auto* s = reinterpret_cast<sockaddr_in6*>(&out);
    s->sin6_family = AF_INET6;
    s->sin6_port = htons(port);
    s->sin6_scope_id = scope;
    std::memcpy(&s->sin6_addr, addr.data(), 16);
    return sizeof(sockaddr_in6);
}

Endpoint Endpoint::from_sockaddr(const sockaddr* sa) {
    Endpoint ep;
    if (sa->sa_family == AF_INET) {
        ep.family = Family::V4;
        auto* s = reinterpret_cast<const sockaddr_in*>(sa);
        ep.port = ntohs(s->sin_port);
        std::memcpy(ep.addr.data(), &s->sin_addr, 4);
    } else if (sa->sa_family == AF_INET6) {
        ep.family = Family::V6;
        auto* s = reinterpret_cast<const sockaddr_in6*>(sa);
        ep.port = ntohs(s->sin6_port);
        ep.scope = s->sin6_scope_id;
        std::memcpy(ep.addr.data(), &s->sin6_addr, 16);
    }
    return ep;
}

// ---------- errno helpers ----------
int last_socket_error() noexcept {
#if defined(_WIN32)
    return WSAGetLastError();
#else
    return errno;
#endif
}

bool is_would_block(int err) noexcept {
#if defined(_WIN32)
    return err == WSAEWOULDBLOCK;
#else
    return err == EAGAIN || err == EWOULDBLOCK;
#endif
}

bool is_in_progress(int err) noexcept {
#if defined(_WIN32)
    return err == WSAEWOULDBLOCK || err == WSAEINPROGRESS;
#else
    return err == EINPROGRESS;
#endif
}

std::string socket_error_string(int err) {
    char buf[128] = {0};
#if defined(_WIN32)
    FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, static_cast<DWORD>(err), 0, buf, sizeof(buf), nullptr);
#else
    std::snprintf(buf, sizeof(buf), "%s", std::strerror(err));
#endif
    return buf;
}

void socket_init() {
#if defined(_WIN32)
    static bool done = false;
    if (!done) {
        WSADATA d; WSAStartup(MAKEWORD(2, 2), &d);
        done = true;
    }
#endif
}

static Error sys_err(const char* op) {
    int e = last_socket_error();
    return Error::system(e, std::string(op) + ": " + socket_error_string(e));
}

// ---------- Socket ----------
void Socket::close() noexcept {
    if (fd_ == DIAG_INVALID_FD) return;
#if defined(_WIN32)
    ::closesocket(fd_);
#else
    ::close(fd_);
#endif
    fd_ = DIAG_INVALID_FD;
}

Result<Socket> Socket::create(Endpoint::Family fam, SockType type) {
    socket_init();
    int af = (fam == Endpoint::Family::V4) ? AF_INET : AF_INET6;
    int st = (type == SockType::Tcp) ? SOCK_STREAM : SOCK_DGRAM;
    diag_fd_t fd = ::socket(af, st, 0);
    if (fd == DIAG_INVALID_FD) return sys_err("socket");
    Socket s(fd);
    if (auto r = s.set_nonblocking(true); !r) return r.error();
    return s;
}

Result<void> Socket::set_nonblocking(bool yes) {
#if defined(_WIN32)
    u_long mode = yes ? 1 : 0;
    if (ioctlsocket(fd_, FIONBIO, &mode) != 0) return sys_err("ioctlsocket");
#else
    int f = fcntl(fd_, F_GETFL, 0);
    if (f < 0) return sys_err("fcntl GETFL");
    f = yes ? (f | O_NONBLOCK) : (f & ~O_NONBLOCK);
    if (fcntl(fd_, F_SETFL, f) < 0) return sys_err("fcntl SETFL");
#endif
    return {};
}

Result<void> Socket::set_reuseaddr(bool yes) {
    int v = yes ? 1 : 0;
    if (setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR,
                   reinterpret_cast<const char*>(&v), sizeof(v)) != 0)
        return sys_err("SO_REUSEADDR");
    return {};
}

Result<void> Socket::set_nodelay(bool yes) {
    int v = yes ? 1 : 0;
    if (setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY,
                   reinterpret_cast<const char*>(&v), sizeof(v)) != 0)
        return sys_err("TCP_NODELAY");
    return {};
}

Result<void> Socket::set_keepalive(bool yes) {
    int v = yes ? 1 : 0;
    if (setsockopt(fd_, SOL_SOCKET, SO_KEEPALIVE,
                   reinterpret_cast<const char*>(&v), sizeof(v)) != 0)
        return sys_err("SO_KEEPALIVE");
    return {};
}

Result<void> Socket::set_broadcast(bool yes) {
    int v = yes ? 1 : 0;
    if (setsockopt(fd_, SOL_SOCKET, SO_BROADCAST,
                   reinterpret_cast<const char*>(&v), sizeof(v)) != 0)
        return sys_err("SO_BROADCAST");
    return {};
}

Result<void> Socket::bind(const Endpoint& ep) {
    sockaddr_storage sa{};
    socklen_t_ len = static_cast<socklen_t_>(ep.to_sockaddr(sa));
    if (::bind(fd_, reinterpret_cast<sockaddr*>(&sa), len) != 0)
        return sys_err("bind");
    return {};
}

Result<void> Socket::listen(int backlog) {
    if (::listen(fd_, backlog) != 0) return sys_err("listen");
    return {};
}

Result<Socket> Socket::accept(Endpoint* peer) {
    sockaddr_storage sa{};
    socklen_t_ len = sizeof(sa);
    diag_fd_t nfd = ::accept(fd_, reinterpret_cast<sockaddr*>(&sa), &len);
    if (nfd == DIAG_INVALID_FD) return sys_err("accept");
    Socket ns(nfd);
    if (auto r = ns.set_nonblocking(true); !r) return r.error();
    if (peer) *peer = Endpoint::from_sockaddr(reinterpret_cast<sockaddr*>(&sa));
    return ns;
}

Result<void> Socket::connect(const Endpoint& ep) {
    sockaddr_storage sa{};
    socklen_t_ len = static_cast<socklen_t_>(ep.to_sockaddr(sa));
    if (::connect(fd_, reinterpret_cast<sockaddr*>(&sa), len) != 0) {
        int e = last_socket_error();
        if (is_in_progress(e)) return Error::system(e, "connect in progress");
        return Error::system(e, "connect: " + socket_error_string(e));
    }
    return {};
}

Result<std::size_t> Socket::send(std::span<const std::byte> data) {
#if defined(_WIN32)
    int n = ::send(fd_, reinterpret_cast<const char*>(data.data()),
                   static_cast<int>(data.size()), 0);
#else
    ssize_t n = ::send(fd_, data.data(), data.size(), 0);
#endif
    if (n < 0) return sys_err("send");
    return static_cast<std::size_t>(n);
}

Result<std::size_t> Socket::recv(std::span<std::byte> out) {
#if defined(_WIN32)
    int n = ::recv(fd_, reinterpret_cast<char*>(out.data()),
                   static_cast<int>(out.size()), 0);
#else
    ssize_t n = ::recv(fd_, out.data(), out.size(), 0);
#endif
    if (n < 0) return sys_err("recv");
    return static_cast<std::size_t>(n);
}

Result<std::size_t> Socket::sendto(std::span<const std::byte> data, const Endpoint& dst) {
    sockaddr_storage sa{};
    socklen_t_ len = static_cast<socklen_t_>(dst.to_sockaddr(sa));
#if defined(_WIN32)
    int n = ::sendto(fd_, reinterpret_cast<const char*>(data.data()),
                     static_cast<int>(data.size()), 0,
                     reinterpret_cast<sockaddr*>(&sa), len);
#else
    ssize_t n = ::sendto(fd_, data.data(), data.size(), 0,
                         reinterpret_cast<sockaddr*>(&sa), len);
#endif
    if (n < 0) return sys_err("sendto");
    return static_cast<std::size_t>(n);
}

Result<std::size_t> Socket::recvfrom(std::span<std::byte> out, Endpoint* src) {
    sockaddr_storage sa{};
    socklen_t_ len = sizeof(sa);
#if defined(_WIN32)
    int n = ::recvfrom(fd_, reinterpret_cast<char*>(out.data()),
                       static_cast<int>(out.size()), 0,
                       reinterpret_cast<sockaddr*>(&sa), &len);
#else
    ssize_t n = ::recvfrom(fd_, out.data(), out.size(), 0,
                           reinterpret_cast<sockaddr*>(&sa), &len);
#endif
    if (n < 0) return sys_err("recvfrom");
    if (src) *src = Endpoint::from_sockaddr(reinterpret_cast<sockaddr*>(&sa));
    return static_cast<std::size_t>(n);
}

Result<void> Socket::get_socket_error() {
    int err = 0;
    socklen_t_ len = sizeof(err);
    if (getsockopt(fd_, SOL_SOCKET, SO_ERROR,
                   reinterpret_cast<char*>(&err), &len) != 0)
        return sys_err("getsockopt SO_ERROR");
    if (err != 0) return Error::system(err, socket_error_string(err));
    return {};
}

Result<Endpoint> Socket::local_endpoint() const {
    sockaddr_storage sa{};
    socklen_t_ len = sizeof(sa);
    if (getsockname(fd_, reinterpret_cast<sockaddr*>(&sa), &len) != 0)
        return sys_err("getsockname");
    return Endpoint::from_sockaddr(reinterpret_cast<sockaddr*>(&sa));
}

Result<Endpoint> Socket::peer_endpoint() const {
    sockaddr_storage sa{};
    socklen_t_ len = sizeof(sa);
    if (getpeername(fd_, reinterpret_cast<sockaddr*>(&sa), &len) != 0)
        return sys_err("getpeername");
    return Endpoint::from_sockaddr(reinterpret_cast<sockaddr*>(&sa));
}

} // namespace diag::net
