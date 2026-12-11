// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Rung 1 of ADR-0001's test ladder (test-only, behind the boot-arg gate): matches the RX 7900 XTX in its own match
// category, identifies it from data the firmware and IOKit already have, logs the result and publishes it as properties
// of this object. It never touches the GPU: no register, configuration-space or VRAM access, no provider open(), no
// registerService(), no IOFramebuffer. Removal: issue #35; the gate and this class go when the wrangler of ADR-0001
// Decision 2 exists.

#ifndef RYZENTOSH_GPU_IDENTIFY_SERVICE_H
#define RYZENTOSH_GPU_IDENTIFY_SERVICE_H

#include <IOKit/IOService.h>

#include "Identify.h"

class IOPCIDevice;
class OSDictionary;

class RyzentoshGPUIdentify : public IOService {
    OSDeclareDefaultStructors(RyzentoshGPUIdentify);

public:
    IOService *probe(IOService *provider, SInt32 *score) override;
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;

private:
    bool identifyPci(IOPCIDevice *pci, OSDictionary *report, rgpu::PciLocation *location, uint16_t *vendor,
                     uint16_t *device);
    void identifyConsole(OSDictionary *report);
    void identifyVbios(IOPCIDevice *pci, OSDictionary *report, const rgpu::PciLocation &location, bool haveLocation,
                       uint16_t vendor, uint16_t device);
    void identifyGateProperty(IOPCIDevice *pci, OSDictionary *report);

    rgpu::PciBar fBars[rgpu::kMaxPciBars];
    size_t fBarCount;
    rgpu::IdentifyResult fResult; // about 550 bytes: kept here, not on the kernel stack
    bool fGateAtProbe;            // Q7a: the DeviceProperties entry was on the nub in probe (same object as start)
};

#endif
