// tests/test_main.cpp — runs every registered test and reports results.
#include <cstdio>

#include "tests/test_framework.h"

int main() {
    int run = 0;
    for (const prism_test::TestCase& test : prism_test::registry()) {
        const int before = prism_test::failure_count();
        std::printf("[ RUN  ] %s\n", test.name);
        test.fn();
        ++run;
        if (prism_test::failure_count() == before) {
            std::printf("[  OK  ] %s\n", test.name);
        } else {
            std::printf("[ FAIL ] %s\n", test.name);
        }
    }
    std::printf("\n%d tests run, %d failed checks\n", run, prism_test::failure_count());
    return prism_test::failure_count() == 0 ? 0 : 1;
}
