// tools/ecu_sim/main.cpp —— minimal ECU simulator.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "ini.hpp"
#include "diag/core/logger.hpp"
#include "diag/doip/server.hpp"
#include "diag/net/reactor.hpp"
#include "diag/uds/server.hpp"

using namespace diag;

namespace {

std::vector<std::byte> parse_hex_val(const std::string& s) {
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

uint32_t parse_u32(const std::string& s) {
    return static_cast<uint32_t>(std::strtoul(s.c_str(), nullptr, 0));
}

std::array<uint8_t, 17> to_arr17(const std::string& s) {
    std::array<uint8_t, 17> a{};
    std::size_t n = std::min<std::size_t>(17, s.size());
    for (std::size_t i = 0; i < n; ++i) a[i] = static_cast<uint8_t>(s[i]);
    return a;
}

std::array<uint8_t, 6> parse_mac(const std::string& s) {
    std::array<uint8_t, 6> a{};
    auto v = parse_hex_val(s);
    for (std::size_t i = 0; i < std::min<std::size_t>(6, v.size()); ++i)
        a[i] = static_cast<uint8_t>(v[i]);
    return a;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: ecu_sim <config.ini>\n"); return 2; }
    ecu_sim::IniFile ini;
    if (!ini.load(argv[1])) { std::fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }

    auto& e = ini.sections["ecu"];
    doip::ServerConfig scfg;
    scfg.logical_address = static_cast<uint16_t>(parse_u32(e["logical_address"]));
    scfg.vin = to_arr17(e["vin"]);
    scfg.eid = parse_mac(e["eid"]);
    scfg.gid = parse_mac(e["gid"]);
    auto tcp = net::Endpoint::parse(e.count("bind") ? e["bind"] : std::string("0.0.0.0"),
                                    doip::kPortTcp);
    auto udp = net::Endpoint::parse(e.count("bind") ? e["bind"] : std::string("0.0.0.0"),
                                    doip::kPortUdp);
    if (!tcp || !udp) { std::fprintf(stderr, "bad bind addr\n"); return 1; }
    scfg.listen_tcp = *tcp;
    scfg.listen_udp = *udp;

    auto reactor = net::make_reactor();
    uds::UdsServer uds_server;

    // DIDs: [did.0xF190] type=ascii value=....
    for (auto& sec : ini.sections_order) {
        if (sec.rfind("did.", 0) != 0) continue;
        uint16_t did = static_cast<uint16_t>(parse_u32(sec.substr(4)));
        auto& m = ini.sections[sec];
        std::string type = m.count("type") ? m["type"] : "bytes";
        std::string val  = m.count("value") ? m["value"] : "";
        std::vector<std::byte> bytes;
        if (type == "ascii") {
            bytes.resize(val.size());
            std::memcpy(bytes.data(), val.data(), val.size());
        } else {
            bytes = parse_hex_val(val);
        }
        uds::DidReader rd{ [bytes]() { return bytes; } };
        uds::DidWriter wr{ [](std::span<const std::byte>) { return true; } };
        uds_server.register_did(did, std::move(rd), std::move(wr));
    }

    // Routines: [routine.0x0203] result=00 11 22
    for (auto& sec : ini.sections_order) {
        if (sec.rfind("routine.", 0) != 0) continue;
        uint16_t rid = static_cast<uint16_t>(parse_u32(sec.substr(8)));
        auto result = parse_hex_val(ini.sections[sec]["result"]);
        uds::RoutineImpl ri{[result](uds::RoutineControlType, std::span<const std::byte>) {
            return result;
        }};
        uds_server.register_routine(rid, std::move(ri));
    }

    // Simple XOR security backend if configured.
    if (ini.sections.count("security")) {
        auto& s = ini.sections["security"];
        auto key = parse_hex_val(s["key"]);
        uds::SecurityBackend sb;
        sb.seed = [](uint8_t) -> std::vector<std::byte> {
            return { std::byte{0x12}, std::byte{0x34}, std::byte{0x56}, std::byte{0x78} };
        };
        sb.verify = [key](uint8_t, std::span<const std::byte> provided) {
            static std::array<std::byte, 4> seed = {
                std::byte{0x12}, std::byte{0x34}, std::byte{0x56}, std::byte{0x78} };
            if (provided.size() != 4 || key.size() != 4) return false;
            for (int i = 0; i < 4; ++i) {
                auto xored = static_cast<uint8_t>(seed[i]) ^ static_cast<uint8_t>(key[i]);
                if (static_cast<uint8_t>(provided[i]) != xored) return false;
            }
            return true;
        };
        uds_server.set_security_backend(sb);
    }

    // Trivial in-memory flash backend.
    auto flash = std::make_shared<std::vector<std::byte>>();
    uds::FlashBackend fb;
    fb.begin = [flash](uint32_t, uint32_t sz) { flash->reserve(sz); flash->clear(); return true; };
    fb.write = [flash](uint8_t, std::span<const std::byte> d) {
        flash->insert(flash->end(), d.begin(), d.end());
        return true;
    };
    fb.finish = []{ return true; };
    uds_server.set_flash_backend(fb);

    doip::DoipServer doip_server(*reactor, scfg, uds_server);
    auto start = doip_server.start();
    reactor->post([h = start.handle()]{ h.resume(); });
    while (!start.done()) reactor->poll(std::chrono::milliseconds(50));
    auto sr = start.handle().promise().value.value();
    if (!sr) { std::fprintf(stderr, "start failed: %s\n", sr.error().message.c_str()); return 1; }

    std::fprintf(stderr,
        "ecu_sim up (logical=0x%04X) on %s — DoIP TCP %u / UDP %u. Ctrl-C to stop.\n",
        scfg.logical_address, scfg.listen_tcp.to_string().c_str(),
        doip::kPortTcp, doip::kPortUdp);

    reactor->run();
    return 0;
}
