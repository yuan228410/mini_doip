// examples/ecu_minimal.cpp —— minimal ECU on 127.0.0.1:13400 responding to VIN reads.
#include "diag/doip/server.hpp"
#include "diag/net/reactor.hpp"
#include "diag/uds/server.hpp"
#include <cstdio>

using namespace diag;

int main() {
    auto reactor = net::make_reactor();
    uds::UdsServer usrv;
    const char* VIN = "WVWZZZ1KZAM000001";
    std::vector<std::byte> vin(reinterpret_cast<const std::byte*>(VIN),
                               reinterpret_cast<const std::byte*>(VIN) + 17);
    usrv.register_did(0xF190,
        uds::DidReader{[vin]{ return vin; }},
        uds::DidWriter{[](std::span<const std::byte>){ return true; }});

    doip::ServerConfig cfg;
    cfg.listen_tcp = net::Endpoint::parse("0.0.0.0", doip::kPortTcp).value();
    cfg.listen_udp = net::Endpoint::parse("0.0.0.0", doip::kPortUdp).value();
    cfg.logical_address = 0x1234;
    doip::DoipServer dsrv(*reactor, cfg, usrv);

    auto st = dsrv.start();
    reactor->post([h = st.handle()]{ h.resume(); });
    while (!st.done()) reactor->poll(std::chrono::milliseconds(20));
    auto sr = st.handle().promise().value.value();
    if (!sr) { std::fprintf(stderr, "%s\n", sr.error().message.c_str()); return 1; }
    std::fprintf(stderr, "ecu_minimal listening on :13400\n");
    reactor->run();
    return 0;
}
