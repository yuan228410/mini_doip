// diag/doip/server.cpp

#include "diag/doip/server.hpp"
#include "diag/doip/codec.hpp"
#include "diag/core/logger.hpp"
#include <cstring>

namespace diag::doip {

using core::Buffer;
using core::Error;
using core::Result;
using core::Task;

DoipServer::DoipServer(net::IReactor& r, ServerConfig cfg, IUdsSink& s)
    : reactor_(r), cfg_(std::move(cfg)), sink_(s) {}

DoipServer::~DoipServer() { stop(); }

Task<Result<void>> DoipServer::start() {
    // TCP listener
    auto ls = net::Socket::create(cfg_.listen_tcp.family, net::SockType::Tcp);
    if (!ls) co_return ls.error();
    listener_ = std::move(ls).value();
    (void)listener_.set_reuseaddr(true);
    if (auto r = listener_.bind(cfg_.listen_tcp); !r) co_return r.error();
    if (auto r = listener_.listen(16); !r) co_return r.error();

    // UDP for discovery
    auto us = net::Socket::create(cfg_.listen_udp.family, net::SockType::Udp);
    if (!us) co_return us.error();
    udp_ = std::move(us).value();
    (void)udp_.set_reuseaddr(true);
    (void)udp_.set_broadcast(true);
    if (auto r = udp_.bind(cfg_.listen_udp); !r) co_return r.error();

    running_ = true;
    DIAG_LOG_INFO("doip server listening tcp=%s udp=%s",
                  cfg_.listen_tcp.to_string().c_str(),
                  cfg_.listen_udp.to_string().c_str());

    // Kick off accept + udp loops as detached coroutines by co_awaiting via post.
    auto* self = this;
    reactor_.post([self] {
        auto t = self->accept_loop_();
        t.handle().resume();
        (void)t.release();
    });
    reactor_.post([self] {
        auto t = self->udp_loop_();
        t.handle().resume();
        (void)t.release();
    });
    co_return Result<void>{};
}

void DoipServer::stop() {
    running_ = false;
    listener_.close();
    udp_.close();
}

Task<void> DoipServer::accept_loop_() {
    while (running_) {
        net::Endpoint peer;
        auto ar = co_await net::async_accept(reactor_, listener_, &peer,
                                             std::chrono::milliseconds(1000));
        if (!ar) {
            if (!running_) co_return;
            continue;
        }
        DIAG_LOG_INFO("doip server: accepted %s", peer.to_string().c_str());
        auto conn = std::move(ar).value();
        auto* self = this;
        auto t = self->connection_loop_(std::move(conn));
        t.handle().resume();
        (void)t.release();
    }
    co_return;
}

static Task<Result<Message>> read_message(net::IReactor& r, net::Socket& s,
                                          std::chrono::milliseconds deadline) {
    std::byte hdr[kHeaderSize];
    auto rr = co_await net::async_read_exact(r, s, hdr, deadline);
    if (!rr) co_return rr.error();
    auto hres = decode_header(std::span<const std::byte>(hdr, kHeaderSize));
    if (!hres) co_return hres.error();
    std::vector<std::byte> full(kHeaderSize + hres.value().payload_length);
    std::memcpy(full.data(), hdr, kHeaderSize);
    if (hres.value().payload_length > 0) {
        auto rr2 = co_await net::async_read_exact(r, s,
            std::span<std::byte>(full.data() + kHeaderSize, hres.value().payload_length),
            deadline);
        if (!rr2) co_return rr2.error();
    }
    co_return decode(full);
}

Task<void> DoipServer::connection_loop_(net::Socket conn) {
    bool activated = false;
    uint16_t tester_source = 0;

    while (running_) {
        auto mr = co_await read_message(reactor_, conn, cfg_.general_inactivity);
        if (!mr) co_return;

        const auto& p = mr.value().payload;
        if (std::holds_alternative<RoutingActivationRequest>(p)) {
            const auto& req = std::get<RoutingActivationRequest>(p);
            RoutingActivationResponse resp;
            resp.tester_address = req.source_address;
            resp.entity_address = cfg_.logical_address;
            resp.code = RoutingActivationResponseCode::Success;
            activated = true;
            tester_source = req.source_address;
            Buffer out; Message m; m.protocol_version = cfg_.protocol_version;
            m.type = PayloadType::RoutingActivationResponse;
            m.payload = resp;
            encode(out, m);
            (void)co_await net::async_write_all(reactor_, conn, out.view(),
                                                std::chrono::milliseconds(500));
        } else if (std::holds_alternative<DiagnosticMessage>(p)) {
            if (!activated) {
                Buffer nack;
                make_generic_nack(nack, NackCode::IncorrectPatternFormat, cfg_.protocol_version);
                (void)co_await net::async_write_all(reactor_, conn, nack.view(),
                                                    std::chrono::milliseconds(200));
                co_return;
            }
            const auto& d = std::get<DiagnosticMessage>(p);
            // ACK immediately
            Buffer ack_buf;
            Message am; am.protocol_version = cfg_.protocol_version;
            am.type = PayloadType::DiagnosticMessageAck;
            DiagnosticMessageAck a;
            a.source_address = cfg_.logical_address;
            a.target_address = d.source_address;
            a.ack_code = 0x00;
            am.payload = std::move(a);
            encode(ack_buf, am);
            (void)co_await net::async_write_all(reactor_, conn, ack_buf.view(),
                                                std::chrono::milliseconds(200));

            // Dispatch to UDS layer
            auto resp_payload = co_await sink_.handle(d.source_address,
                                                      d.target_address, d.user_data);
            if (!resp_payload.empty()) {
                Buffer out; Message m; m.protocol_version = cfg_.protocol_version;
                m.type = PayloadType::DiagnosticMessage;
                DiagnosticMessage out_d;
                out_d.source_address = cfg_.logical_address;
                out_d.target_address = d.source_address;
                out_d.user_data = std::move(resp_payload);
                m.payload = std::move(out_d);
                encode(out, m);
                (void)co_await net::async_write_all(reactor_, conn, out.view(),
                                                    std::chrono::milliseconds(2000));
            }
        } else if (std::holds_alternative<AliveCheckRequest>(p)) {
            Buffer out; Message m; m.protocol_version = cfg_.protocol_version;
            m.type = PayloadType::AliveCheckResponse;
            m.payload = AliveCheckResponse{tester_source};
            encode(out, m);
            (void)co_await net::async_write_all(reactor_, conn, out.view(),
                                                std::chrono::milliseconds(200));
        } else if (std::holds_alternative<EntityStatusRequest>(p)) {
            Buffer out; Message m; m.protocol_version = cfg_.protocol_version;
            m.type = PayloadType::EntityStatusResponse;
            EntityStatusResponse es;
            es.node_type = cfg_.node_type;
            es.max_concurrent = 1;
            es.currently_open = 1;
            m.payload = es;
            encode(out, m);
            (void)co_await net::async_write_all(reactor_, conn, out.view(),
                                                std::chrono::milliseconds(200));
        } else {
            Buffer nack;
            make_generic_nack(nack, NackCode::UnknownPayloadType, cfg_.protocol_version);
            (void)co_await net::async_write_all(reactor_, conn, nack.view(),
                                                std::chrono::milliseconds(200));
        }
    }
    co_return;
}

Task<void> DoipServer::udp_loop_() {
    std::byte buf[1500];
    while (running_) {
        net::Endpoint peer;
        auto e = co_await net::AsyncIoAwaiter{&reactor_, udp_.fd(),
                                              net::IoEvent::Read, {}, false};
        if (e.category != core::ErrorCategory::Ok) continue;
        auto rr = udp_.recvfrom(std::span<std::byte>(buf, sizeof(buf)), &peer);
        if (!rr) continue;
        auto dr = decode(std::span<const std::byte>(buf, rr.value()));
        if (!dr) continue;

        const auto& p = dr.value().payload;
        bool is_req = std::holds_alternative<VehicleIdentRequest>(p) ||
                      std::holds_alternative<VehicleIdentRequestEid>(p) ||
                      std::holds_alternative<VehicleIdentRequestVin>(p);
        if (!is_req) continue;

        Buffer out;
        Message m; m.protocol_version = cfg_.protocol_version;
        m.type = PayloadType::VehicleAnnouncement;
        VehicleAnnouncement v;
        v.vin = cfg_.vin;
        v.logical_address = cfg_.logical_address;
        v.eid = cfg_.eid;
        v.gid = cfg_.gid;
        v.further_action_required = 0;
        m.payload = v;
        encode(out, m);
        (void)udp_.sendto(out.view(), peer);
    }
    co_return;
}

} // namespace diag::doip
