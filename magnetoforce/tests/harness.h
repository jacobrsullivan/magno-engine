// SPDX-FileCopyrightText: 2026 Jacob Sullivan
// SPDX-License-Identifier: Apache-2.0
// Minimal test harness. No framework dependency for four kinds of test (KISS).
#ifndef MF_TEST_HARNESS_H
#define MF_TEST_HARNESS_H
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int g_fail = 0;
static int g_checks = 0;

#define CHECK(cond, ...)                                            \
    do {                                                            \
        ++g_checks;                                                 \
        if (!(cond)) {                                              \
            ++g_fail;                                               \
            std::printf("  FAIL %s:%d  ", __FILE__, __LINE__);      \
            std::printf(__VA_ARGS__);                               \
            std::printf("\n");                                      \
        }                                                           \
    } while (0)

static int report(const char* name) {
    if (g_fail == 0) {
        std::printf("PASS  %-28s (%d checks)\n", name, g_checks);
        return 0;
    }
    std::printf("FAIL  %-28s (%d/%d checks failed)\n", name, g_fail, g_checks);
    return 1;
}
#endif
