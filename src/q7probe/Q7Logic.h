// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The pure part of the Q7b probe (ADR-0001 Q7b, ownback/Ryzentosh#85; test-only, its own bundle
// RyzentoshQ7Probe.kext): the bounded record store the GPU probe() writes and the recorder reads, bounded string copies,
// and the log lines. Kernel-safe and host-testable: no allocation, no lock, no libc beyond memcpy/memset; the atomics are
// the compiler's __atomic builtins on plain integers, which compile inline (no import, no static initializer).
//
// The store is written by probe() during IOKit matching and read by the recorder on its own work loop. A probe claims a
// slot with a compare-and-swap that never goes past the last slot (a full store counts an overflow instead), fills the
// record, then sets the slot's ready flag with release order and bumps the generation. Readers load the generation and
// the ready flags with acquire order and copy only ready slots. Slots are written once and never reused, so a ready
// record can't change under a reader. No lock means nothing to initialize before the first probe() and nothing the
// matching thread can wait on.

#ifndef RYZENTOSH_GPU_Q7_LOGIC_H
#define RYZENTOSH_GPU_Q7_LOGIC_H

#include <stddef.h>
#include <stdint.h>

namespace rgpu {
namespace q7 {

constexpr const char *kVersion = "1.0.0"; // equals CFBundleVersion in src/q7probe/Info.plist (kextcheck)
constexpr uint32_t kSlots = 8;            // the two GPU personalities probe at most a few times per boot
constexpr size_t kNameCap = 24;           // personality name, NUL included
constexpr size_t kClassCap = 64;          // a client's class name, NUL included
constexpr size_t kGateBytesCap = 16;      // the bytes of the nub's rgpu-gate the recorder publishes

// Whether the nub had another client in the IOFramebuffer match category when probe() ran. Unknown means the lookup
// itself couldn't run (no symbol, no iterator): it must never read as None.
enum class ClientState : uint8_t { Unknown = 0, None = 1, Present = 2 };

struct Record {
    uint64_t ns;       // since boot (mach_absolute_time)
    uint64_t selfId;   // registry entry ID of the probing instance
    uint64_t nubId;    // registry entry ID of the provider
    uint64_t clientId; // registry entry ID of the IOFramebuffer client, when Present
    int32_t score;     // *score as probe() received it
    uint32_t gateLength;
    bool scoreKnown;
    bool gatePresent;
    bool clientInactive;
    ClientState client;
    char personality[kNameCap];
    char clientClass[kClassCap];
};

struct Slot {
    Record record;
    uint32_t ready; // 0 until the record is complete; set with release order
};

// Zero-initialized static storage is a valid empty store.
struct Store {
    uint32_t claimed;    // slots handed out, never above kSlots
    uint32_t overflow;   // claims refused because every slot was taken
    uint32_t generation; // bumped once per published record
    Slot slots[kSlots];
};

// Claims the next free slot. False when the store is full: the claim is counted as an overflow.
bool claim(Store *store, uint32_t *index);
// Marks a claimed slot ready and bumps the generation. Ignores an index that was never handed out.
void publish(Store *store, uint32_t index);
uint32_t generation(const Store *store);
uint32_t overflow(const Store *store);

struct Entry {
    uint32_t index;
    Record record;
};
// Copies every ready record, in slot order, into out (at most capacity). A claimed slot that isn't ready yet is skipped;
// it appears in a later snapshot, after its generation bump.
size_t snapshot(const Store *store, Entry *out, size_t capacity);

// Copies src into dst (capacity bytes, NUL included), cut to fit. A null src copies "". Returns the length copied.
size_t copyBounded(char *dst, size_t capacity, const char *src);

// What the recorder found when it looked the GPU nub up by matching, after the probe pass.
struct NubFacts {
    bool found;
    uint64_t nubId;
    bool gatePresent;
    uint32_t gateLength;
    ClientState client;
    uint64_t clientId;
    bool clientScoreKnown;
    int64_t clientScore;
    char clientClass[kClassCap];
};

// One log line per record and one for the snapshot: what was seen, never a verdict. Both always NUL-terminate and
// return the length written (cut to the buffer).
size_t formatRecord(char *buffer, size_t capacity, const Entry &entry);
size_t formatSnapshot(char *buffer, size_t capacity, uint64_t recorderStartNs, uint32_t records, uint32_t overflowCount,
                      const NubFacts &nub);

// The probe's state the recorder publishes (RGPUQ7State): "disabled" when the kill switch is set, else "enabled".
const char *probeState(bool set);
const char *clientStateName(ClientState state);

} // namespace q7
} // namespace rgpu

#endif
