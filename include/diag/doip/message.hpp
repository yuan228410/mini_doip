#pragma once
// diag/doip/message.hpp —— ISO 13400-2 DoIP message definitions.

#include <array>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>
#include <cstddef>

namespace diag::doip {

// ---- Protocol versions ----
constexpr uint8_t kProtoV2012 = 0x02; // ISO 13400-2:2012
constexpr uint8_t kProtoV2019 = 0x03; // ISO 13400-2:2019

// ---- Well-known ports ----
constexpr uint16_t kPortTcp    = 13400;
constexpr uint16_t kPortUdp    = 13400;
constexpr uint16_t kPortTcpTls = 3496;

constexpr std::size_t kHeaderSize = 8;

enum class PayloadType : uint16_t {
    GenericNack                = 0x0000,
    VehicleIdentRequest        = 0x0001,
    VehicleIdentRequestEid     = 0x0002,
    VehicleIdentRequestVin     = 0x0003,
    VehicleAnnouncement        = 0x0004,
    RoutingActivationRequest   = 0x0005,
    RoutingActivationResponse  = 0x0006,
    AliveCheckRequest          = 0x0007,
    AliveCheckResponse         = 0x0008,
    EntityStatusRequest        = 0x4001,
    EntityStatusResponse       = 0x4002,
    PowerModeInfoRequest       = 0x4003,
    PowerModeInfoResponse      = 0x4004,
    DiagnosticMessage          = 0x8001,
    DiagnosticMessageAck       = 0x8002,
    DiagnosticMessageNack      = 0x8003,
};

// Generic NACK codes (header error reasons)
enum class NackCode : uint8_t {
    IncorrectPatternFormat   = 0x00,
    UnknownPayloadType       = 0x01,
    MessageTooLarge          = 0x02,
    OutOfMemory              = 0x03,
    InvalidPayloadLength     = 0x04,
};

enum class RoutingActivationType : uint8_t {
    Default                   = 0x00,
    WwhObd                    = 0x01,
    CentralSecurity           = 0xE0,
};

enum class RoutingActivationResponseCode : uint8_t {
    UnknownSourceAddress      = 0x00,
    NoFreeSocket              = 0x01,
    WrongSourceAddress        = 0x02,
    AlreadyActivated          = 0x03,
    AuthenticationMissing     = 0x04,
    ConfirmationMissing       = 0x05,
    UnsupportedActivationType = 0x06,
    TlsRequired               = 0x07,
    Success                   = 0x10,
    AcceptedPendingConfirm    = 0x11,
};

enum class DiagMsgNackCode : uint8_t {
    InvalidSourceAddress      = 0x02,
    UnknownTargetAddress      = 0x03,
    MessageTooLarge           = 0x04,
    OutOfMemory               = 0x05,
    TargetUnreachable         = 0x06,
    UnknownNetwork            = 0x07,
    TransportError            = 0x08,
};

// ---- Payload structures ----

struct HeaderRaw {
    uint8_t  protocol_version;
    uint8_t  inverse_protocol_version;
    uint16_t payload_type;   // host order
    uint32_t payload_length; // host order
};

struct GenericNack { NackCode code{}; };

struct VehicleIdentRequest {};
struct VehicleIdentRequestEid { std::array<uint8_t, 6> eid{}; };
struct VehicleIdentRequestVin { std::array<uint8_t, 17> vin{}; };

struct VehicleAnnouncement {
    std::array<uint8_t, 17> vin{};
    uint16_t                logical_address = 0;
    std::array<uint8_t, 6>  eid{};
    std::array<uint8_t, 6>  gid{};
    uint8_t                 further_action_required = 0;
    // ISO 13400-2:2019 adds sync status (optional)
    uint8_t                 sync_status = 0xFF;
    bool                    has_sync_status = false;
};

struct RoutingActivationRequest {
    uint16_t               source_address = 0;
    RoutingActivationType  activation_type{RoutingActivationType::Default};
    uint32_t               reserved_iso = 0;  // ISO reserved
    std::array<uint8_t, 4> oem_specific{};    // optional
    bool                   has_oem = false;
};

struct RoutingActivationResponse {
    uint16_t                      tester_address = 0;
    uint16_t                      entity_address = 0;
    RoutingActivationResponseCode code{RoutingActivationResponseCode::Success};
    uint32_t                      reserved_iso = 0;
    std::array<uint8_t, 4>        oem_specific{};
    bool                          has_oem = false;
};

struct AliveCheckRequest  {};
struct AliveCheckResponse { uint16_t source_address = 0; };

struct EntityStatusRequest {};
struct EntityStatusResponse {
    uint8_t  node_type        = 0; // 0 gateway, 1 node
    uint8_t  max_concurrent   = 0;
    uint8_t  currently_open   = 0;
    uint32_t max_data_size    = 0; // optional, 0 == absent
    bool     has_max_data_size = false;
};

struct PowerModeInfoRequest  {};
struct PowerModeInfoResponse { uint8_t power_mode = 0; };

struct DiagnosticMessage {
    uint16_t                 source_address = 0;
    uint16_t                 target_address = 0;
    std::vector<std::byte>   user_data;
};

struct DiagnosticMessageAck {
    uint16_t source_address = 0;
    uint16_t target_address = 0;
    uint8_t  ack_code       = 0x00;
    std::vector<std::byte> prev_user_data; // optional
};

struct DiagnosticMessageNack {
    uint16_t        source_address = 0;
    uint16_t        target_address = 0;
    DiagMsgNackCode nack_code{DiagMsgNackCode::TransportError};
    std::vector<std::byte> prev_user_data; // optional
};

using AnyPayload = std::variant<
    GenericNack,
    VehicleIdentRequest, VehicleIdentRequestEid, VehicleIdentRequestVin,
    VehicleAnnouncement,
    RoutingActivationRequest, RoutingActivationResponse,
    AliveCheckRequest, AliveCheckResponse,
    EntityStatusRequest, EntityStatusResponse,
    PowerModeInfoRequest, PowerModeInfoResponse,
    DiagnosticMessage, DiagnosticMessageAck, DiagnosticMessageNack
>;

struct Message {
    uint8_t     protocol_version = kProtoV2019;
    PayloadType type{};
    AnyPayload  payload;
};

const char* to_string(PayloadType) noexcept;
const char* to_string(NackCode) noexcept;
const char* to_string(RoutingActivationResponseCode) noexcept;

} // namespace diag::doip
