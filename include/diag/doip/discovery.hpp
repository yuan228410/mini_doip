#pragma once
// diag/doip/discovery.hpp —— client-side vehicle identification/discovery.

#include <chrono>
#include <functional>
#include <vector>
#include "diag/core/task.hpp"
#include "diag/net/reactor.hpp"
#include "message.hpp"

namespace diag::doip {

struct DiscoveredEntity {
    net::Endpoint source;
    VehicleAnnouncement announce;
};

// Broadcast a vehicle identification request and gather VehicleAnnouncement replies
// for the given window.
core::Task<std::vector<DiscoveredEntity>>
discover(net::IReactor& r,
         const net::Endpoint& bind_ep,        // e.g. 0.0.0.0:0
         const net::Endpoint& broadcast_ep,   // 255.255.255.255:13400
         std::chrono::milliseconds window,
         uint8_t protocol = kProtoV2019);

} // namespace diag::doip
