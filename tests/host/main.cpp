// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "check.h"

#include <cstring>

namespace {
int failures = 0;
int skips = 0;
bool currentFailed = false;
std::string currentSkip;
} // namespace

std::vector<TestCase> &testCases()
{
    static std::vector<TestCase> cases;
    return cases;
}

void recordFailure(const char *file, int line, const std::string &what)
{
    const char *base = std::strrchr(file, '/');
    std::printf("    %s:%d: %s\n", base ? base + 1 : file, line, what.c_str());
    currentFailed = true;
}

void recordSkip(const std::string &why) { currentSkip = why; }

int main(int argc, char **argv)
{
    const char *filter = argc > 1 ? argv[1] : "";
    int run = 0;
    for (const TestCase &t : testCases()) {
        if (!std::strstr(t.name, filter))
            continue;
        currentFailed = false;
        currentSkip.clear();
        t.run();
        run++;
        if (currentFailed) {
            failures++;
            std::printf("FAIL %s\n", t.name);
        } else if (!currentSkip.empty()) {
            skips++;
            std::printf("skip %s (%s)\n", t.name, currentSkip.c_str());
        } else {
            std::printf("ok   %s\n", t.name);
        }
    }
    std::printf("%d tests, %d failed, %d skipped\n", run, failures, skips);
    return failures == 0 ? 0 : 1;
}
