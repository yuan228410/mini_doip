// tools/doipctl/main.cpp —— DoIP/UDS diagnostic CLI.

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "diag/core/logger.hpp"
#include "diag/doip/client.hpp"
#include "diag/doip/discovery.hpp"
#include "diag/net/reactor.hpp"
#include "diag/pcap/pcap.hpp"
#include "diag/uds/client.hpp"
#include "diag/uds/services.hpp"

using namespace diag;

namespace {

struct Args {
    std::string              host;
    uint16_t                 port = doip::kPortTcp;
    uint16_t                 udp_port = doip::kPortUdp;
    uint16_t                 source = 0x0E80;
    uint16_t                 target = 0x0E00;
    std::chrono::milliseconds timeout{2000};
    std::string              iface;
    bool                     json = false;
    bool                     tls  = false;
    std::vector<std::string> rest;
};

void print_usage() {
    std::fprintf(stderr, R"usage(Usage: doipctl [global-opts] <command> [args]

Global options:
  --host <ip>            ECU IP
  --port <n>             TCP port (default 13400)
  --source 0xNNNN        tester logical address (default 0x0E80)
  --target 0xNNNN        ECU logical address    (default 0x0E00)
  --timeout <ms>         I/O timeout (default 2000)
  --iface <name>         broadcast interface (discover only)
  --tls                  use DoIP over TLS (port 3496)
  --json                 machine-readable output (where supported)
  -v --verbose           enable debug logging

Commands:
  discover [--broadcast 255.255.255.255]
  session   <default|programming|extended>
  read      <DID-hex> [DID-hex ...]
  write     <DID-hex> <hex-bytes>
  tester-present
  ecu-reset <hard|soft|key>
  dtc       report-by-status-mask <mask-hex>
  routine   <start|stop|results> <RID-hex> [hex-bytes]
  replay    <file.pcap>
)usage");
}

bool parse_u16(std::string_view s, uint16_t& out) {
    int base = 10;
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s.remove_prefix(2); base = 16;
    }
    uint32_t tmp = 0;
    auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), tmp, base);
    if (ec != std::errc{} || tmp > 0xFFFF) return false;
    out = static_cast<uint16_t>(tmp);
    return true;
}

std::vector<std::byte> parse_hex(std::string_view s) {
    std::vector<std::byte> out;
    uint8_t cur = 0; int n = 0;
    for (char c : s) {
        if (c == ' ' || c == ':' || c == ',') continue;
        int v = -1;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        if (v < 0) return {};
        cur = static_cast<uint8_t>((cur << 4) | v);
        if (++n == 2) { out.push_back(std::byte{cur}); cur = 0; n = 0; }
    }
    return out;
}

std::string hex_str(std::span<const std::byte> s) {
    static const char* H = "0123456789ABCDEF";
    std::string o; o.reserve(s.size() * 3);
    for (auto b : s) {
        auto v = static_cast<uint8_t>(b);
        o.push_back(H[v >> 4]); o.push_back(H[v & 0xF]); o.push_back(' ');
    }
    if (!o.empty()) o.pop_back();
    return o;
}

int cmd_discover(Args& a) {
    auto reactor = net::make_reactor();
    auto bind_ep = net::Endpoint::parse("0.0.0.0", 0).value();
    auto bcast   = net::Endpoint::parse(a.host.empty() ? "255.255.255.255" : a.host,
                                        a.udp_port).value();
    auto task = doip::discover(*reactor, bind_ep, bcast, a.timeout);
    reactor->post([h = task.handle()]{ h.resume(); });
    while (!task.done()) reactor->poll(std::chrono::milliseconds(100));
    auto list = task.handle().promise().value.value();
    std::printf("found %zu entity(ies):\n", list.size());
    for (auto& e : list) {
        std::printf("  %s  logical=0x%04X vin=%.17s\n",
                    e.source.to_string().c_str(),
                    e.announce.logical_address,
                    reinterpret_cast<const char*>(e.announce.vin.data()));
    }
    return 0;
}

struct Session {
    std::unique_ptr<net::IReactor> reactor;
    std::unique_ptr<doip::DoipClient> doip;
    std::unique_ptr<uds::UdsClient> uds;

    bool open(Args& a) {
        reactor = net::make_reactor();
        auto ep = net::Endpoint::parse(a.host, a.tls ? doip::kPortTcpTls : a.port);
        if (!ep) { std::fprintf(stderr, "bad host\n"); return false; }
        doip::ClientConfig cfg;
        cfg.entity_endpoint = *ep;
        cfg.source_address = a.source;
        cfg.target_address = a.target;
        cfg.recv_timeout = a.timeout;
        doip = std::make_unique<doip::DoipClient>(*reactor, cfg);
        uds  = std::make_unique<uds::UdsClient>(*doip);
        auto ct = doip->connect();
        reactor->post([h = ct.handle()]{ h.resume(); });
        while (!ct.done()) reactor->poll(std::chrono::milliseconds(50));
        auto cr = ct.handle().promise().value.value();
        if (!cr) { std::fprintf(stderr, "connect: %s\n", cr.error().message.c_str()); return false; }
        auto at = doip->activate_routing();
        reactor->post([h = at.handle()]{ h.resume(); });
        while (!at.done()) reactor->poll(std::chrono::milliseconds(50));
        auto ar = at.handle().promise().value.value();
        if (!ar) { std::fprintf(stderr, "activate: %s\n", ar.error().message.c_str()); return false; }
        return true;
    }

    uds::Response run_uds(core::Task<core::Result<uds::Response>>&& t) {
        reactor->post([h = t.handle()]{ h.resume(); });
        while (!t.done()) reactor->poll(std::chrono::milliseconds(50));
        auto rr = t.handle().promise().value.value();
        if (!rr) {
            std::fprintf(stderr, "uds: %s\n", rr.error().message.c_str());
            return uds::Response{};
        }
        return rr.value();
    }
};

void print_uds(const uds::Response& r) {
    if (r.negative) {
        std::printf("NRC 0x%02X (%s) for SID 0x%02X\n",
                    static_cast<uint8_t>(r.nrc), uds::to_string(r.nrc), r.orig_sid);
    } else {
        std::printf("SID 0x%02X data: %s\n", r.sid, hex_str(r.data).c_str());
    }
}

int cmd_session(Args& a) {
    if (a.rest.size() < 2) { print_usage(); return 2; }
    auto s = a.rest[1];
    uds::SessionType t = uds::SessionType::Default;
    if (s == "default")     t = uds::SessionType::Default;
    else if (s == "programming") t = uds::SessionType::Programming;
    else if (s == "extended")    t = uds::SessionType::Extended;
    else { std::fprintf(stderr, "unknown session\n"); return 2; }
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->diagnostic_session_control(t));
    print_uds(resp);
    return 0;
}

int cmd_read(Args& a) {
    if (a.rest.size() < 2) { print_usage(); return 2; }
    std::vector<uint16_t> dids;
    for (std::size_t i = 1; i < a.rest.size(); ++i) {
        uint16_t d; if (!parse_u16(a.rest[i], d)) { std::fprintf(stderr, "bad DID\n"); return 2; }
        dids.push_back(d);
    }
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->read_data_by_identifier(dids));
    print_uds(resp);
    return 0;
}

int cmd_write(Args& a) {
    if (a.rest.size() < 3) { print_usage(); return 2; }
    uint16_t d; if (!parse_u16(a.rest[1], d)) return 2;
    auto data = parse_hex(a.rest[2]);
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->write_data_by_identifier(d, data));
    print_uds(resp);
    return 0;
}

int cmd_tester_present(Args& a) {
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->tester_present());
    print_uds(resp); return 0;
}

int cmd_ecu_reset(Args& a) {
    if (a.rest.size() < 2) return 2;
    auto k = a.rest[1];
    uds::ResetType t = uds::ResetType::HardReset;
    if (k == "hard") t = uds::ResetType::HardReset;
    else if (k == "soft") t = uds::ResetType::SoftReset;
    else if (k == "key") t = uds::ResetType::KeyOffOnReset;
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->ecu_reset(t));
    print_uds(resp); return 0;
}

int cmd_dtc(Args& a) {
    if (a.rest.size() < 3) return 2;
    if (a.rest[1] != "report-by-status-mask") return 2;
    uint16_t m; if (!parse_u16(a.rest[2], m)) return 2;
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->read_dtc_information_by_status_mask(
        static_cast<uint8_t>(m)));
    print_uds(resp); return 0;
}

int cmd_routine(Args& a) {
    if (a.rest.size() < 3) return 2;
    uds::RoutineControlType op;
    if      (a.rest[1] == "start")   op = uds::RoutineControlType::StartRoutine;
    else if (a.rest[1] == "stop")    op = uds::RoutineControlType::StopRoutine;
    else if (a.rest[1] == "results") op = uds::RoutineControlType::RequestRoutineResults;
    else return 2;
    uint16_t rid; if (!parse_u16(a.rest[2], rid)) return 2;
    std::vector<std::byte> data;
    if (a.rest.size() >= 4) data = parse_hex(a.rest[3]);
    Session sn; if (!sn.open(a)) return 1;
    auto resp = sn.run_uds(sn.uds->routine_control(op, rid, data));
    print_uds(resp); return 0;
}

int cmd_replay(Args& a) {
    if (a.rest.size() < 2) return 2;
    pcap::PcapReader r;
    if (!r.open(a.rest[1])) { std::fprintf(stderr, "cannot open pcap\n"); return 1; }
    pcap::PacketHeader h;
    std::vector<std::byte> pkt;
    std::size_t n = 0;
    while (r.next(h, pkt)) {
        auto l4 = pcap::parse_ethernet_ip_l4(pkt);
        if (!l4) continue;
        if (l4->src_port != doip::kPortTcp && l4->dst_port != doip::kPortTcp &&
            l4->src_port != doip::kPortUdp && l4->dst_port != doip::kPortUdp &&
            l4->src_port != doip::kPortTcpTls && l4->dst_port != doip::kPortTcpTls) continue;
        auto note = pcap::annotate_doip(l4->payload);
        std::printf("[%u.%06u] %s\n", h.ts_sec, h.ts_usec, note.c_str());
        ++n;
    }
    std::printf("parsed %zu DoIP packets\n", n);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    Args a;
    std::vector<std::string> positional;
    for (int i = 1; i < argc; ++i) {
        std::string s = argv[i];
        if (s == "--host" && i + 1 < argc)        a.host = argv[++i];
        else if (s == "--port" && i + 1 < argc)   parse_u16(argv[++i], a.port);
        else if (s == "--source" && i + 1 < argc) parse_u16(argv[++i], a.source);
        else if (s == "--target" && i + 1 < argc) parse_u16(argv[++i], a.target);
        else if (s == "--timeout" && i + 1 < argc) {
            int ms = std::atoi(argv[++i]); a.timeout = std::chrono::milliseconds(ms);
        }
        else if (s == "--iface" && i + 1 < argc)  a.iface = argv[++i];
        else if (s == "--tls")                    a.tls = true;
        else if (s == "--json")                   a.json = true;
        else if (s == "-v" || s == "--verbose")
            core::Logger::instance().set_level(core::LogLevel::Debug);
        else if (s == "-h" || s == "--help") { print_usage(); return 0; }
        else positional.push_back(std::move(s));
    }
    if (positional.empty()) { print_usage(); return 2; }
    a.rest = positional;

    const auto& cmd = a.rest[0];
    if      (cmd == "discover")         return cmd_discover(a);
    else if (cmd == "session")          return cmd_session(a);
    else if (cmd == "read")             return cmd_read(a);
    else if (cmd == "write")            return cmd_write(a);
    else if (cmd == "tester-present")   return cmd_tester_present(a);
    else if (cmd == "ecu-reset")        return cmd_ecu_reset(a);
    else if (cmd == "dtc")              return cmd_dtc(a);
    else if (cmd == "routine")          return cmd_routine(a);
    else if (cmd == "replay")           return cmd_replay(a);
    else { print_usage(); return 2; }
}
