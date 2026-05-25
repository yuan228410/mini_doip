#pragma once
// diag/net/socket.hpp —— cross-platform non-blocking socket wrapper.

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include "diag/core/result.hpp"
#include "endpoint.hpp"

#if defined(_WIN32)
  #include <winsock2.h>
  using diag_fd_t = SOCKET;
  #define DIAG_INVALID_FD INVALID_SOCKET
#else
  using diag_fd_t = int;
  #define DIAG_INVALID_FD (-1)
#endif

namespace diag::net {

enum class SockType { Tcp, Udp };

class Socket {
public:
    Socket() = default;
    explicit Socket(diag_fd_t fd) : fd_(fd) {}
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& o) noexcept : fd_(o.fd_) { o.fd_ = DIAG_INVALID_FD; }
    Socket& operator=(Socket&& o) noexcept {
        if (this != &o) { close(); fd_ = o.fd_; o.fd_ = DIAG_INVALID_FD; }
        return *this;
    }
    ~Socket() { close(); }

    diag_fd_t fd() const noexcept { return fd_; }
    bool valid() const noexcept { return fd_ != DIAG_INVALID_FD; }
    void close() noexcept;
    diag_fd_t release() noexcept { auto f = fd_; fd_ = DIAG_INVALID_FD; return f; }

    static core::Result<Socket> create(Endpoint::Family fam, SockType type);

    core::Result<void> set_nonblocking(bool yes);
    core::Result<void> set_reuseaddr(bool yes);
    core::Result<void> set_nodelay(bool yes);
    core::Result<void> set_keepalive(bool yes);
    core::Result<void> set_broadcast(bool yes);

    core::Result<void> bind(const Endpoint& ep);
    core::Result<void> listen(int backlog = 128);
    // Returns EAGAIN/WOULDBLOCK signalled as Error category=System code=EAGAIN_CODE.
    core::Result<Socket> accept(Endpoint* peer = nullptr);

    // Non-blocking connect; returns ok if completed, or Error{System, EINPROGRESS_CODE}.
    core::Result<void> connect(const Endpoint& ep);

    core::Result<std::size_t> send(std::span<const std::byte> data);
    core::Result<std::size_t> recv(std::span<std::byte> out);

    core::Result<std::size_t> sendto(std::span<const std::byte> data, const Endpoint& dst);
    core::Result<std::size_t> recvfrom(std::span<std::byte> out, Endpoint* src);

    // Error from SO_ERROR after async connect completion.
    core::Result<void> get_socket_error();

    core::Result<Endpoint> local_endpoint() const;
    core::Result<Endpoint> peer_endpoint() const;

private:
    diag_fd_t fd_ = DIAG_INVALID_FD;
};

// Cross-platform errno fetch.
int last_socket_error() noexcept;
bool is_would_block(int err) noexcept;
bool is_in_progress(int err) noexcept;
std::string socket_error_string(int err);

// One-time global init (WSAStartup on Windows, ignore elsewhere).
void socket_init();

} // namespace diag::net
