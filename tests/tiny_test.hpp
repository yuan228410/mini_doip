#pragma once
// tiny_test.hpp —— ultra-minimal single-header test harness (no deps).
// Usage:
//   TINY_TEST(MyGroup, MyCase) { ASSERT_EQ(1+1, 2); }
//   int main(){ return tiny_test::run_all(); }

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace tiny_test {

struct Case {
    const char* group;
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Case>& all() {
    static std::vector<Case> v;
    return v;
}

struct Registrar {
    Registrar(const char* g, const char* n, std::function<void()> f) {
        all().push_back({g, n, std::move(f)});
    }
};

struct Fail {
    std::string msg;
};

inline int run_all() {
    int passed = 0, failed = 0;
    for (auto& c : all()) {
        try {
            c.fn();
            std::fprintf(stderr, "  [ OK ] %s.%s\n", c.group, c.name);
            ++passed;
        } catch (const Fail& f) {
            std::fprintf(stderr, "  [FAIL] %s.%s : %s\n", c.group, c.name, f.msg.c_str());
            ++failed;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "  [EXC ] %s.%s : %s\n", c.group, c.name, e.what());
            ++failed;
        } catch (...) {
            std::fprintf(stderr, "  [EXC ] %s.%s : unknown\n", c.group, c.name);
            ++failed;
        }
    }
    std::fprintf(stderr, "----\n%d passed, %d failed\n", passed, failed);
    return failed == 0 ? 0 : 1;
}

} // namespace tiny_test

#define TINY_CONCAT2(a,b) a##b
#define TINY_CONCAT(a,b)  TINY_CONCAT2(a,b)

#define TINY_TEST(G, N) \
    static void TINY_CONCAT(_tt_, __LINE__)(); \
    static ::tiny_test::Registrar TINY_CONCAT(_tt_reg_, __LINE__){#G, #N, &TINY_CONCAT(_tt_, __LINE__)}; \
    static void TINY_CONCAT(_tt_, __LINE__)()

#define ASSERT_TRUE(expr) do { \
    if (!(expr)) throw ::tiny_test::Fail{std::string("ASSERT_TRUE: ") + #expr}; \
} while (0)

#define ASSERT_FALSE(expr) do { \
    if ((expr)) throw ::tiny_test::Fail{std::string("ASSERT_FALSE: ") + #expr}; \
} while (0)

#define ASSERT_EQ(a,b) do { \
    auto _a = (a); auto _b = (b); \
    if (!(_a == _b)) { \
        char buf[256]; std::snprintf(buf, sizeof(buf), \
            "ASSERT_EQ %s == %s", #a, #b); \
        throw ::tiny_test::Fail{buf}; \
    } \
} while (0)

#define ASSERT_NE(a,b) do { \
    auto _a = (a); auto _b = (b); \
    if ((_a == _b)) throw ::tiny_test::Fail{std::string("ASSERT_NE: ")+#a+" != "+#b}; \
} while (0)

#define ASSERT_THROWS(expr) do { \
    bool _threw = false; \
    try { (void)(expr); } catch (...) { _threw = true; } \
    if (!_threw) throw ::tiny_test::Fail{std::string("ASSERT_THROWS: ") + #expr}; \
} while (0)
