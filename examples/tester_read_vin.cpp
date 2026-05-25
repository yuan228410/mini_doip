// examples/tester_read_vin.cpp
#include "diag/doip/client.hpp"
#include "diag/net/reactor.hpp"
#include "diag/uds/client.hpp"
#include <cstdio>

using namespace diag;

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: tester_read_vin <ecu-ip> [port]\n"); return 2; }
    uint16_t port = static_cast<uint16_t>(argc >= 3 ? std::atoi(argv[2]) : doip::kPortTcp);
    auto reactor = net::make_reactor();
    doip::ClientConfig cfg;
    cfg.entity_endpoint = net::Endpoint::parse(argv[1], port).value();
    cfg.target_address = 0x1234;
    doip::DoipClient dc(*reactor, cfg);
    uds::UdsClient uc(dc);

    auto drive = [&](auto&& t) {
        reactor->post([h = t.handle()]{ h.resume(); });
        while (!t.done()) reactor->poll(std::chrono::milliseconds(20));
        return t.handle().promise().value.value();
    };
    if (!drive(dc.connect())) { std::fprintf(stderr, "connect failed\n"); return 1; }
    if (!drive(dc.activate_routing())) { std::fprintf(stderr, "activate failed\n"); return 1; }
    auto resp = drive(uc.read_data_by_identifier(0xF190));
    if (!resp || resp.value().negative) { std::fprintf(stderr, "read VIN failed\n"); return 1; }
    const auto& d = resp.value().data;
    std::printf("VIN = %.*s\n", static_cast<int>(d.size() - 2),
                reinterpret_cast<const char*>(d.data() + 2));
    return 0;
}
