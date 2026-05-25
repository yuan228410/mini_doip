// diag/doip/discovery.cpp
#include "diag/doip/discovery.hpp"
#include "diag/doip/codec.hpp"

namespace diag::doip {

using core::Task;

Task<std::vector<DiscoveredEntity>>
discover(net::IReactor& r,
         const net::Endpoint& bind_ep,
         const net::Endpoint& broadcast_ep,
         std::chrono::milliseconds window,
         uint8_t protocol) {
    std::vector<DiscoveredEntity> out;

    auto sr = net::Socket::create(bind_ep.family, net::SockType::Udp);
    if (!sr) co_return out;
    auto s = std::move(sr).value();
    (void)s.set_broadcast(true);
    (void)s.set_reuseaddr(true);
    (void)s.bind(bind_ep);

    core::Buffer req;
    Message m; m.protocol_version = protocol;
    m.type = PayloadType::VehicleIdentRequest;
    m.payload = VehicleIdentRequest{};
    encode(req, m);
    (void)s.sendto(req.view(), broadcast_ep);

    auto deadline = std::chrono::steady_clock::now() + window;
    std::byte buf[1500];
    while (std::chrono::steady_clock::now() < deadline) {
        auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now());
        if (remaining.count() <= 0) break;
        core::Error e = co_await net::AsyncIoAwaiter{&r, s.fd(),
                                                     net::IoEvent::Read, {}, false};
        if (e.category != core::ErrorCategory::Ok) break;
        net::Endpoint src;
        auto rr = s.recvfrom(std::span<std::byte>(buf, sizeof(buf)), &src);
        if (!rr) continue;
        auto dr = decode(std::span<const std::byte>(buf, rr.value()));
        if (!dr) continue;
        if (std::holds_alternative<VehicleAnnouncement>(dr.value().payload)) {
            out.push_back({src, std::get<VehicleAnnouncement>(dr.value().payload)});
        }
    }
    co_return out;
}

} // namespace diag::doip
