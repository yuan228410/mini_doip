// diag/doip/client.cpp

#include "diag/doip/client.hpp"
#include "diag/doip/codec.hpp"
#include "diag/core/logger.hpp"

namespace diag::doip {

using core::Buffer;
using core::Error;
using core::ErrorCategory;
using core::Result;
using core::Task;

DoipClient::DoipClient(net::IReactor& r, ClientConfig cfg)
    : reactor_(r), cfg_(std::move(cfg)) {}

DoipClient::~DoipClient() { close(); }

void DoipClient::on_diagnostic(DiagMsgHandler h) { on_diag_ = std::move(h); }

Task<Result<void>> DoipClient::connect() {
    auto s = net::Socket::create(cfg_.entity_endpoint.family, net::SockType::Tcp);
    if (!s) co_return s.error();
    sock_ = std::move(s).value();
    (void)sock_.set_nodelay(true);
    auto cr = co_await net::async_connect(reactor_, sock_, cfg_.entity_endpoint,
                                          cfg_.connect_timeout);
    if (!cr) co_return cr.error();
    DIAG_LOG_INFO("doip: connected to %s", cfg_.entity_endpoint.to_string().c_str());
    co_return Result<void>{};
}

Task<Result<Message>> DoipClient::read_message_(std::chrono::milliseconds deadline) {
    std::byte hdr[kHeaderSize];
    auto rr = co_await net::async_read_exact(reactor_, sock_, hdr, deadline);
    if (!rr) co_return rr.error();
    auto hres = decode_header(std::span<const std::byte>(hdr, kHeaderSize));
    if (!hres) co_return hres.error();
    std::vector<std::byte> full(kHeaderSize + hres.value().payload_length);
    std::memcpy(full.data(), hdr, kHeaderSize);
    if (hres.value().payload_length > 0) {
        auto rr2 = co_await net::async_read_exact(reactor_, sock_,
            std::span<std::byte>(full.data() + kHeaderSize, hres.value().payload_length),
            deadline);
        if (!rr2) co_return rr2.error();
    }
    co_return decode(full);
}

Task<Result<RoutingActivationResponse>> DoipClient::activate_routing() {
    Buffer out;
    Message m;
    m.protocol_version = cfg_.protocol_version;
    m.type = PayloadType::RoutingActivationRequest;
    RoutingActivationRequest r;
    r.source_address = cfg_.source_address;
    r.activation_type = cfg_.activation_type;
    m.payload = r;
    encode(out, m);

    auto wr = co_await net::async_write_all(reactor_, sock_, out.view(),
                                            cfg_.activation_timeout);
    if (!wr) co_return wr.error();

    auto mr = co_await read_message_(cfg_.activation_timeout);
    if (!mr) co_return mr.error();
    if (!std::holds_alternative<RoutingActivationResponse>(mr.value().payload))
        co_return Error::protocol("unexpected payload during activation");
    auto resp = std::get<RoutingActivationResponse>(mr.value().payload);
    if (resp.code != RoutingActivationResponseCode::Success &&
        resp.code != RoutingActivationResponseCode::AcceptedPendingConfirm) {
        co_return Error::doip(static_cast<int>(resp.code),
            std::string("routing activation failed: ") + to_string(resp.code));
    }
    running_ = true;
    co_return resp;
}

Task<Result<void>> DoipClient::send_diagnostic(std::span<const std::byte> payload) {
    Buffer out;
    Message m; m.protocol_version = cfg_.protocol_version;
    m.type = PayloadType::DiagnosticMessage;
    DiagnosticMessage d;
    d.source_address = cfg_.source_address;
    d.target_address = cfg_.target_address;
    d.user_data.assign(payload.begin(), payload.end());
    m.payload = std::move(d);
    encode(out, m);
    auto wr = co_await net::async_write_all(reactor_, sock_, out.view(), cfg_.recv_timeout);
    if (!wr) co_return wr.error();
    co_return Result<void>{};
}

Task<Result<std::vector<std::byte>>>
DoipClient::request(std::span<const std::byte> payload,
                    std::chrono::milliseconds response_timeout) {
    auto s = co_await send_diagnostic(payload);
    if (!s) co_return s.error();

    while (true) {
        auto mr = co_await read_message_(response_timeout);
        if (!mr) co_return mr.error();
        auto& p = mr.value().payload;
        if (std::holds_alternative<DiagnosticMessageAck>(p)) {
            continue;
        }
        if (std::holds_alternative<DiagnosticMessageNack>(p)) {
            auto& n = std::get<DiagnosticMessageNack>(p);
            co_return Error::doip(static_cast<int>(n.nack_code), "DoIP diagnostic NACK");
        }
        if (std::holds_alternative<DiagnosticMessage>(p)) {
            auto d = std::move(std::get<DiagnosticMessage>(p));
            co_return std::move(d.user_data);
        }
        if (std::holds_alternative<AliveCheckRequest>(p)) {
            Buffer out;
            Message resp; resp.protocol_version = cfg_.protocol_version;
            resp.type = PayloadType::AliveCheckResponse;
            resp.payload = AliveCheckResponse{cfg_.source_address};
            encode(out, resp);
            (void)co_await net::async_write_all(reactor_, sock_, out.view(),
                                                cfg_.ack_timeout);
            continue;
        }
        // Ignore other messages.
    }
}

void DoipClient::close() { sock_.close(); running_ = false; }

Task<void> DoipClient::recv_loop_() {
    while (running_) {
        auto mr = co_await read_message_(std::chrono::milliseconds(60000));
        if (!mr) { running_ = false; co_return; }
        auto& p = mr.value().payload;
        if (std::holds_alternative<DiagnosticMessage>(p) && on_diag_) {
            on_diag_(std::move(std::get<DiagnosticMessage>(p)));
        }
    }
    co_return;
}

} // namespace diag::doip
