// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The Q7b probe's pure logic (ADR-0001 Q7b): the bounded record store, bounded copies and the log lines. Registry IDs and
// times are invented.

#include "check.h"

#include "../../src/q7probe/Q7Logic.h"

#include <cstring>
#include <string>
#include <thread>
#include <vector>

using namespace rgpu::q7;

namespace {

Record makeRecord(const char *personality, uint64_t ns)
{
    Record r;
    std::memset(&r, 0, sizeof(r));
    copyBounded(r.personality, sizeof(r.personality), personality);
    r.ns = ns;
    r.score = 30000;
    r.scoreKnown = true;
    r.selfId = 0x1a2;
    r.nubId = 0x10f;
    r.client = ClientState::None;
    return r;
}

} // namespace

TEST(q7_empty_store)
{
    static Store store; // zero-initialized static storage, as in the kext
    Entry out[kSlots];
    CHECK_EQ(snapshot(&store, out, kSlots), 0u);
    CHECK_EQ(generation(&store), 0u);
    CHECK_EQ(overflow(&store), 0u);
}

TEST(q7_claim_publish_snapshot)
{
    Store store;
    std::memset(&store, 0, sizeof(store));
    uint32_t a = 99, b = 99;
    CHECK(claim(&store, &a));
    CHECK(claim(&store, &b));
    CHECK_EQ(a, 0u);
    CHECK_EQ(b, 1u);
    store.slots[a].record = makeRecord("plain", 100);
    store.slots[b].record = makeRecord("gated", 200);

    // Claimed but not published: invisible, and the generation hasn't moved.
    Entry out[kSlots];
    CHECK_EQ(snapshot(&store, out, kSlots), 0u);
    CHECK_EQ(generation(&store), 0u);

    publish(&store, b);
    CHECK_EQ(generation(&store), 1u);
    CHECK_EQ(snapshot(&store, out, kSlots), 1u);
    CHECK_EQ(out[0].index, 1u);
    CHECK(std::strcmp(out[0].record.personality, "gated") == 0);

    publish(&store, a);
    CHECK_EQ(generation(&store), 2u);
    CHECK_EQ(snapshot(&store, out, kSlots), 2u);
    CHECK_EQ(out[0].index, 0u); // slot order, not publish order
    CHECK(std::strcmp(out[0].record.personality, "plain") == 0);
    CHECK_EQ(out[1].record.ns, 200u);

    // The output capacity bounds the copy.
    CHECK_EQ(snapshot(&store, out, 1), 1u);
    CHECK_EQ(snapshot(&store, nullptr, 0), 0u);
}

TEST(q7_publish_ignores_bad_index)
{
    Store store;
    std::memset(&store, 0, sizeof(store));
    publish(&store, 0);       // never claimed
    publish(&store, kSlots);  // out of range
    publish(nullptr, 0);
    CHECK_EQ(generation(&store), 0u);
    Entry out[kSlots];
    CHECK_EQ(snapshot(&store, out, kSlots), 0u);
}

TEST(q7_overflow_is_bounded)
{
    Store store;
    std::memset(&store, 0, sizeof(store));
    for (uint32_t i = 0; i < kSlots; i++) {
        uint32_t index = 99;
        CHECK(claim(&store, &index));
        CHECK_EQ(index, i);
        publish(&store, index);
    }
    uint32_t index = 77;
    CHECK(!claim(&store, &index));
    CHECK(!claim(&store, &index));
    CHECK_EQ(index, 77u); // untouched on refusal
    CHECK_EQ(overflow(&store), 2u);
    CHECK_EQ(store.claimed, kSlots);
    CHECK_EQ(generation(&store), kSlots);
    CHECK(!claim(nullptr, &index));
    CHECK(!claim(&store, nullptr));
}

// Concurrent claims never hand one slot out twice, never pass the last slot, and count every refusal.
TEST(q7_concurrent_claims)
{
    static Store store;
    std::memset(&store, 0, sizeof(store));
    constexpr int kThreads = 6, kPerThread = 5;
    std::vector<std::thread> threads;
    std::vector<int> got(kThreads, 0);
    for (int t = 0; t < kThreads; t++) {
        threads.emplace_back([t, &got] {
            for (int i = 0; i < kPerThread; i++) {
                uint32_t index;
                if (claim(&store, &index)) {
                    store.slots[index].record = makeRecord("plain", static_cast<uint64_t>(t));
                    publish(&store, index);
                    got[static_cast<size_t>(t)]++;
                }
            }
        });
    }
    for (std::thread &th : threads)
        th.join();
    int total = 0;
    for (int g : got)
        total += g;
    CHECK_EQ(total, static_cast<int>(kSlots));
    CHECK_EQ(overflow(&store), static_cast<uint32_t>(kThreads * kPerThread) - kSlots);
    CHECK_EQ(generation(&store), kSlots);
    Entry out[kSlots];
    CHECK_EQ(snapshot(&store, out, kSlots), kSlots);
    for (uint32_t i = 0; i < kSlots; i++)
        CHECK_EQ(out[i].index, i);
}

TEST(q7_copy_bounded)
{
    char buf[6];
    std::memset(buf, 'x', sizeof(buf));
    CHECK_EQ(copyBounded(buf, sizeof(buf), "gated"), 5u);
    CHECK(std::strcmp(buf, "gated") == 0);
    CHECK_EQ(copyBounded(buf, sizeof(buf), "IONDRVFramebuffer"), 5u);
    CHECK(std::strcmp(buf, "IONDR") == 0);
    CHECK_EQ(copyBounded(buf, sizeof(buf), nullptr), 0u);
    CHECK(buf[0] == 0);
    CHECK_EQ(copyBounded(buf, 1, "abc"), 0u);
    CHECK(buf[0] == 0);
    CHECK_EQ(copyBounded(nullptr, 4, "abc"), 0u);
    CHECK_EQ(copyBounded(buf, 0, "abc"), 0u);
}

TEST(q7_format_record)
{
    Entry e;
    std::memset(&e, 0, sizeof(e));
    e.index = 1;
    e.record = makeRecord("gated", 36912345678ull);
    e.record.gatePresent = true;
    e.record.gateLength = 1;
    char line[256];
    size_t n = formatRecord(line, sizeof(line), e);
    const std::string none = "RyzentoshQ7Probe: record 1: personality gated, t 36912345678 ns, score 30000, rgpu-gate "
                             "present (1 bytes), probe id 0x1a2, nub id 0x10f, IOFramebuffer client none";
    CHECK(std::string(line) == none);
    CHECK_EQ(n, none.size());

    e.record.client = ClientState::Present;
    e.record.clientId = 0x2b0;
    copyBounded(e.record.clientClass, sizeof(e.record.clientClass), "IONDRVFramebuffer");
    e.record.gatePresent = false;
    e.record.gateLength = 0;
    e.record.score = -5;
    formatRecord(line, sizeof(line), e);
    CHECK(std::string(line) == "RyzentoshQ7Probe: record 1: personality gated, t 36912345678 ns, score -5, rgpu-gate "
                                "absent, probe id 0x1a2, nub id 0x10f, IOFramebuffer client IONDRVFramebuffer id 0x2b0");

    e.record.client = ClientState::Present;
    e.record.clientInactive = true;
    formatRecord(line, sizeof(line), e);
    CHECK(std::string(line).find("client IONDRVFramebuffer id 0x2b0 (inactive)") != std::string::npos);

    e.record.client = ClientState::Unknown;
    e.record.scoreKnown = false;
    formatRecord(line, sizeof(line), e);
    CHECK(std::string(line).find("score unknown") != std::string::npos);
    CHECK(std::string(line).find("IOFramebuffer client unknown") != std::string::npos);

    // Cut to the buffer, always terminated.
    char small[20];
    n = formatRecord(small, sizeof(small), e);
    CHECK_EQ(n, sizeof(small) - 1);
    CHECK(std::strlen(small) == sizeof(small) - 1);
    CHECK(std::string(small) == "RyzentoshQ7Probe: r");
    CHECK_EQ(formatRecord(nullptr, 0, e), 0u);
}

TEST(q7_format_snapshot)
{
    NubFacts nub;
    std::memset(&nub, 0, sizeof(nub));
    char line[256];
    formatSnapshot(line, sizeof(line), 36900000000ull, 0, 0, nub);
    CHECK(std::string(line) ==
          "RyzentoshQ7Probe: snapshot: recorder start 36900000000 ns, 0 records, 0 overflow, nub not found");

    nub.found = true;
    nub.nubId = 0x10f;
    nub.gatePresent = true;
    nub.gateLength = 1;
    nub.client = ClientState::Present;
    nub.clientId = 0x2b0;
    nub.clientScoreKnown = true;
    nub.clientScore = 20000;
    copyBounded(nub.clientClass, sizeof(nub.clientClass), "IONDRVFramebuffer");
    formatSnapshot(line, sizeof(line), 36900000000ull, 2, 1, nub);
    CHECK(std::string(line) ==
          "RyzentoshQ7Probe: snapshot: recorder start 36900000000 ns, 2 records, 1 overflow, nub id 0x10f, rgpu-gate "
          "present (1 bytes), IOFramebuffer client IONDRVFramebuffer id 0x2b0 score 20000");

    nub.clientScoreKnown = false;
    nub.gatePresent = false;
    nub.client = ClientState::None;
    formatSnapshot(line, sizeof(line), 5, 0, 0, nub);
    CHECK(std::string(line) == "RyzentoshQ7Probe: snapshot: recorder start 5 ns, 0 records, 0 overflow, nub id "
                               "0x10f, rgpu-gate absent, IOFramebuffer client none");
}

TEST(q7_state_names)
{
    CHECK(std::strcmp(probeState(true), "disabled") == 0);
    CHECK(std::strcmp(probeState(false), "enabled") == 0);
    CHECK(std::strcmp(clientStateName(ClientState::Unknown), "unknown") == 0);
    CHECK(std::strcmp(clientStateName(ClientState::None), "none") == 0);
    CHECK(std::strcmp(clientStateName(ClientState::Present), "present") == 0);
}
