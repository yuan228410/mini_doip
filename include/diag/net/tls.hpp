#pragma once
// diag/net/tls.hpp —— thin TLS stream interface; implementation chosen at build time.

#include <memory>
#include "diag/core/result.hpp"
#include "diag/core/task.hpp"
#include "socket.hpp"
#include "reactor.hpp"

namespace diag::net {

struct TlsConfig {
    std::string ca_file;     // trust store (PEM)
    std::string cert_file;   // client/server cert (PEM)
    std::string key_file;    // private key (PEM)
    std::string alpn;        // optional ALPN, e.g. "doip/1"
    bool        verify_peer = true;
    std::string sni;         // server name indication
};

class TlsContext {
public:
    static core::Result<std::unique_ptr<TlsContext>> create_client(const TlsConfig&);
    static core::Result<std::unique_ptr<TlsContext>> create_server(const TlsConfig&);
    virtual ~TlsContext() = default;
};

class TlsStream {
public:
    virtual ~TlsStream() = default;
    virtual core::Task<core::Result<void>>        handshake(IReactor&) = 0;
    virtual core::Task<core::Result<std::size_t>> read_some(IReactor&, std::span<std::byte>) = 0;
    virtual core::Task<core::Result<std::size_t>> write_all(IReactor&, std::span<const std::byte>) = 0;
    virtual void close() = 0;
};

// Wrap an existing non-blocking Socket into a TlsStream.
core::Result<std::unique_ptr<TlsStream>>
make_tls_stream(TlsContext& ctx, Socket sock, bool as_server);

bool tls_available() noexcept;

} // namespace diag::net
