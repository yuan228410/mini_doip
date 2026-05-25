#pragma once
// diag/doip/client.hpp —— DoIP Tester (client) with async coroutine API.

#include <chrono>
#include <functional>
#include <memory>
#include <span>
#include <vector>
#include "diag/core/task.hpp"
#include "diag/core/result.hpp"
#include "diag/net/reactor.hpp"
#include "diag/net/socket.hpp"
#include "message.hpp"

namespace diag::doip {

struct ClientConfig {
    net::Endpoint entity_endpoint;                 // ECU/DoIP entity
    uint16_t      source_address = 0x0E80;
    uint16_t      target_address = 0x0E00;         // logical address of ECU
    RoutingActivationType activation_type = RoutingActivationType::Default;
    uint8_t       protocol_version = kProtoV2019;
    std::chrono::milliseconds connect_timeout{2000};
    std::chrono::milliseconds activation_timeout{2000};
    std::chrono::milliseconds ack_timeout{200};     // DoIP ack T_TCP_A
    std::chrono::milliseconds recv_timeout{5000};
    bool          use_tls = false;                  // reserved for future
};

// Callback for unsolicited inbound diagnostic responses; delivered on reactor thread.
using DiagMsgHandler = std::function<void(DiagnosticMessage)>;

class DoipClient {
public:
    DoipClient(net::IReactor& reactor, ClientConfig cfg);
    ~DoipClient();

    DoipClient(const DoipClient&) = delete;
    DoipClient& operator=(const DoipClient&) = delete;

    void on_diagnostic(DiagMsgHandler h);

    core::Task<core::Result<void>> connect();
    core::Task<core::Result<RoutingActivationResponse>> activate_routing();

    // Send a diagnostic request and wait for DoIP ACK (0x8002). The UDS response (if any)
    // is delivered via on_diagnostic handler.
    core::Task<core::Result<void>> send_diagnostic(std::span<const std::byte> uds_payload);

    // Convenience: send and wait for next DiagnosticMessage matching (target->source).
    core::Task<core::Result<std::vector<std::byte>>>
        request(std::span<const std::byte> uds_payload,
                std::chrono::milliseconds response_timeout);

    void close();

    const ClientConfig& config() const noexcept { return cfg_; }

private:
    core::Task<core::Result<Message>> read_message_(std::chrono::milliseconds deadline);
    core::Task<void>                  recv_loop_();

    net::IReactor&   reactor_;
    ClientConfig     cfg_;
    net::Socket      sock_;
    DiagMsgHandler   on_diag_;
    bool             running_ = false;
};

} // namespace diag::doip
