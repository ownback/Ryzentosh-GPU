// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The Q7b probe (ADR-0001 Q7b, ownback/Ryzentosh#85). Test-only, in its own bundle RyzentoshQ7Probe.kext
// (com.ryzentosh.gpu.q7probe), installed once into the dev install's auxiliary KC by the owner and removed after the run;
// never part of RyzentoshGPU.kext. Removal: the bundle goes when Decision 1 is made.
//
// RyzentoshQ7Probe: two personalities on the RX 7900 XTX's IOPCIDevice in the IOFramebuffer match category at score
// 30000, one of them gated by an IOPropertyMatch on rgpu-gate. probe() records what it saw and always returns NULL, so
// IONDRV (score 20000) is the next candidate and attaches as before. It touches no hardware.
//
// RyzentoshQ7Recorder: on IOResources, in its own category; stays started and publishes the records, its own start time
// and, after the pass, what the GPU nub has (`ioreg -l -w0 -r -c RyzentoshQ7Recorder`).
//
// Kill switch: boot-arg -rgpuq7off. Probes return NULL without recording; the recorder publishes "disabled".

#ifndef RYZENTOSH_GPU_Q7_PROBE_H
#define RYZENTOSH_GPU_Q7_PROBE_H

#include <IOKit/IOService.h>

#include "Q7Logic.h"

class IOTimerEventSource;
class IOWorkLoop;

class RyzentoshQ7Probe : public IOService {
    OSDeclareDefaultStructors(RyzentoshQ7Probe);

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
};

class RyzentoshQ7Recorder : public IOService {
    OSDeclareDefaultStructors(RyzentoshQ7Recorder);

public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
    void free() override;

private:
    static void timerFired(OSObject *owner, IOTimerEventSource *sender);
    void tick();
    void publishRecords();
    void publishNub();
    void teardown();

    IOWorkLoop *fWorkLoop;
    IOTimerEventSource *fTimer;
    uint64_t fStartNs;
    uint32_t fTicks;
    uint32_t fSeenGeneration;
    uint32_t fLogged; // bit i: record i has had its log line
    rgpu::q7::Entry fEntries[rgpu::q7::kSlots]; // a snapshot buffer, kept here, not on the kernel stack
};

#endif
