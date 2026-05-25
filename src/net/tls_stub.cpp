// diag/net/tls_stub.cpp —— built when DIAG_WITH_TLS is OFF.
#include "diag/net/tls.hpp"

namespace diag::net {

using core::Error;
using core::Result;

bool tls_available() noexcept { return false; }

Result<std::unique_ptr<TlsContext>> TlsContext::create_client(const TlsConfig&) {
    return Error::invalid("TLS support not compiled (rebuild with -DDIAG_WITH_TLS=ON)");
}
Result<std::unique_ptr<TlsContext>> TlsContext::create_server(const TlsConfig&) {
    return Error::invalid("TLS support not compiled (rebuild with -DDIAG_WITH_TLS=ON)");
}
Result<std::unique_ptr<TlsStream>>
make_tls_stream(TlsContext&, Socket, bool) {
    return Error::invalid("TLS support not compiled");
}

} // namespace diag::net
