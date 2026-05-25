#pragma once
// diag/pcap/pcap.hpp —— minimal pcap reader/writer (classic format).

#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace diag::pcap {

// Global pcap header (little-endian magic 0xA1B2C3D4; microsecond resolution).
struct GlobalHeader {
    uint32_t magic_number  = 0xA1B2C3D4;
    uint16_t version_major = 2;
    uint16_t version_minor = 4;
    int32_t  thiszone      = 0;
    uint32_t sigfigs       = 0;
    uint32_t snaplen       = 65535;
    uint32_t network       = 1; // LINKTYPE_ETHERNET
};

struct PacketHeader {
    uint32_t ts_sec  = 0;
    uint32_t ts_usec = 0;
    uint32_t incl_len = 0;
    uint32_t orig_len = 0;
};

class PcapWriter {
public:
    bool open(const std::string& path, uint32_t network = 1);
    bool write(const PacketHeader& h, std::span<const std::byte> data);
    void close();
    ~PcapWriter() { close(); }
private:
    FILE* fp_ = nullptr;
    bool  swap_ = false; // we always write host-LE
};

class PcapReader {
public:
    bool open(const std::string& path);
    bool next(PacketHeader& hdr, std::vector<std::byte>& payload);
    const GlobalHeader& global() const noexcept { return gh_; }
    void close();
    ~PcapReader() { close(); }
private:
    FILE* fp_ = nullptr;
    GlobalHeader gh_{};
    bool  swap_ = false;
};

// Parse an Ethernet -> IPv4/IPv6 -> TCP/UDP packet, extract payload.
// Returns empty span if parse fails.
struct ParsedL4 {
    bool       is_udp = false;
    uint16_t   src_port = 0;
    uint16_t   dst_port = 0;
    std::span<const std::byte> payload;
};
std::optional<ParsedL4> parse_ethernet_ip_l4(std::span<const std::byte> frame);

// Generate a human-readable decode of a DoIP buffer; 0 means valid, non-zero parse error.
std::string annotate_doip(std::span<const std::byte> bytes);

} // namespace diag::pcap
