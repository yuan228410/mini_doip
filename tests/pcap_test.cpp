// tests/pcap_test.cpp
#include "tiny_test.hpp"
#include "diag/pcap/pcap.hpp"

#include <cstdio>

using namespace diag::pcap;

TINY_TEST(Pcap, RoundTrip) {
    const char* path = "tmp_pcap_test.pcap";
    {
        PcapWriter w;
        ASSERT_TRUE(w.open(path));
        PacketHeader h{1, 2, 0, 0};
        uint8_t pkt[] = {0xDE, 0xAD, 0xBE, 0xEF};
        ASSERT_TRUE(w.write(h, std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(pkt), 4)));
    }
    {
        PcapReader r;
        ASSERT_TRUE(r.open(path));
        PacketHeader h;
        std::vector<std::byte> data;
        ASSERT_TRUE(r.next(h, data));
        ASSERT_EQ(data.size(), size_t(4));
        ASSERT_EQ(static_cast<uint8_t>(data[0]), 0xDE);
    }
    std::remove(path);
}

int main() { return tiny_test::run_all(); }
