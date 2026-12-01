// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// A minimal test harness: TEST(name) { CHECK(...); } in any file, one binary.

#ifndef RYZENTOSH_GPU_TEST_CHECK_H
#define RYZENTOSH_GPU_TEST_CHECK_H

#include <cstdio>
#include <string>
#include <vector>

struct TestCase {
    const char *name;
    void (*run)();
};

std::vector<TestCase> &testCases();
void recordFailure(const char *file, int line, const std::string &what);
void recordSkip(const std::string &why);

struct TestRegistrar {
    TestRegistrar(const char *name, void (*run)()) { testCases().push_back({name, run}); }
};

#define TEST(name)                                        \
    static void test_##name();                            \
    static TestRegistrar registrar_##name(#name, test_##name); \
    static void test_##name()

#define CHECK(condition)                                  \
    do {                                                  \
        if (!(condition))                                 \
            recordFailure(__FILE__, __LINE__, #condition); \
    } while (0)

#define CHECK_EQ(actual, expected)                                                                        \
    do {                                                                                                  \
        const auto a_ = (actual);                                                                         \
        const auto e_ = (expected);                                                                       \
        if (!(a_ == e_))                                                                                  \
            recordFailure(__FILE__, __LINE__,                                                             \
                          std::string(#actual " == " #expected ": got ") + std::to_string(static_cast<long long>(a_)) \
                              + ", expected " + std::to_string(static_cast<long long>(e_)));              \
    } while (0)

#endif
