// diag/pcap/pcap.cpp
#include "diag/pcap/pcap.hpp"
#include "diag/core/endian.hpp"
#include "diag/doip/codec.hpp"

#include <cstring>
#include <sstream>
#include <bit>

namespace diag::pcap {

using diag::core::load_be16;

// ---------- Writer ----------
bool PcapWriter::open(const std::string& path, uint32_t network) {
    fp_ = std::fopen(path.c_str(), "wb");
    if (!fp_) return false;
    GlobalHeader gh; gh.network = network;
    std::fwrite(&gh, sizeof(gh), 1, fp_);
    return true;
}
bool PcapWriter::write(const PacketHeader& h, std::span<const std::byte> data) {
    if (!fp_) return false;
    PacketHeader ph = h;
    ph.incl_len = static_cast<uint32_t>(data.size());
    ph.orig_len = static_cast<uint32_t>(data.size());
    std::fwrite(&ph, sizeof(ph), 1, fp_);
    std::fwrite(data.data(), 1, data.size(), fp_);
    return true;
}
void PcapWriter::close() { if (fp_) { std::fclose(fp_); fp_ = nullptr; } }

// ---------- Reader ----------
static uint32_t bswap32_(uint32_t v) {
    return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8)  | ((v & 0xFF000000u) >> 24);
}
static uint16_t bswap16_(uint16_t v) { return static_cast<uint16_t>((v << 8) | (v >> 8)); }

bool PcapReader::open(const std::string& path) {
    fp_ = std::fopen(path.c_str(), "rb");
    if (!fp_) return false;
    if (std::fread(&gh_, sizeof(gh_), 1, fp_) != 1) return false;
    if (gh_.magic_number == 0xD4C3B2A1) {
        swap_ = true;
        gh_.magic_number = bswap32_(gh_.magic_number);
        gh_.version_major = bswap16_(gh_.version_major);
        gh_.version_minor = bswap16_(gh_.version_minor);
        gh_.thiszone      = static_cast<int32_t>(bswap32_(static_cast<uint32_t>(gh_.thiszone)));
        gh_.sigfigs       = bswap32_(gh_.sigfigs);
        gh_.snaplen       = bswap32_(gh_.snaplen);
        gh_.network       = bswap32_(gh_.network);
    } else if (gh_.magic_number != 0xA1B2C3D4) {
        return false;
    }
    return true;
}

bool PcapReader::next(PacketHeader& ph, std::vector<std::byte>& payload) {
    if (!fp_) return false;
    if (std::fread(&ph, sizeof(ph), 1, fp_) != 1) return false;
    if (swap_) {
        ph.ts_sec = bswap32_(ph.ts_sec);
        ph.ts_usec = bswap32_(ph.ts_usec);
        ph.incl_len = bswap32_(ph.incl_len);
        ph.orig_len = bswap32_(ph.orig_len);
    }
    payload.resize(ph.incl_len);
    if (ph.incl_len > 0 &&
        std::fread(payload.data(), 1, ph.incl_len, fp_) != ph.incl_len) return false;
    return true;
}

void PcapReader::close() { if (fp_) { std::fclose(fp_); fp_ = nullptr; } }

// ---------- Parser ----------
std::optional<ParsedL4> parse_ethernet_ip_l4(std::span<const std::byte> frame) {
    if (frame.size() < 14) return std::nullopt;
    uint16_t etype = load_be16(frame.data() + 12);
    std::size_t off = 14;
    if (etype == 0x8100 || etype == 0x88A8) {
        if (frame.size() < 18) return std::nullopt;
        etype = load_be16(frame.data() + 16);
        off = 18;
    }
    if (etype == 0x0800) { // IPv4
        if (frame.size() < off + 20) return std::nullopt;
        uint8_t vhl = static_cast<uint8_t>(frame[off]);
        uint8_t ihl = (vhl & 0x0F) * 4;
        uint8_t proto = static_cast<uint8_t>(frame[off + 9]);
        std::size_t l4 = off + ihl;
        if (frame.size() < l4 + 8) return std::nullopt;
        if (proto == 6) { // TCP
            if (frame.size() < l4 + 20) return std::nullopt;
            uint8_t doff = (static_cast<uint8_t>(frame[l4 + 12]) >> 4) * 4;
            ParsedL4 p;
            p.src_port = load_be16(frame.data() + l4);
            p.dst_port = load_be16(frame.data() + l4 + 2);
            p.payload = frame.subspan(l4 + doff);
            return p;
        }
        if (proto == 17) { // UDP
            ParsedL4 p; p.is_udp = true;
            p.src_port = load_be16(frame.data() + l4);
            p.dst_port = load_be16(frame.data() + l4 + 2);
            p.payload = frame.subspan(l4 + 8);
            return p;
        }
    }
    return std::nullopt;
}

std::string annotate_doip(std::span<const std::byte> bytes) {
    auto dr = diag::doip::decode(bytes);
    if (!dr) return std::string("DoIP parse error: ") + dr.error().message;
    std::ostringstream os;
    os << "DoIP type=" << diag::doip::to_string(
            static_cast<diag::doip::PayloadType>(dr.value().type))
       << " proto=0x" << std::hex << int(dr.value().protocol_version) << std::dec;
    return os.str();
}

} // namespace diag::pcap
