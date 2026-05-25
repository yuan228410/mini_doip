// diag/net/tls_openssl.cpp —— OpenSSL backend (built when DIAG_WITH_TLS=ON).
#include "diag/net/tls.hpp"

#if defined(DIAG_WITH_TLS)
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <mutex>

namespace diag::net {

using core::Error;
using core::Result;
using core::Task;

bool tls_available() noexcept { return true; }

namespace {

void ensure_ssl_init() {
    static std::once_flag f;
    std::call_once(f, []{
        SSL_load_error_strings();
        OpenSSL_add_ssl_algorithms();
    });
}

class OpensslCtx : public TlsContext {
public:
    SSL_CTX* ctx = nullptr;
    ~OpensslCtx() override { if (ctx) SSL_CTX_free(ctx); }
};

class OpensslStream final : public TlsStream {
public:
    OpensslStream(Socket s, SSL* ssl) : sock_(std::move(s)), ssl_(ssl) {
        SSL_set_fd(ssl_, static_cast<int>(sock_.fd()));
    }
    ~OpensslStream() override { close(); }

    Task<Result<void>> handshake(IReactor& r) override {
        int mode = is_server_ ? 0 : 1; (void)mode;
        while (true) {
            int rc = is_server_ ? SSL_accept(ssl_) : SSL_connect(ssl_);
            if (rc == 1) co_return Result<void>{};
            int err = SSL_get_error(ssl_, rc);
            if (err == SSL_ERROR_WANT_READ) {
                Error e = co_await AsyncIoAwaiter{&r, sock_.fd(), IoEvent::Read, {}, false};
                if (e.category != core::ErrorCategory::Ok) co_return e;
            } else if (err == SSL_ERROR_WANT_WRITE) {
                Error e = co_await AsyncIoAwaiter{&r, sock_.fd(), IoEvent::Write, {}, false};
                if (e.category != core::ErrorCategory::Ok) co_return e;
            } else {
                co_return Error{core::ErrorCategory::Tls, err, "tls handshake"};
            }
        }
    }

    Task<Result<std::size_t>> read_some(IReactor& r, std::span<std::byte> buf) override {
        while (true) {
            int rc = SSL_read(ssl_, buf.data(), static_cast<int>(buf.size()));
            if (rc > 0) co_return static_cast<std::size_t>(rc);
            int err = SSL_get_error(ssl_, rc);
            if (err == SSL_ERROR_WANT_READ) {
                Error e = co_await AsyncIoAwaiter{&r, sock_.fd(), IoEvent::Read, {}, false};
                if (e.category != core::ErrorCategory::Ok) co_return e;
            } else if (err == SSL_ERROR_WANT_WRITE) {
                Error e = co_await AsyncIoAwaiter{&r, sock_.fd(), IoEvent::Write, {}, false};
                if (e.category != core::ErrorCategory::Ok) co_return e;
            } else if (err == SSL_ERROR_ZERO_RETURN) {
                co_return std::size_t{0};
            } else {
                co_return Error{core::ErrorCategory::Tls, err, "tls read"};
            }
        }
    }

    Task<Result<std::size_t>> write_all(IReactor& r, std::span<const std::byte> buf) override {
        std::size_t off = 0;
        while (off < buf.size()) {
            int rc = SSL_write(ssl_, buf.data() + off,
                               static_cast<int>(buf.size() - off));
            if (rc > 0) { off += static_cast<std::size_t>(rc); continue; }
            int err = SSL_get_error(ssl_, rc);
            if (err == SSL_ERROR_WANT_READ) {
                Error e = co_await AsyncIoAwaiter{&r, sock_.fd(), IoEvent::Read, {}, false};
                if (e.category != core::ErrorCategory::Ok) co_return e;
            } else if (err == SSL_ERROR_WANT_WRITE) {
                Error e = co_await AsyncIoAwaiter{&r, sock_.fd(), IoEvent::Write, {}, false};
                if (e.category != core::ErrorCategory::Ok) co_return e;
            } else {
                co_return Error{core::ErrorCategory::Tls, err, "tls write"};
            }
        }
        co_return off;
    }

    void close() override {
        if (ssl_) { SSL_shutdown(ssl_); SSL_free(ssl_); ssl_ = nullptr; }
    }

    bool is_server_ = false;
private:
    Socket sock_;
    SSL*   ssl_ = nullptr;
};

std::unique_ptr<OpensslCtx> make_ctx(const TlsConfig& cfg, bool server) {
    ensure_ssl_init();
    auto h = std::make_unique<OpensslCtx>();
    h->ctx = SSL_CTX_new(server ? TLS_server_method() : TLS_client_method());
    if (!h->ctx) return nullptr;
    SSL_CTX_set_min_proto_version(h->ctx, TLS1_2_VERSION);
    if (!cfg.ca_file.empty())
        SSL_CTX_load_verify_locations(h->ctx, cfg.ca_file.c_str(), nullptr);
    if (!cfg.cert_file.empty())
        SSL_CTX_use_certificate_file(h->ctx, cfg.cert_file.c_str(), SSL_FILETYPE_PEM);
    if (!cfg.key_file.empty())
        SSL_CTX_use_PrivateKey_file(h->ctx, cfg.key_file.c_str(), SSL_FILETYPE_PEM);
    if (cfg.verify_peer)
        SSL_CTX_set_verify(h->ctx,
            server ? (SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT)
                   : SSL_VERIFY_PEER, nullptr);
    return h;
}

} // namespace

Result<std::unique_ptr<TlsContext>> TlsContext::create_client(const TlsConfig& cfg) {
    auto c = make_ctx(cfg, false);
    if (!c) return Error{core::ErrorCategory::Tls, 0, "SSL_CTX_new failed"};
    return std::unique_ptr<TlsContext>(c.release());
}
Result<std::unique_ptr<TlsContext>> TlsContext::create_server(const TlsConfig& cfg) {
    auto c = make_ctx(cfg, true);
    if (!c) return Error{core::ErrorCategory::Tls, 0, "SSL_CTX_new failed"};
    return std::unique_ptr<TlsContext>(c.release());
}

Result<std::unique_ptr<TlsStream>>
make_tls_stream(TlsContext& ctx, Socket sock, bool as_server) {
    auto& oc = static_cast<OpensslCtx&>(ctx);
    SSL* s = SSL_new(oc.ctx);
    if (!s) return Error{core::ErrorCategory::Tls, 0, "SSL_new"};
    auto stream = std::make_unique<OpensslStream>(std::move(sock), s);
    stream->is_server_ = as_server;
    return std::unique_ptr<TlsStream>(stream.release());
}

} // namespace diag::net
#endif // DIAG_WITH_TLS
