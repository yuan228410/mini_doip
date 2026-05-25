// tests/doip_codec_test.cpp
#include "tiny_test.hpp"
#include "diag/doip/codec.hpp"

using namespace diag;
using namespace diag::doip;

TINY_TEST(DoipCodec, RoundtripRoutingActivation) {
    core::Buffer out;
    Message m;
    m.type = PayloadType::RoutingActivationRequest;
    RoutingActivationRequest r;
    r.source_address = 0x0E80;
    r.activation_type = RoutingActivationType::Default;
    m.payload = r;
    encode(out, m);

    auto dr = decode(out.view());
    ASSERT_TRUE(bool(dr));
    const auto& req = std::get<RoutingActivationRequest>(dr.value().payload);
    ASSERT_EQ(req.source_address, uint16_t(0x0E80));
}

TINY_TEST(DoipCodec, RoundtripDiagMsg) {
    core::Buffer out;
    DiagnosticMessage d;
    d.source_address = 0x0E80; d.target_address = 0x1234;
    uint8_t pl[] = {0x22, 0xF1, 0x90};
    d.user_data.assign(reinterpret_cast<std::byte*>(pl),
                       reinterpret_cast<std::byte*>(pl) + 3);
    Message m; m.type = PayloadType::DiagnosticMessage; m.payload = d;
    encode(out, m);

    auto dr = decode(out.view());
    ASSERT_TRUE(bool(dr));
    const auto& back = std::get<DiagnosticMessage>(dr.value().payload);
    ASSERT_EQ(back.source_address, uint16_t(0x0E80));
    ASSERT_EQ(back.target_address, uint16_t(0x1234));
    ASSERT_EQ(back.user_data.size(), size_t(3));
}

TINY_TEST(DoipCodec, GenericNackHelper) {
    core::Buffer b;
    make_generic_nack(b, NackCode::UnknownPayloadType);
    auto dr = decode(b.view());
    ASSERT_TRUE(bool(dr));
    ASSERT_TRUE(std::holds_alternative<GenericNack>(dr.value().payload));
    ASSERT_EQ(static_cast<int>(std::get<GenericNack>(dr.value().payload).code),
              int(NackCode::UnknownPayloadType));
}

TINY_TEST(DoipCodec, RejectBadVersion) {
    std::byte buf[8] = {std::byte{0x02}, std::byte{0x02},
        std::byte{0}, std::byte{0}, std::byte{0}, std::byte{0}, std::byte{0}, std::byte{0}};
    auto dr = decode_header(std::span<const std::byte>(buf, 8));
    ASSERT_FALSE(bool(dr));
}

int main() { return tiny_test::run_all(); }
