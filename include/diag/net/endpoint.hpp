#pragma once
// diag/net/endpoint.hpp

#include <cstdint>
#include <string>
#include <string_view>
#include <array>
#include <optional>

#if defined(_WIN32)
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
#endif

namespace diag::net {

struct Endpoint {
    enum class Family : uint8_t { V4, V6 };
    Family   family = Family::V4;
    std::array<uint8_t, 16> addr{};   // V4 uses first 4 bytes
    uint16_t port   = 0;
    uint32_t scope  = 0;              // IPv6 scope id

    static std::optional<Endpoint> parse(std::string_view host, uint16_t port);
    std::string to_string() const;

    // Populate a sockaddr_storage; returns socklen_t.
    int to_sockaddr(sockaddr_storage& out) const;
    static Endpoint from_sockaddr(const sockaddr* sa);
};

} // namespace diag::net
