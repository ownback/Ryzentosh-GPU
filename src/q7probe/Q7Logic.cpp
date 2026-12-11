// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "Q7Logic.h"

namespace rgpu {
namespace q7 {

namespace {

// A bounded line: appends are cut at the buffer's end, which always holds a NUL.
class Line {
public:
    Line(char *buffer, size_t capacity) : fBuffer(buffer), fCapacity(capacity), fLength(0)
    {
        if (fBuffer && fCapacity)
            fBuffer[0] = 0;
    }

    void text(const char *s)
    {
        if (!fBuffer || fCapacity == 0 || !s)
            return;
        while (*s && fLength + 1 < fCapacity)
            fBuffer[fLength++] = *s++;
        fBuffer[fLength] = 0;
    }

    void decimal(uint64_t v)
    {
        char digits[24];
        size_t n = 0;
        do {
            digits[n++] = static_cast<char>('0' + v % 10);
            v /= 10;
        } while (v);
        char out[24];
        for (size_t i = 0; i < n; i++)
            out[i] = digits[n - 1 - i];
        out[n] = 0;
        text(out);
    }

    void signedDecimal(int64_t v)
    {
        if (v < 0) {
            text("-");
            decimal(0 - static_cast<uint64_t>(v)); // also right for INT64_MIN
        } else {
            decimal(static_cast<uint64_t>(v));
        }
    }

    void hex(uint64_t v)
    {
        static const char kDigits[] = "0123456789abcdef";
        char digits[17];
        size_t n = 0;
        do {
            digits[n++] = kDigits[v & 0xf];
            v >>= 4;
        } while (v);
        char out[20] = {'0', 'x'};
        for (size_t i = 0; i < n; i++)
            out[2 + i] = digits[n - 1 - i];
        out[2 + n] = 0;
        text(out);
    }

    size_t length() const { return fLength; }

private:
    char *fBuffer;
    size_t fCapacity;
    size_t fLength;
};

void gate(Line *line, bool present, uint32_t length)
{
    if (present) {
        line->text("rgpu-gate present (");
        line->decimal(length);
        line->text(" bytes)");
    } else {
        line->text("rgpu-gate absent");
    }
}

void client(Line *line, ClientState state, const char *className, uint64_t id)
{
    line->text("IOFramebuffer client ");
    if (state == ClientState::Present) {
        line->text(className[0] ? className : "(no class)");
        line->text(" id ");
        line->hex(id);
    } else {
        line->text(clientStateName(state));
    }
}

} // namespace

bool claim(Store *store, uint32_t *index)
{
    if (!store || !index)
        return false;
    uint32_t current = __atomic_load_n(&store->claimed, __ATOMIC_RELAXED);
    for (;;) {
        if (current >= kSlots) {
            __atomic_fetch_add(&store->overflow, 1u, __ATOMIC_RELAXED);
            return false;
        }
        // On failure, current is reloaded with the value another claim left.
        if (__atomic_compare_exchange_n(&store->claimed, &current, current + 1, false, __ATOMIC_ACQ_REL,
                                        __ATOMIC_RELAXED)) {
            *index = current;
            return true;
        }
    }
}

void publish(Store *store, uint32_t index)
{
    if (!store || index >= kSlots || index >= __atomic_load_n(&store->claimed, __ATOMIC_ACQUIRE))
        return;
    __atomic_store_n(&store->slots[index].ready, 1u, __ATOMIC_RELEASE);
    __atomic_fetch_add(&store->generation, 1u, __ATOMIC_RELEASE);
}

uint32_t generation(const Store *store) { return store ? __atomic_load_n(&store->generation, __ATOMIC_ACQUIRE) : 0; }

uint32_t overflow(const Store *store) { return store ? __atomic_load_n(&store->overflow, __ATOMIC_RELAXED) : 0; }

size_t snapshot(const Store *store, Entry *out, size_t capacity)
{
    if (!store || !out)
        return 0;
    uint32_t claimed = __atomic_load_n(&store->claimed, __ATOMIC_ACQUIRE);
    if (claimed > kSlots)
        claimed = kSlots;
    size_t n = 0;
    for (uint32_t i = 0; i < claimed && n < capacity; i++) {
        if (!__atomic_load_n(&store->slots[i].ready, __ATOMIC_ACQUIRE))
            continue;
        out[n].index = i;
        // An assignment, not memcpy: the kernel string.h memcpy calls memmove, outside kextcheck's allowed set.
        out[n].record = store->slots[i].record;
        n++;
    }
    return n;
}

size_t copyBounded(char *dst, size_t capacity, const char *src)
{
    if (!dst || capacity == 0)
        return 0;
    size_t n = 0;
    if (src)
        while (src[n] && n + 1 < capacity) {
            dst[n] = src[n];
            n++;
        }
    dst[n] = 0;
    return n;
}

size_t formatRecord(char *buffer, size_t capacity, const Entry &entry)
{
    const Record &r = entry.record;
    Line line(buffer, capacity);
    line.text("RyzentoshQ7Probe: record ");
    line.decimal(entry.index);
    line.text(": personality ");
    line.text(r.personality[0] ? r.personality : "unknown");
    line.text(", t ");
    line.decimal(r.ns);
    line.text(" ns, score ");
    if (r.scoreKnown)
        line.signedDecimal(r.score);
    else
        line.text("unknown");
    line.text(", ");
    gate(&line, r.gatePresent, r.gateLength);
    line.text(", probe id ");
    line.hex(r.selfId);
    line.text(", nub id ");
    line.hex(r.nubId);
    line.text(", ");
    client(&line, r.client, r.clientClass, r.clientId);
    if (r.client == ClientState::Present && r.clientInactive)
        line.text(" (inactive)");
    return line.length();
}

size_t formatSnapshot(char *buffer, size_t capacity, uint64_t recorderStartNs, uint32_t records, uint32_t overflowCount,
                      const NubFacts &nub)
{
    Line line(buffer, capacity);
    line.text("RyzentoshQ7Probe: snapshot: recorder start ");
    line.decimal(recorderStartNs);
    line.text(" ns, ");
    line.decimal(records);
    line.text(" records, ");
    line.decimal(overflowCount);
    line.text(" overflow, ");
    if (!nub.found) {
        line.text("nub not found");
        return line.length();
    }
    line.text("nub id ");
    line.hex(nub.nubId);
    line.text(", ");
    gate(&line, nub.gatePresent, nub.gateLength);
    line.text(", ");
    client(&line, nub.client, nub.clientClass, nub.clientId);
    if (nub.client == ClientState::Present && nub.clientScoreKnown) {
        line.text(" score ");
        line.signedDecimal(nub.clientScore);
    }
    return line.length();
}

const char *probeState(bool set) { return set ? "disabled" : "enabled"; }

const char *clientStateName(ClientState state)
{
    switch (state) {
    case ClientState::None:
        return "none";
    case ClientState::Present:
        return "present";
    case ClientState::Unknown:
        break;
    }
    return "unknown";
}

} // namespace q7
} // namespace rgpu
