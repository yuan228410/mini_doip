// diag/doip/codec.cpp
#include "diag/doip/codec.hpp"

#include <cstring>

namespace diag::doip {

using core::Buffer;
using core::Cursor;
using core::Error;
using core::Result;

const char* to_string(PayloadType t) noexcept {
    switch (t) {
#define X(n) case PayloadType::n: return #n;
        X(GenericNack) X(VehicleIdentRequest) X(VehicleIdentRequestEid)
        X(VehicleIdentRequestVin) X(VehicleAnnouncement)
        X(RoutingActivationRequest) X(RoutingActivationResponse)
        X(AliveCheckRequest) X(AliveCheckResponse)
        X(EntityStatusRequest) X(EntityStatusResponse)
        X(PowerModeInfoRequest) X(PowerModeInfoResponse)
        X(DiagnosticMessage) X(DiagnosticMessageAck) X(DiagnosticMessageNack)
#undef X
    }
    return "Unknown";
}

const char* to_string(NackCode c) noexcept {
    switch (c) {
        case NackCode::IncorrectPatternFormat: return "IncorrectPatternFormat";
        case NackCode::UnknownPayloadType:     return "UnknownPayloadType";
        case NackCode::MessageTooLarge:        return "MessageTooLarge";
        case NackCode::OutOfMemory:            return "OutOfMemory";
        case NackCode::InvalidPayloadLength:   return "InvalidPayloadLength";
    }
    return "?";
}

const char* to_string(RoutingActivationResponseCode c) noexcept {
    switch (c) {
        case RoutingActivationResponseCode::UnknownSourceAddress:     return "UnknownSourceAddress";
        case RoutingActivationResponseCode::NoFreeSocket:             return "NoFreeSocket";
        case RoutingActivationResponseCode::WrongSourceAddress:       return "WrongSourceAddress";
        case RoutingActivationResponseCode::AlreadyActivated:         return "AlreadyActivated";
        case RoutingActivationResponseCode::AuthenticationMissing:    return "AuthenticationMissing";
        case RoutingActivationResponseCode::ConfirmationMissing:      return "ConfirmationMissing";
        case RoutingActivationResponseCode::UnsupportedActivationType:return "UnsupportedActivationType";
        case RoutingActivationResponseCode::TlsRequired:              return "TlsRequired";
        case RoutingActivationResponseCode::Success:                  return "Success";
        case RoutingActivationResponseCode::AcceptedPendingConfirm:   return "AcceptedPendingConfirm";
    }
    return "?";
}

// ---------- header ----------
Result<HeaderRaw> decode_header(std::span<const std::byte> bytes) {
    if (bytes.size() < kHeaderSize)
        return Error::protocol("doip header truncated");
    HeaderRaw h;
    h.protocol_version         = static_cast<uint8_t>(bytes[0]);
    h.inverse_protocol_version = static_cast<uint8_t>(bytes[1]);
    if ((h.protocol_version ^ h.inverse_protocol_version) != 0xFF)
        return Error::protocol("doip protocol version mismatch");
    h.payload_type   = core::load_be16(bytes.data() + 2);
    h.payload_length = core::load_be32(bytes.data() + 4);
    return h;
}

static void encode_header(Buffer& out, uint8_t proto, PayloadType t, uint32_t len) {
    out.append_u8(proto);
    out.append_u8(static_cast<uint8_t>(~proto));
    out.append_be16(static_cast<uint16_t>(t));
    out.append_be32(len);
}

void make_generic_nack(Buffer& out, NackCode code, uint8_t proto) {
    encode_header(out, proto, PayloadType::GenericNack, 1);
    out.append_u8(static_cast<uint8_t>(code));
}

// ---------- encode ----------

namespace {

void append_arr(Buffer& b, std::span<const uint8_t> s) {
    b.append_bytes(s.data(), s.size());
}

struct Encoder {
    Buffer& out;

    void operator()(const GenericNack& p) {
        encode_header(out, proto, PayloadType::GenericNack, 1);
        out.append_u8(static_cast<uint8_t>(p.code));
    }
    void operator()(const VehicleIdentRequest&) {
        encode_header(out, proto, PayloadType::VehicleIdentRequest, 0);
    }
    void operator()(const VehicleIdentRequestEid& p) {
        encode_header(out, proto, PayloadType::VehicleIdentRequestEid, 6);
        append_arr(out, p.eid);
    }
    void operator()(const VehicleIdentRequestVin& p) {
        encode_header(out, proto, PayloadType::VehicleIdentRequestVin, 17);
        append_arr(out, p.vin);
    }
    void operator()(const VehicleAnnouncement& p) {
        uint32_t len = 33u + (p.has_sync_status ? 1u : 0u);
        encode_header(out, proto, PayloadType::VehicleAnnouncement, len);
        append_arr(out, p.vin);
        out.append_be16(p.logical_address);
        append_arr(out, p.eid);
        append_arr(out, p.gid);
        out.append_u8(p.further_action_required);
        if (p.has_sync_status) out.append_u8(p.sync_status);
    }
    void operator()(const RoutingActivationRequest& p) {
        uint32_t len = p.has_oem ? 11 : 7;
        encode_header(out, proto, PayloadType::RoutingActivationRequest, len);
        out.append_be16(p.source_address);
        out.append_u8(static_cast<uint8_t>(p.activation_type));
        out.append_be32(p.reserved_iso);
        if (p.has_oem) append_arr(out, p.oem_specific);
    }
    void operator()(const RoutingActivationResponse& p) {
        uint32_t len = p.has_oem ? 13 : 9;
        encode_header(out, proto, PayloadType::RoutingActivationResponse, len);
        out.append_be16(p.tester_address);
        out.append_be16(p.entity_address);
        out.append_u8(static_cast<uint8_t>(p.code));
        out.append_be32(p.reserved_iso);
        if (p.has_oem) append_arr(out, p.oem_specific);
    }
    void operator()(const AliveCheckRequest&) {
        encode_header(out, proto, PayloadType::AliveCheckRequest, 0);
    }
    void operator()(const AliveCheckResponse& p) {
        encode_header(out, proto, PayloadType::AliveCheckResponse, 2);
        out.append_be16(p.source_address);
    }
    void operator()(const EntityStatusRequest&) {
        encode_header(out, proto, PayloadType::EntityStatusRequest, 0);
    }
    void operator()(const EntityStatusResponse& p) {
        uint32_t len = p.has_max_data_size ? 7 : 3;
        encode_header(out, proto, PayloadType::EntityStatusResponse, len);
        out.append_u8(p.node_type);
        out.append_u8(p.max_concurrent);
        out.append_u8(p.currently_open);
        if (p.has_max_data_size) out.append_be32(p.max_data_size);
    }
    void operator()(const PowerModeInfoRequest&) {
        encode_header(out, proto, PayloadType::PowerModeInfoRequest, 0);
    }
    void operator()(const PowerModeInfoResponse& p) {
        encode_header(out, proto, PayloadType::PowerModeInfoResponse, 1);
        out.append_u8(p.power_mode);
    }
    void operator()(const DiagnosticMessage& p) {
        uint32_t len = 4u + static_cast<uint32_t>(p.user_data.size());
        encode_header(out, proto, PayloadType::DiagnosticMessage, len);
        out.append_be16(p.source_address);
        out.append_be16(p.target_address);
        out.append(p.user_data);
    }
    void operator()(const DiagnosticMessageAck& p) {
        uint32_t len = 5u + static_cast<uint32_t>(p.prev_user_data.size());
        encode_header(out, proto, PayloadType::DiagnosticMessageAck, len);
        out.append_be16(p.source_address);
        out.append_be16(p.target_address);
        out.append_u8(p.ack_code);
        out.append(p.prev_user_data);
    }
    void operator()(const DiagnosticMessageNack& p) {
        uint32_t len = 5u + static_cast<uint32_t>(p.prev_user_data.size());
        encode_header(out, proto, PayloadType::DiagnosticMessageNack, len);
        out.append_be16(p.source_address);
        out.append_be16(p.target_address);
        out.append_u8(static_cast<uint8_t>(p.nack_code));
        out.append(p.prev_user_data);
    }

    uint8_t proto;
};

} // namespace

void encode(Buffer& out, const Message& msg) {
    Encoder enc{out, msg.protocol_version};
    std::visit(enc, msg.payload);
}

// ---------- decode payloads ----------

static Result<Message> decode_payload(uint8_t proto, PayloadType type, Cursor& c) {
    Message m;
    m.protocol_version = proto;
    m.type = type;
    switch (type) {
        case PayloadType::GenericNack: {
            uint8_t code;
            if (!c.read_u8(code)) return Error::protocol("GenericNack trunc");
            GenericNack g; g.code = static_cast<NackCode>(code);
            m.payload = g; break;
        }
        case PayloadType::VehicleIdentRequest:
            m.payload = VehicleIdentRequest{}; break;
        case PayloadType::VehicleIdentRequestEid: {
            VehicleIdentRequestEid r;
            if (!c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(r.eid.data()), 6)))
                return Error::protocol("EidReq trunc");
            m.payload = r; break;
        }
        case PayloadType::VehicleIdentRequestVin: {
            VehicleIdentRequestVin r;
            if (!c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(r.vin.data()), 17)))
                return Error::protocol("VinReq trunc");
            m.payload = r; break;
        }
        case PayloadType::VehicleAnnouncement: {
            VehicleAnnouncement v;
            if (!c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(v.vin.data()), 17)) ||
                !c.read_be16(v.logical_address) ||
                !c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(v.eid.data()), 6)) ||
                !c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(v.gid.data()), 6)) ||
                !c.read_u8(v.further_action_required))
                return Error::protocol("VehicleAnnounce trunc");
            if (c.remaining() >= 1) {
                c.read_u8(v.sync_status); v.has_sync_status = true;
            }
            m.payload = v; break;
        }
        case PayloadType::RoutingActivationRequest: {
            RoutingActivationRequest r;
            uint8_t at;
            if (!c.read_be16(r.source_address) || !c.read_u8(at) ||
                !c.read_be32(r.reserved_iso))
                return Error::protocol("RoutActReq trunc");
            r.activation_type = static_cast<RoutingActivationType>(at);
            if (c.remaining() >= 4) {
                c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(r.oem_specific.data()), 4));
                r.has_oem = true;
            }
            m.payload = r; break;
        }
        case PayloadType::RoutingActivationResponse: {
            RoutingActivationResponse r;
            uint8_t rc;
            if (!c.read_be16(r.tester_address) || !c.read_be16(r.entity_address) ||
                !c.read_u8(rc) || !c.read_be32(r.reserved_iso))
                return Error::protocol("RoutActResp trunc");
            r.code = static_cast<RoutingActivationResponseCode>(rc);
            if (c.remaining() >= 4) {
                c.read_bytes(std::span<std::byte>(reinterpret_cast<std::byte*>(r.oem_specific.data()), 4));
                r.has_oem = true;
            }
            m.payload = r; break;
        }
        case PayloadType::AliveCheckRequest:
            m.payload = AliveCheckRequest{}; break;
        case PayloadType::AliveCheckResponse: {
            AliveCheckResponse r;
            if (!c.read_be16(r.source_address)) return Error::protocol("AliveResp trunc");
            m.payload = r; break;
        }
        case PayloadType::EntityStatusRequest:
            m.payload = EntityStatusRequest{}; break;
        case PayloadType::EntityStatusResponse: {
            EntityStatusResponse r;
            if (!c.read_u8(r.node_type) || !c.read_u8(r.max_concurrent) ||
                !c.read_u8(r.currently_open))
                return Error::protocol("EntityStat trunc");
            if (c.remaining() >= 4) {
                c.read_be32(r.max_data_size); r.has_max_data_size = true;
            }
            m.payload = r; break;
        }
        case PayloadType::PowerModeInfoRequest:
            m.payload = PowerModeInfoRequest{}; break;
        case PayloadType::PowerModeInfoResponse: {
            PowerModeInfoResponse r;
            if (!c.read_u8(r.power_mode)) return Error::protocol("PwrMode trunc");
            m.payload = r; break;
        }
        case PayloadType::DiagnosticMessage: {
            DiagnosticMessage r;
            if (!c.read_be16(r.source_address) || !c.read_be16(r.target_address))
                return Error::protocol("DiagMsg trunc");
            auto rest = c.rest();
            r.user_data.assign(rest.begin(), rest.end());
            m.payload = std::move(r); break;
        }
        case PayloadType::DiagnosticMessageAck: {
            DiagnosticMessageAck r;
            if (!c.read_be16(r.source_address) || !c.read_be16(r.target_address) ||
                !c.read_u8(r.ack_code))
                return Error::protocol("DiagAck trunc");
            auto rest = c.rest();
            r.prev_user_data.assign(rest.begin(), rest.end());
            m.payload = std::move(r); break;
        }
        case PayloadType::DiagnosticMessageNack: {
            DiagnosticMessageNack r;
            uint8_t nc;
            if (!c.read_be16(r.source_address) || !c.read_be16(r.target_address) ||
                !c.read_u8(nc))
                return Error::protocol("DiagNack trunc");
            r.nack_code = static_cast<DiagMsgNackCode>(nc);
            auto rest = c.rest();
            r.prev_user_data.assign(rest.begin(), rest.end());
            m.payload = std::move(r); break;
        }
        default:
            return Error::protocol("unknown payload type");
    }
    return m;
}

Result<Message> decode(std::span<const std::byte> bytes) {
    auto h = decode_header(bytes);
    if (!h) return h.error();
    if (bytes.size() < kHeaderSize + h.value().payload_length)
        return Error::protocol("doip payload truncated");
    Cursor c(bytes.subspan(kHeaderSize, h.value().payload_length));
    return decode_payload(h.value().protocol_version,
                          static_cast<PayloadType>(h.value().payload_type), c);
}

} // namespace diag::doip
