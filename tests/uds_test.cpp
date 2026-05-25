// tests/uds_test.cpp
#include "tiny_test.hpp"
#include "diag/uds/pdu.hpp"

using namespace diag::uds;

TINY_TEST(Uds, EncodeRequest) {
    Request r; r.sid = 0x22;
    uint8_t did[] = {0xF1, 0x90};
    r.data.assign(reinterpret_cast<std::byte*>(did),
                  reinterpret_cast<std::byte*>(did) + 2);
    auto bytes = encode_request(r);
    ASSERT_EQ(bytes.size(), size_t(3));
    ASSERT_EQ(static_cast<uint8_t>(bytes[0]), 0x22);
}

TINY_TEST(Uds, DecodePositive) {
    std::byte raw[] = {std::byte{0x62}, std::byte{0xF1}, std::byte{0x90}, std::byte{'V'}};
    auto r = decode_response(std::span<const std::byte>(raw, 4));
    ASSERT_FALSE(r.negative);
    ASSERT_EQ(r.sid, 0x62);
    ASSERT_EQ(r.orig_sid, 0x22);
    ASSERT_EQ(r.data.size(), size_t(3));
}

TINY_TEST(Uds, DecodeNegative) {
    std::byte raw[] = {std::byte{0x7F}, std::byte{0x22}, std::byte{0x31}};
    auto r = decode_response(std::span<const std::byte>(raw, 3));
    ASSERT_TRUE(r.negative);
    ASSERT_EQ(r.orig_sid, 0x22);
    ASSERT_EQ(static_cast<int>(r.nrc), int(Nrc::RequestOutOfRange));
}

int main() { return tiny_test::run_all(); }
