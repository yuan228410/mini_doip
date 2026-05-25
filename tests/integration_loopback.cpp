// tests/integration_loopback.cpp —— end-to-end loopback tester ↔ ECU.
//
// Brings up a DoIP+UDS server on a fixed loopback port and drives a UDS client
// through session/read/write/routine sequences.

#include "tiny_test.hpp"
#include "diag/core/logger.hpp"
#include "diag/doip/client.hpp"
#include "diag/doip/server.hpp"
#include "diag/net/reactor.hpp"
#include "diag/uds/client.hpp"
#include "diag/uds/server.hpp"

#include <thread>
#include <atomic>

using namespace diag;

namespace {
constexpr uint16_t kTestPort = 31400;
}

TINY_TEST(Integration, SessionReadWriteRoutine) {
    core::Logger::instance().set_level(core::LogLevel::Warn);

    // Server thread
    std::atomic<bool> server_ready{false};
    std::atomic<bool> stop_flag{false};
    std::thread sthr([&]{
        auto reactor = net::make_reactor();
        uds::UdsServer usrv;
        const char* VIN = "WVWZZZ1KZAM000001";
        std::vector<std::byte> vin(reinterpret_cast<const std::byte*>(VIN),
                                   reinterpret_cast<const std::byte*>(VIN) + 17);
        usrv.register_did(0xF190,
            uds::DidReader{[vin]{ return vin; }},
            uds::DidWriter{[](std::span<const std::byte>){ return true; }});
        usrv.register_routine(0x0203,
            uds::RoutineImpl{[](uds::RoutineControlType, std::span<const std::byte>){
                return std::vector<std::byte>{ std::byte{0x00} };
            }});

        doip::ServerConfig cfg;
        cfg.listen_tcp = net::Endpoint::parse("127.0.0.1", kTestPort).value();
        cfg.listen_udp = net::Endpoint::parse("127.0.0.1", kTestPort).value();
        cfg.logical_address = 0x1234;
        doip::DoipServer dsrv(*reactor, cfg, usrv);

        auto st = dsrv.start();
        reactor->post([h = st.handle()]{ h.resume(); });
        while (!st.done()) reactor->poll(std::chrono::milliseconds(20));
        auto sr = st.handle().promise().value.value();
        if (!sr) { server_ready = true; return; }
        server_ready = true;

        while (!stop_flag.load()) reactor->poll(std::chrono::milliseconds(50));
        dsrv.stop();
    });

    while (!server_ready.load()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    // Client
    auto reactor = net::make_reactor();
    doip::ClientConfig cc;
    cc.entity_endpoint = net::Endpoint::parse("127.0.0.1", kTestPort).value();
    cc.target_address = 0x1234;
    cc.source_address = 0x0E80;
    doip::DoipClient dc(*reactor, cc);
    uds::UdsClient uc(dc);

    auto run = [&](auto&& t) {
        reactor->post([h = t.handle()]{ h.resume(); });
        while (!t.done()) reactor->poll(std::chrono::milliseconds(20));
        return t.handle().promise().value.value();
    };

    auto cr = run(dc.connect());
    ASSERT_TRUE(bool(cr));
    auto ar = run(dc.activate_routing());
    ASSERT_TRUE(bool(ar));

    auto s = run(uc.diagnostic_session_control(uds::SessionType::Extended));
    ASSERT_TRUE(bool(s)); ASSERT_FALSE(s.value().negative);

    auto rd = run(uc.read_data_by_identifier(0xF190));
    ASSERT_TRUE(bool(rd)); ASSERT_FALSE(rd.value().negative);
    // Payload: 2-byte DID + 17 bytes VIN
    ASSERT_EQ(rd.value().data.size(), size_t(19));

    uint8_t ascii[] = {'T','E','S','T','1','2','3','4','5','6','7','8','9','0','A','B','C'};
    auto wr = run(uc.write_data_by_identifier(0xF190,
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(ascii), 17)));
    ASSERT_TRUE(bool(wr)); ASSERT_FALSE(wr.value().negative);

    auto rt = run(uc.routine_control(uds::RoutineControlType::StartRoutine, 0x0203));
    ASSERT_TRUE(bool(rt)); ASSERT_FALSE(rt.value().negative);

    stop_flag = true;
    sthr.join();
}

int main() { return tiny_test::run_all(); }
