#include "test_util.h"

#include <clocale>
#include <cwchar>
#include <iostream>

std::vector<TestCase>& testRegistry() {
    static std::vector<TestCase> registry;
    return registry;
}

int g_testFailures = 0;

int main() {
    int executed = 0;
    for (const auto& t : testRegistry()) {
        int before = g_testFailures;
        t.fn();
        ++executed;
        std::cout << (g_testFailures == before ? "[ OK ] " : "[FAIL] ") << t.name << "\n";
    }
    std::cout << executed << " tests, " << g_testFailures << " failure(s)\n";
    return g_testFailures == 0 ? 0 : 1;
}
