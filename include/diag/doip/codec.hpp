#pragma once
// diag/doip/codec.hpp —— DoIP wire codec.

#include "message.hpp"
#include "diag/core/buffer.hpp"
#include "diag/core/result.hpp"

namespace diag::doip {

// Encode any DoIP message to a buffer (appending). Protocol version of msg is honored.
void encode(core::Buffer& out, const Message& msg);

// Decode the header only. Returns error if malformed. On success, fills header and
// writes back into `bytes` the remaining payload view.
core::Result<HeaderRaw> decode_header(std::span<const std::byte> bytes);

// Decode a full message assuming `bytes` length == header.payload_length + 8.
core::Result<Message> decode(std::span<const std::byte> bytes);

// Helper: make a well-formed Generic NACK buffer.
void make_generic_nack(core::Buffer& out, NackCode code, uint8_t proto = kProtoV2019);

} // namespace diag::doip
