#pragma once
// diag/doip/server.hpp —— DoIP ECU/gateway server side.

#include <chrono>
#include <functional>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>
#include "diag/core/task.hpp"
#include "diag/core/result.hpp"
#include "diag/net/reactor.hpp"
#include "diag/net/socket.hpp"
#include "message.hpp"

namespace diag::doip {

// Sink invoked when a DiagnosticMessage arrives; returns a response payload to send back.
// If empty, no response is sent (UDS layer will deliver asynchronously).
struct IUdsSink {
    virtual ~IUdsSink() = default;
    virtual core::Task<std::vector<std::byte>>
        handle(uint16_t source, uint16_t target,
               std::span<const std::byte> payload) = 0;
};

struct ServerConfig {
    net::Endpoint listen_tcp = {};
    net::Endpoint listen_udp = {};
    uint16_t      logical_address = 0x0E00;
    std::array<uint8_t, 17> vin{};
    std::array<uint8_t, 6>  eid{};
    std::array<uint8_t, 6>  gid{};
    uint8_t       node_type = 0;          // 0 gateway, 1 node
    uint8_t       protocol_version = kProtoV2019;
    std::chrono::milliseconds initial_inactivity{2000};
    std::chrono::milliseconds general_inactivity{5000};
};

class DoipServer {
public:
    DoipServer(net::IReactor& r, ServerConfig cfg, IUdsSink& sink);
    ~DoipServer();

    DoipServer(const DoipServer&) = delete;
    DoipServer& operator=(const DoipServer&) = delete;

    core::Task<core::Result<void>> start();
    void stop();

private:
    core::Task<void> accept_loop_();
    core::Task<void> connection_loop_(net::Socket conn);
    core::Task<void> udp_loop_();

    net::IReactor&  reactor_;
    ServerConfig    cfg_;
    IUdsSink&       sink_;
    net::Socket     listener_;
    net::Socket     udp_;
    bool            running_ = false;
};

} // namespace diag::doip
