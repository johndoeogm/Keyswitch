#pragma once

#include <iostream>
#include <vector>

struct TestCase {
    const char* name;
    void (*fn)();
};

std::vector<TestCase>& testRegistry();

struct TestRegistrar {
    TestRegistrar(const char* name, void (*fn)()) {
        testRegistry().push_back(TestCase{name, fn});
    }
};

extern int g_testFailures;

#define TEST(name)                                                        \
    static void test_##name();                                            \
    static TestRegistrar registrar_##name(#name, test_##name);            \
    static void test_##name()

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": " \
                      << #cond << "\n";                                   \
            ++g_testFailures;                                             \
        }                                                                 \
    } while (0)

#define CHECK_EQ_STR(actual, expected)                                    \
    do {                                                                  \
        std::wstring _a = (actual);                                       \
        std::wstring _e = (expected);                                     \
        if (_a != _e) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ":" << __LINE__ << ": " \
                      << "expected different value\n";                    \
            ++g_testFailures;                                             \
        }                                                                 \
    } while (0)
