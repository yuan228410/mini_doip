#pragma once
// diag/core/buffer.hpp —— dynamic byte buffer with cursor helpers.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <string>
#include <string_view>
#include "endian.hpp"

namespace diag::core {

class Buffer {
public:
    Buffer() = default;
    explicit Buffer(std::size_t reserve) { data_.reserve(reserve); }
    Buffer(std::span<const std::byte> init) : data_(init.begin(), init.end()) {}

    const std::byte* data() const noexcept { return data_.data(); }
    std::byte*       data()       noexcept { return data_.data(); }
    std::size_t      size() const noexcept { return data_.size(); }
    bool             empty() const noexcept { return data_.empty(); }
    void             clear() noexcept { data_.clear(); }
    void             resize(std::size_t n) { data_.resize(n); }
    void             reserve(std::size_t n) { data_.reserve(n); }

    std::span<const std::byte> view() const noexcept { return {data_.data(), data_.size()}; }
    std::span<std::byte>       view()       noexcept { return {data_.data(), data_.size()}; }

    void append(std::span<const std::byte> s) {
        data_.insert(data_.end(), s.begin(), s.end());
    }
    void append_u8(uint8_t v)  { data_.push_back(std::byte{v}); }
    void append_be16(uint16_t v) {
        std::byte b[2]; store_be16(b, v); append({b, 2});
    }
    void append_be32(uint32_t v) {
        std::byte b[4]; store_be32(b, v); append({b, 4});
    }
    void append_bytes(const void* p, std::size_t n) {
        append({static_cast<const std::byte*>(p), n});
    }
    void append_str(std::string_view s) {
        append_bytes(s.data(), s.size());
    }

private:
    std::vector<std::byte> data_;
};

// Cursor reads into a span without consuming (offset based).
class Cursor {
public:
    explicit Cursor(std::span<const std::byte> s) : s_(s) {}
    std::size_t remaining() const noexcept { return s_.size() - pos_; }
    std::size_t position() const noexcept { return pos_; }
    const std::byte* ptr() const noexcept { return s_.data() + pos_; }

    bool skip(std::size_t n) noexcept {
        if (remaining() < n) return false;
        pos_ += n; return true;
    }
    bool read_u8(uint8_t& out) noexcept {
        if (remaining() < 1) return false;
        out = static_cast<uint8_t>(s_[pos_++]); return true;
    }
    bool read_be16(uint16_t& out) noexcept {
        if (remaining() < 2) return false;
        out = load_be16(ptr()); pos_ += 2; return true;
    }
    bool read_be32(uint32_t& out) noexcept {
        if (remaining() < 4) return false;
        out = load_be32(ptr()); pos_ += 4; return true;
    }
    bool read_bytes(std::span<std::byte> out) noexcept {
        if (remaining() < out.size()) return false;
        std::memcpy(out.data(), ptr(), out.size());
        pos_ += out.size(); return true;
    }
    std::span<const std::byte> take(std::size_t n) noexcept {
        if (remaining() < n) return {};
        auto r = s_.subspan(pos_, n); pos_ += n; return r;
    }
    std::span<const std::byte> rest() const noexcept { return s_.subspan(pos_); }

private:
    std::span<const std::byte> s_;
    std::size_t pos_ = 0;
};

} // namespace diag::core
