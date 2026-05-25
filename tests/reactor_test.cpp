// tests/reactor_test.cpp —— loopback TCP echo using the reactor.

#include "tiny_test.hpp"
#include "diag/net/reactor.hpp"
#include "diag/net/socket.hpp"
#include "diag/core/task.hpp"

#include <chrono>
#include <thread>

using namespace diag;

TINY_TEST(Reactor, LoopbackEcho) {
    auto reactor = net::make_reactor();
    ASSERT_TRUE(reactor != nullptr);

    // Bind a listening TCP socket on 127.0.0.1:0.
    auto ls_r = net::Socket::create(net::Endpoint::Family::V4, net::SockType::Tcp);
    ASSERT_TRUE(bool(ls_r));
    auto listener = std::move(ls_r).value();
    (void)listener.set_reuseaddr(true);
    auto bep = net::Endpoint::parse("127.0.0.1", 0).value();
    ASSERT_TRUE(bool(listener.bind(bep)));
    ASSERT_TRUE(bool(listener.listen()));
    auto local = listener.local_endpoint().value();

    std::string got;
    auto server_task = [&]() -> core::Task<void> {
        net::Endpoint peer;
        auto ar = co_await net::async_accept(*reactor, listener, &peer,
                                             std::chrono::milliseconds(1000));
        if (!ar) co_return;
        auto conn = std::move(ar).value();
        std::byte buf[32];
        auto rr = co_await net::async_read_some(*reactor, conn, buf,
                                                std::chrono::milliseconds(1000));
        if (!rr) co_return;
        got.assign(reinterpret_cast<char*>(buf), rr.value());
        (void)co_await net::async_write_all(*reactor, conn,
            std::span<const std::byte>(buf, rr.value()),
            std::chrono::milliseconds(1000));
        reactor->stop();
        co_return;
    };
    auto client_task = [&]() -> core::Task<void> {
        auto cr = net::Socket::create(net::Endpoint::Family::V4, net::SockType::Tcp);
        auto cs = std::move(cr).value();
        (void)co_await net::async_connect(*reactor, cs, local,
                                          std::chrono::milliseconds(1000));
        const char* msg = "hello";
        (void)co_await net::async_write_all(*reactor, cs,
            std::as_bytes(std::span<const char>(msg, 5)),
            std::chrono::milliseconds(1000));
        std::byte buf[16];
        (void)co_await net::async_read_some(*reactor, cs, buf,
            std::chrono::milliseconds(1000));
        co_return;
    };

    auto st = server_task();
    auto ct = client_task();
    // Resume both
    st.handle().resume();
    ct.handle().resume();
    reactor->run();

    ASSERT_EQ(got, std::string("hello"));
}

int main() { return tiny_test::run_all(); }
