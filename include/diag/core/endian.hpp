#pragma once
// diag/core/endian.hpp —— byte-order helpers (header-only)

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <bit>
#include <span>

namespace diag::core {

inline constexpr bool kLittleEndian = std::endian::native == std::endian::little;

[[nodiscard]] inline uint16_t bswap16(uint16_t v) noexcept {
    return static_cast<uint16_t>((v << 8) | (v >> 8));
}
[[nodiscard]] inline uint32_t bswap32(uint32_t v) noexcept {
    return  ((v & 0x000000FFu) << 24) |
            ((v & 0x0000FF00u) <<  8) |
            ((v & 0x00FF0000u) >>  8) |
            ((v & 0xFF000000u) >> 24);
}
[[nodiscard]] inline uint64_t bswap64(uint64_t v) noexcept {
    return (static_cast<uint64_t>(bswap32(static_cast<uint32_t>(v))) << 32) |
            static_cast<uint64_t>(bswap32(static_cast<uint32_t>(v >> 32)));
}

// Read big-endian from raw bytes.
[[nodiscard]] inline uint16_t load_be16(const void* p) noexcept {
    uint16_t v; std::memcpy(&v, p, 2);
    return kLittleEndian ? bswap16(v) : v;
}
[[nodiscard]] inline uint32_t load_be32(const void* p) noexcept {
    uint32_t v; std::memcpy(&v, p, 4);
    return kLittleEndian ? bswap32(v) : v;
}
[[nodiscard]] inline uint64_t load_be64(const void* p) noexcept {
    uint64_t v; std::memcpy(&v, p, 8);
    return kLittleEndian ? bswap64(v) : v;
}

inline void store_be16(void* p, uint16_t v) noexcept {
    uint16_t x = kLittleEndian ? bswap16(v) : v;
    std::memcpy(p, &x, 2);
}
inline void store_be32(void* p, uint32_t v) noexcept {
    uint32_t x = kLittleEndian ? bswap32(v) : v;
    std::memcpy(p, &x, 4);
}
inline void store_be64(void* p, uint64_t v) noexcept {
    uint64_t x = kLittleEndian ? bswap64(v) : v;
    std::memcpy(p, &x, 8);
}

} // namespace diag::core
