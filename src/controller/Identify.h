// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Rung 1 of ADR-0001's test ladder: identify the GPU without touching it. Everything here works on bytes the caller
// already has (IORegistry properties of the PCI nub, the ACPI VFCT table, the boot console description). No register,
// configuration-space or VRAM access. Kernel-safe: no allocation, no libc beyond memcpy/memset.

#ifndef RYZENTOSH_GPU_IDENTIFY_H
#define RYZENTOSH_GPU_IDENTIFY_H

#include <stddef.h>
#include <stdint.h>

#include "../framebuffer/vbios/AtomBios.h"

namespace rgpu {

// Bus, device and function, from the first cell of the nub's "reg" property. IOPCIFamily stores its cells as native
// (little-endian on x86) 32-bit words, struct IOPCIPhysicalAddress; the bit layout of phys.hi is the Open Firmware PCI
// binding's: bus in 23:16, device in 15:11, function in 10:8, register in 7:0.
struct PciLocation {
    uint8_t bus;
    uint8_t device;
    uint8_t function;
};

bool parsePciLocation(const uint8_t *reg, size_t length, PciLocation *out);

// A 32-bit little-endian cell, as IOPCIFamily stores "vendor-id", "device-id" and friends (4 bytes, value in the low
// bits). False when fewer than 4 bytes are there.
bool readPciCell(const uint8_t *bytes, size_t length, uint32_t *out);

// One BAR from the nub's "assigned-addresses" property: five 32-bit cells per entry (phys.hi, phys.mid, phys.lo,
// size.hi, size.lo), little-endian as above. The low byte of phys.hi is the configuration register of the BAR (0x10,
// 0x14, ... 0x24, 0x30 for the expansion ROM). On 25G241 IOPCIFamily marks the 64-bit BARs of this GPU space 2.
struct PciBar {
    uint8_t configRegister;
    uint8_t space;   // phys.hi bits 25:24: 1 = I/O, 2 = memory, 3 = 64-bit memory
    bool prefetchable;
    uint64_t base;
    uint64_t length;
};

constexpr size_t kMaxPciBars = 7;

// Returns how many entries were decoded into out[0..max). Entries of a zero length are skipped. A trailing partial
// entry is ignored. Never reads past length.
size_t parseAssignedAddresses(const uint8_t *bytes, size_t length, PciBar *out, size_t max);

// The kernel's console base address carries flags in its two low bits (bit 0: the address is physical); the kernel
// masks them off before it uses the address (KDK 25G241 initialize_screen: & ~3). Rungs 1A and 1B saw 0xC80000001 for a
// framebuffer at the start of BAR0 (#39).
constexpr uint64_t kConsoleBaseFlagBits = 3;
constexpr uint64_t consoleBaseAddress(uint64_t baseWithFlags) { return baseWithFlags & ~kConsoleBaseFlagBits; }
constexpr uint32_t consoleBaseFlags(uint64_t baseWithFlags)
{
    return static_cast<uint32_t>(baseWithFlags & kConsoleBaseFlagBits);
}

// Where the boot console (the GOP framebuffer the firmware left) lies within the BARs. `base` is an address without the
// flag bits (consoleBaseAddress).
struct ConsolePlacement {
    bool inside;          // the whole console (rowBytes * height) is inside one memory BAR
    uint8_t configRegister;
    uint64_t offset;      // from the BAR's base
    uint64_t bytes;       // rowBytes * height
};

// False for a console without size (rowBytes or height 0) or when the size overflows. inside stays false when no memory
// BAR holds all of it.
bool placeConsole(uint64_t base, uint64_t rowBytes, uint64_t height, const PciBar *bars, size_t count,
                  ConsolePlacement *out);

enum class IdentifyStatus : uint8_t {
    Ok,          // the device's image was found and parsed
    NoVfct,      // no table, or not a VFCT table
    NoImage,     // the table lists no image for this device
    ParseFailed, // an image was found and parseVbios refused it; see vbiosError
};

struct IdentifyResult {
    IdentifyStatus status;
    VbiosError vbiosError;
    size_t imageLength;
    bool idMatches; // the image's own PCI ids name this device; meaningful only when status is Ok
    VbiosInfo info; // filled only when status is Ok
};

// Finds the device's image in the VFCT table and parses it. Read-only on the table.
IdentifyStatus identifyFromVfct(const uint8_t *vfct, size_t length, uint16_t vendor, uint16_t device,
                                const VfctAddress *address, IdentifyResult *out);

const char *identifyStatusName(IdentifyStatus status);
const char *vbiosErrorName(VbiosError error);
const char *connectorName(VbiosConnector connector);

// "A" for transmitter 0 (UNIPHY A), "B" for 1, ... "?" for 0xff or anything past G.
const char *transmitterName(uint8_t transmitter);

} // namespace rgpu

#endif
