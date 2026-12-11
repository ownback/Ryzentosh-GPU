// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "RyzentoshQ7Probe.h"

#include <IOKit/IOLib.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOWorkLoop.h>
#include <kern/clock.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include <mach/mach_time.h>
#include <pexpert/pexpert.h>

using namespace rgpu;

OSDefineMetaClassAndStructors(RyzentoshQ7Probe, IOService);
OSDefineMetaClassAndStructors(RyzentoshQ7Recorder, IOService);

namespace {

constexpr const char *kKillSwitch = "-rgpuq7off"; // contains no "-phx" (RB-0009)
constexpr const char *kPrimaryMatch = "0x744c1002";
constexpr uint32_t kPollMs = 1000;
constexpr uint32_t kWindowTicks = 120; // the recorder watches for about 120 s after its start, then takes its snapshot

// Written once by the module start routine, which runs before any probe() (OSKext::start before the matching that
// needed the kext goes on), and released by the module stop routine after every instance is gone. probe() never
// creates a symbol: IORegistryEntry::getProperty(const char *) would (OSSymbol::withCString).
q7::Store gStore; // zero-initialized: an empty store, no static initializer
bool gKillSwitch;
bool gReady; // all symbols below exist
const OSSymbol *gGateKey;        // "rgpu-gate"
const OSSymbol *gPersonalityKey; // "RGPUQ7Personality", in each personality
const OSSymbol *gFramebufferCategory; // "IOFramebuffer"

uint64_t nanosecondsSinceBoot()
{
    uint64_t ns = 0;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns;
}

void putNumber(OSDictionary *dict, const char *key, unsigned long long value, unsigned int bits)
{
    if (!dict)
        return;
    if (OSNumber *n = OSNumber::withNumber(value, bits)) {
        dict->setObject(key, n);
        n->release();
    }
}

void putString(OSDictionary *dict, const char *key, const char *value)
{
    if (!dict || !value)
        return;
    if (OSString *s = OSString::withCString(value)) {
        dict->setObject(key, s);
        s->release();
    }
}

void putBool(OSDictionary *dict, const char *key, bool value)
{
    if (dict)
        dict->setObject(key, value ? kOSBooleanTrue : kOSBooleanFalse);
}

// The nub's clients other than the probing instance: during probe() the matching thread has already attached this
// instance to the nub with its IOMatchCategory set (IOService::probeCandidates), so IOService::copyClientWithCategory
// would return the probe itself. The iterator is the one allocation on the probe path (no exported call walks the
// children without one); its failure reads Unknown, never None.
void findFramebufferClient(IOService *nub, const IOService *self, q7::Record *r)
{
    r->client = q7::ClientState::Unknown;
    OSIterator *clients = nub->getClientIterator();
    if (!clients)
        return;
    r->client = q7::ClientState::None;
    while (OSObject *object = clients->getNextObject()) {
        IOService *client = OSDynamicCast(IOService, object);
        if (!client || client == self)
            continue;
        const OSObject *category = client->getProperty(gIOMatchCategoryKey);
        if (!category || !gFramebufferCategory->isEqualTo(category))
            continue;
        r->client = q7::ClientState::Present;
        r->clientId = client->getRegistryEntryID();
        r->clientInactive = client->isInactive();
        q7::copyBounded(r->clientClass, sizeof(r->clientClass), client->getMetaClass()->getClassName());
        break;
    }
    clients->release();
}

void logLine(const char *line)
{
    IOLog("%s\n", line);
}

} // namespace

extern "C" kern_return_t RyzentoshQ7ModuleStart(kmod_info_t *, void *);
extern "C" kern_return_t RyzentoshQ7ModuleStop(kmod_info_t *, void *);

// The module start routine (_realmain, src/q7probe/kmod_info.c). Never fails: without its symbols the probe records
// nothing and the recorder says so.
extern "C" kern_return_t RyzentoshQ7ModuleStart(kmod_info_t *, void *)
{
    uint32_t value = 0;
    gKillSwitch = PE_parse_boot_argn(kKillSwitch, &value, sizeof(value));
    gGateKey = OSSymbol::withCString("rgpu-gate");
    gPersonalityKey = OSSymbol::withCString("RGPUQ7Personality");
    gFramebufferCategory = OSSymbol::withCString("IOFramebuffer");
    gReady = gGateKey && gPersonalityKey && gFramebufferCategory;
    return KERN_SUCCESS;
}

extern "C" kern_return_t RyzentoshQ7ModuleStop(kmod_info_t *, void *)
{
    gReady = false;
    OSSafeReleaseNULL(gGateKey);
    OSSafeReleaseNULL(gPersonalityKey);
    OSSafeReleaseNULL(gFramebufferCategory);
    return KERN_SUCCESS;
}

// Records and returns NULL, always: no hardware, no configuration space, no mapping, no IOPCIDevice call, no
// IOService::probe. The calls here and the locks they take are listed with their xnu source lines in the PR.
IOService *RyzentoshQ7Probe::probe(IOService *provider, SInt32 *score)
{
    if (gKillSwitch || !gReady || !provider)
        return nullptr;
    uint32_t index = 0;
    if (!q7::claim(&gStore, &index))
        return nullptr; // counted as overflow
    q7::Record *r = &gStore.slots[index].record;
    r->ns = nanosecondsSinceBoot();
    r->scoreKnown = score != nullptr;
    r->score = score ? *score : 0;
    const OSString *name = OSDynamicCast(OSString, getProperty(gPersonalityKey));
    q7::copyBounded(r->personality, sizeof(r->personality), name ? name->getCStringNoCopy() : "unknown");
    if (OSObject *gate = provider->copyProperty(gGateKey)) {
        const OSData *data = OSDynamicCast(OSData, gate);
        r->gatePresent = true;
        r->gateLength = data ? data->getLength() : 0;
        gate->release();
    }
    r->selfId = getRegistryEntryID();
    r->nubId = provider->getRegistryEntryID();
    findFramebufferClient(provider, this, r);
    q7::publish(&gStore, index);
    return nullptr;
}

bool RyzentoshQ7Recorder::start(IOService *provider)
{
    if (!IOService::start(provider))
        return false;
    fStartNs = nanosecondsSinceBoot();
    setProperty("RGPUQ7Version", q7::kVersion);
    setProperty("RGPUQ7RecorderStartNs", fStartNs, 64);
    setProperty("RGPUQ7State", q7::probeState(gKillSwitch)); // "disabled" when -rgpuq7off is set
    setProperty("RGPUQ7SymbolsReady", gReady);
    if (gKillSwitch) {
        IOLog("RyzentoshQ7Probe: recorder start %llu ns: kill switch %s set: disabled\n",
              static_cast<unsigned long long>(fStartNs), kKillSwitch);
        return true;
    }
    IOLog("RyzentoshQ7Probe: recorder start %llu ns, version %s\n", static_cast<unsigned long long>(fStartNs),
          q7::kVersion);
    publishRecords();
    fWorkLoop = IOWorkLoop::workLoop();
    fTimer = fWorkLoop ? IOTimerEventSource::timerEventSource(this, &RyzentoshQ7Recorder::timerFired) : nullptr;
    if (!fTimer || fWorkLoop->addEventSource(fTimer) != kIOReturnSuccess) {
        // Stays started with what it has; no window, so take the snapshot now.
        OSSafeReleaseNULL(fTimer);
        OSSafeReleaseNULL(fWorkLoop);
        IOLog("RyzentoshQ7Probe: recorder: no timer: snapshot now\n");
        publishNub();
        return true;
    }
    fTimer->setTimeoutMS(kPollMs);
    return true;
}

void RyzentoshQ7Recorder::timerFired(OSObject *owner, IOTimerEventSource *)
{
    if (RyzentoshQ7Recorder *self = OSDynamicCast(RyzentoshQ7Recorder, owner))
        self->tick();
}

// On the recorder's work loop, once a second for the window, then once more for the snapshot.
void RyzentoshQ7Recorder::tick()
{
    if (q7::generation(&gStore) != fSeenGeneration)
        publishRecords();
    if (++fTicks < kWindowTicks) {
        fTimer->setTimeoutMS(kPollMs);
        return;
    }
    publishRecords();
    publishNub();
}

void RyzentoshQ7Recorder::publishRecords()
{
    const uint32_t generation = q7::generation(&gStore); // before the copy: a later record bumps it again
    const size_t count = q7::snapshot(&gStore, fEntries, q7::kSlots);
    OSArray *records = OSArray::withCapacity(count ? static_cast<unsigned int>(count) : 1);
    for (size_t i = 0; i < count; i++) {
        const q7::Entry &e = fEntries[i];
        const q7::Record &r = e.record;
        OSDictionary *dict = OSDictionary::withCapacity(12);
        putNumber(dict, "Index", e.index, 32);
        putString(dict, "Personality", r.personality);
        putNumber(dict, "NsSinceBoot", r.ns, 64);
        if (r.scoreKnown)
            putNumber(dict, "Score", static_cast<uint32_t>(r.score), 32);
        putBool(dict, "GatePresent", r.gatePresent);
        putNumber(dict, "GateLength", r.gateLength, 32);
        putNumber(dict, "ProbeRegistryID", r.selfId, 64);
        putNumber(dict, "NubRegistryID", r.nubId, 64);
        putString(dict, "FramebufferClient", q7::clientStateName(r.client));
        if (r.client == q7::ClientState::Present) {
            putString(dict, "FramebufferClientClass", r.clientClass);
            putNumber(dict, "FramebufferClientRegistryID", r.clientId, 64);
            putBool(dict, "FramebufferClientInactive", r.clientInactive);
        }
        if (records && dict)
            records->setObject(dict);
        OSSafeReleaseNULL(dict);
        if (e.index < 32 && !(fLogged & (1u << e.index))) {
            char line[256];
            q7::formatRecord(line, sizeof(line), e);
            logLine(line);
            fLogged |= 1u << e.index;
        }
    }
    if (records) {
        setProperty("RGPUQ7Records", records);
        records->release();
    }
    setProperty("RGPUQ7Overflow", q7::overflow(&gStore), 32);
    setProperty("RGPUQ7Generation", generation, 32);
    fSeenGeneration = generation;
}

// Finds the GPU nub by matching, records or not, and publishes what it has now: its IOFramebuffer client (IONDRV
// expected), that client's IOProbeScore (the post-probe score, IOService::probeCandidates) and rgpu-gate.
void RyzentoshQ7Recorder::publishNub()
{
    q7::NubFacts facts;
    memset(&facts, 0, sizeof(facts));
    OSDictionary *dict = OSDictionary::withCapacity(10);
    OSDictionary *matching = IOService::serviceMatching("IOPCIDevice");
    if (matching)
        putString(matching, "IOPCIPrimaryMatch", kPrimaryMatch);
    IOService *nub = matching ? IOService::copyMatchingService(matching) : nullptr;
    OSSafeReleaseNULL(matching);
    if (nub) {
        facts.found = true;
        facts.nubId = nub->getRegistryEntryID();
        if (OSObject *gate = gReady ? nub->copyProperty(gGateKey) : nullptr) {
            const OSData *data = OSDynamicCast(OSData, gate);
            facts.gatePresent = true;
            facts.gateLength = data ? data->getLength() : 0;
            if (data && dict) {
                const size_t n = facts.gateLength < q7::kGateBytesCap ? facts.gateLength : q7::kGateBytesCap;
                if (OSData *bytes = OSData::withBytes(data->getBytesNoCopy(), static_cast<unsigned int>(n))) {
                    dict->setObject("GateBytes", bytes);
                    bytes->release();
                }
            }
            gate->release();
        }
        facts.client = q7::ClientState::Unknown;
        if (gReady) {
            IOService *client = nub->copyClientWithCategory(gFramebufferCategory);
            facts.client = client ? q7::ClientState::Present : q7::ClientState::None;
            if (client) {
                facts.clientId = client->getRegistryEntryID();
                q7::copyBounded(facts.clientClass, sizeof(facts.clientClass),
                                client->getMetaClass()->getClassName());
                if (OSObject *score = client->copyProperty("IOProbeScore")) {
                    if (const OSNumber *n = OSDynamicCast(OSNumber, score)) {
                        facts.clientScoreKnown = true;
                        facts.clientScore = static_cast<int32_t>(n->unsigned32BitValue());
                    }
                    score->release();
                }
                client->release();
            }
        }
        nub->release();
    }
    putBool(dict, "Found", facts.found);
    if (facts.found) {
        putNumber(dict, "NubRegistryID", facts.nubId, 64);
        putBool(dict, "GatePresent", facts.gatePresent);
        putNumber(dict, "GateLength", facts.gateLength, 32);
        putString(dict, "FramebufferClient", q7::clientStateName(facts.client));
        if (facts.client == q7::ClientState::Present) {
            putString(dict, "FramebufferClientClass", facts.clientClass);
            putNumber(dict, "FramebufferClientRegistryID", facts.clientId, 64);
            if (facts.clientScoreKnown)
                putNumber(dict, "FramebufferClientProbeScore", static_cast<uint32_t>(facts.clientScore), 32);
        }
    }
    const uint64_t now = nanosecondsSinceBoot();
    putNumber(dict, "SnapshotNsSinceBoot", now, 64);
    if (dict) {
        setProperty("RGPUQ7Nub", dict);
        dict->release();
    }
    size_t records = q7::snapshot(&gStore, fEntries, q7::kSlots);
    char line[256];
    q7::formatSnapshot(line, sizeof(line), fStartNs, static_cast<uint32_t>(records), q7::overflow(&gStore), facts);
    logLine(line);
}

void RyzentoshQ7Recorder::teardown()
{
    if (fTimer) {
        fTimer->cancelTimeout();
        if (fWorkLoop)
            fWorkLoop->removeEventSource(fTimer); // takes the work loop's gate: no tick runs after this
    }
    OSSafeReleaseNULL(fTimer);
    OSSafeReleaseNULL(fWorkLoop);
}

void RyzentoshQ7Recorder::stop(IOService *provider)
{
    teardown();
    IOService::stop(provider);
}

void RyzentoshQ7Recorder::free()
{
    teardown();
    IOService::free();
}
