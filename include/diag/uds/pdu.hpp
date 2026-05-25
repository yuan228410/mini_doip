#pragma once
// diag/uds/pdu.hpp —— request/response PDU.

#include <cstdint>
#include <cstddef>
#include <span>
#include <vector>
#include "services.hpp"
#include "nrc.hpp"

namespace diag::uds {

struct Request {
    uint8_t                sid = 0;
    std::vector<std::byte> data;  // everything after SID
};

struct Response {
    uint8_t                sid = 0;     // positive = sid+0x40, negative = 0x7F
    bool                   negative = false;
    uint8_t                orig_sid = 0;  // for negative
    Nrc                    nrc = Nrc::PositiveResponse;
    std::vector<std::byte> data;
};

// Serialize a request to UDS PDU (raw bytes on-wire).
std::vector<std::byte> encode_request(const Request& r);

// Parse a response from on-wire bytes. Returns positive or negative response.
Response decode_response(std::span<const std::byte> bytes);

// Helper to build a negative response buffer.
std::vector<std::byte> build_negative(uint8_t orig_sid, Nrc nrc);

// Helper to build a positive response buffer.
std::vector<std::byte> build_positive(uint8_t orig_sid, std::span<const std::byte> data);

} // namespace diag::uds
