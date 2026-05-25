// tests/core_test.cpp
#include "tiny_test.hpp"
#include "diag/core/endian.hpp"
#include "diag/core/buffer.hpp"
#include "diag/core/result.hpp"
#include "diag/core/task.hpp"
#include "diag/core/cancellation.hpp"

using namespace diag::core;

TINY_TEST(Endian, BE16) {
    uint8_t b[2] = {0x12, 0x34};
    ASSERT_EQ(load_be16(b), uint16_t(0x1234));
    uint8_t o[2]; store_be16(o, 0xABCD);
    ASSERT_EQ(o[0], 0xAB); ASSERT_EQ(o[1], 0xCD);
}

TINY_TEST(Endian, BE32) {
    uint8_t b[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    ASSERT_EQ(load_be32(b), uint32_t(0xDEADBEEF));
}

TINY_TEST(Buffer, Append) {
    Buffer b;
    b.append_u8(0x01);
    b.append_be16(0x0203);
    b.append_be32(0x04050607);
    ASSERT_EQ(b.size(), size_t(7));
    auto v = b.view();
    ASSERT_EQ(static_cast<uint8_t>(v[0]), 1);
    ASSERT_EQ(static_cast<uint8_t>(v[1]), 2);
    ASSERT_EQ(static_cast<uint8_t>(v[6]), 7);
}

TINY_TEST(Buffer, CursorRead) {
    uint8_t raw[] = {0x02, 0x00, 0x10, 0xAA, 0xBB, 0xCC, 0xDD};
    Cursor c(std::span<const std::byte>(reinterpret_cast<const std::byte*>(raw), sizeof(raw)));
    uint8_t v8; uint16_t v16; uint32_t v32;
    ASSERT_TRUE(c.read_u8(v8));   ASSERT_EQ(v8, 0x02);
    ASSERT_TRUE(c.read_be16(v16));ASSERT_EQ(v16, 0x0010);
    ASSERT_TRUE(c.read_be32(v32));ASSERT_EQ(v32, 0xAABBCCDDu);
    ASSERT_EQ(c.remaining(), size_t(0));
}

TINY_TEST(Result, OkAndErr) {
    Result<int> ok{42};
    ASSERT_TRUE(bool(ok));
    ASSERT_EQ(ok.value(), 42);

    Result<int> bad{Error::timeout("x")};
    ASSERT_FALSE(bool(bad));
    ASSERT_EQ(int(bad.error().category), int(ErrorCategory::Timeout));
}

static Task<int> make42() { co_return 42; }
static Task<int> addOne() {
    int v = co_await make42();
    co_return v + 1;
}

TINY_TEST(Task, CoAwait) {
    auto t = addOne();
    // drive manually via a trampoline coroutine
    struct Sync {
        int out = -1;
        struct promise_type {
            Sync* s;
            Sync get_return_object() { return Sync{}; }
            std::suspend_never initial_suspend() noexcept { return {}; }
            std::suspend_never final_suspend() noexcept { return {}; }
            void return_void() noexcept {}
            void unhandled_exception() { std::terminate(); }
        };
    };
    int out = -1;
    auto drive = [&]() -> Task<void> {
        out = co_await addOne();
        co_return;
    };
    auto d = drive();
    // Resume root
    d.handle().resume();
    ASSERT_EQ(out, 43);
}

TINY_TEST(Cancellation, Fires) {
    CancellationSource src;
    auto tok = src.token();
    int n = 0;
    tok.on_cancel([&]{ ++n; });
    ASSERT_FALSE(tok.cancelled());
    src.cancel();
    ASSERT_TRUE(tok.cancelled());
    ASSERT_EQ(n, 1);
    // second cancel is idempotent
    src.cancel();
    ASSERT_EQ(n, 1);
}

int main() { return tiny_test::run_all(); }
