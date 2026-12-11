// tests/test_framework.h — minimal dependency-free unit test harness.
#pragma once

#include <cstdio>
#include <string>
#include <vector>

namespace prism_test {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline int& failure_count() {
    static int failures = 0;
    return failures;
}

inline void check(bool ok, const char* expr, const char* file, int line) {
    if (!ok) {
        ++failure_count();
        std::fprintf(stderr, "  FAIL %s:%d  %s\n", file, line, expr);
    }
}

inline void check_near(double a, double b, double eps, const char* expr,
                       const char* file, int line) {
    const double diff = a > b ? a - b : b - a;
    if (!(diff <= eps)) {
        ++failure_count();
        std::fprintf(stderr, "  FAIL %s:%d  %s  (%g vs %g)\n", file, line, expr, a, b);
    }
}

} // namespace prism_test

#define TEST(name)                                                              \
    static void name();                                                         \
    static ::prism_test::Registrar registrar_##name(#name, &name);              \
    static void name()

#define CHECK(expr) ::prism_test::check((expr) ? true : false, #expr, __FILE__, __LINE__)
#define CHECK_NEAR(a, b, eps) \
    ::prism_test::check_near(double(a), double(b), double(eps), #a " ~= " #b, __FILE__, __LINE__)
