// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Rung-1 identification logic. The property bytes follow IOPCIFamily's layout (little-endian cells on x86); the
// values are this machine's PCI facts as ioreg shows them on 25G241 (bus 3, 1002:744c, BAR addresses and sizes,
// nothing identifying) or invented. No VBIOS bytes: the parser's own tests cover images.

#include "check.h"

#include "../../src/controller/Identify.h"

#include <cstring>
#include <vector>

using namespace rgpu;

namespace {

using Bytes = std::vector<uint8_t>;

void le32(Bytes *b, uint32_t v)
{
    b->push_back(static_cast<uint8_t>(v));
    b->push_back(static_cast<uint8_t>(v >> 8));
    b->push_back(static_cast<uint8_t>(v >> 16));
    b->push_back(static_cast<uint8_t>(v >> 24));
}

// One "assigned-addresses" entry: phys.hi, phys.mid, phys.lo, size.hi, size.lo.
void entry(Bytes *b, uint32_t hi, uint64_t base, uint64_t size)
{
    le32(b, hi);
    le32(b, static_cast<uint32_t>(base >> 32));
    le32(b, static_cast<uint32_t>(base));
    le32(b, static_cast<uint32_t>(size >> 32));
    le32(b, static_cast<uint32_t>(size));
}

// phys.hi for bus 3, device 0, function 0: space in bits 25:24, prefetchable bit 30, register in the low byte.
constexpr uint32_t hiFor(uint32_t space, bool prefetch, uint8_t reg)
{
    return (prefetch ? 0x40000000u : 0u) | (space << 24) | (3u << 16) | reg;
}

Bytes gpuBars()
{
    Bytes b;
    entry(&b, hiFor(3, true, 0x10), 0xc80000000ull, 0x40000000ull); // VRAM aperture, 1 GiB
    entry(&b, hiFor(3, true, 0x18), 0xcc0000000ull, 0x10000000ull); // 256 MiB
    entry(&b, hiFor(1, false, 0x20), 0x1000, 0x100);                 // I/O
    entry(&b, hiFor(2, false, 0x24), 0xdfb00000ull, 0x100000ull);     // registers, 1 MiB
    entry(&b, hiFor(2, true, 0x30), 0xdfc00000ull, 0x20000ull);       // expansion ROM
    return b;
}

} // namespace

TEST(identify_pci_location)
{
    PciLocation at = {};
    const uint8_t reg[] = {0x00, 0x00, 0x03, 0x00, 0, 0, 0, 0}; // the GPU's "reg" on 25G241: bus 3, device 0, fn 0
    CHECK(parsePciLocation(reg, sizeof(reg), &at));
    CHECK_EQ(at.bus, 3);
    CHECK_EQ(at.device, 0);
    CHECK_EQ(at.function, 0);
    const uint8_t other[] = {0x10, 0x0b, 0x14, 0x00}; // bus 0x14, device 1, function 3, register 0x10
    CHECK(parsePciLocation(other, sizeof(other), &at));
    CHECK_EQ(at.bus, 0x14);
    CHECK_EQ(at.device, 1);
    CHECK_EQ(at.function, 3);
    const uint8_t top[] = {0xff, 0xff, 0xff, 0xff};
    CHECK(parsePciLocation(top, sizeof(top), &at));
    CHECK_EQ(at.bus, 0xff);
    CHECK_EQ(at.device, 0x1f);
    CHECK_EQ(at.function, 7);
    CHECK(!parsePciLocation(reg, 3, &at));
    CHECK(!parsePciLocation(nullptr, 8, &at));
    CHECK(!parsePciLocation(reg, sizeof(reg), nullptr));
}

// The GPU nub's whole "reg" as ioreg prints it on 25G241: the configuration entry and five BAR entries, 120 bytes.
// The kext copies only the first entry (a property longer than the buffer once made it drop the location);
// parsePciLocation needs only the first cell.
TEST(identify_pci_location_live_reg)
{
    Bytes reg;
    le32(&reg, 0x00030000); // configuration space of 3:0.0
    for (int i = 0; i < 4; i++)
        le32(&reg, 0);
    const uint32_t bars[5][2] = {{0x42030010, 0x40000000}, {0x42030018, 0x10000000}, {0x01030020, 0x100},
                                 {0x02030024, 0x100000}, {0x02030030, 0x20000}};
    for (const auto &bar : bars) {
        le32(&reg, bar[0]);
        le32(&reg, 0);
        le32(&reg, 0);
        le32(&reg, 0);
        le32(&reg, bar[1]);
    }
    CHECK_EQ(reg.size(), size_t(120));
    PciLocation at = {};
    for (const size_t prefix : {size_t(4), size_t(20), reg.size()}) {
        at = PciLocation{};
        CHECK(parsePciLocation(reg.data(), prefix, &at));
        CHECK_EQ(at.bus, 3);
        CHECK_EQ(at.device, 0);
        CHECK_EQ(at.function, 0);
    }
}

TEST(identify_pci_cells)
{
    uint32_t v = 0;
    const uint8_t vendor[] = {0x02, 0x10, 0x00, 0x00};
    const uint8_t device[] = {0x4c, 0x74, 0x00, 0x00};
    const uint8_t classCode[] = {0x00, 0x00, 0x03, 0x00};
    CHECK(readPciCell(vendor, sizeof(vendor), &v));
    CHECK_EQ(v, 0x1002u);
    CHECK(readPciCell(device, sizeof(device), &v));
    CHECK_EQ(v, 0x744cu);
    CHECK(readPciCell(classCode, sizeof(classCode), &v));
    CHECK_EQ(v, 0x030000u);
    CHECK(!readPciCell(vendor, 2, &v));
    CHECK(!readPciCell(nullptr, 4, &v));
}

// The GPU's "assigned-addresses" exactly as ioreg prints it on 25G241.
TEST(identify_assigned_addresses_live_bytes)
{
    const uint8_t live[] = {
        0x10, 0x00, 0x03, 0xc2, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40,
        0x18, 0x00, 0x03, 0xc2, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
        0x20, 0x00, 0x03, 0x81, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
        0x24, 0x00, 0x03, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xb0, 0xdf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00,
        0x30, 0x00, 0x03, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xc0, 0xdf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00,
    }; // five entries of 20 bytes: reg 0x10, 0x18, 0x20 (I/O), 0x24, 0x30 (ROM)
    PciBar bars[kMaxPciBars] = {};
    CHECK_EQ(parseAssignedAddresses(live, sizeof(live), bars, kMaxPciBars), size_t(5));
    CHECK_EQ(bars[0].configRegister, 0x10);
    CHECK_EQ(bars[0].space, 2);
    CHECK(bars[0].prefetchable);
    CHECK_EQ(bars[0].base, 0xc80000000ull);
    CHECK_EQ(bars[0].length, 0x40000000ull); // 1 GiB of the 24 GiB VRAM is reachable through BAR0
    CHECK_EQ(bars[1].configRegister, 0x18);
    CHECK_EQ(bars[1].base, 0xcc0000000ull);
    CHECK_EQ(bars[1].length, 0x10000000ull);
    CHECK_EQ(bars[2].configRegister, 0x20);
    CHECK_EQ(bars[2].space, 1);
    CHECK_EQ(bars[2].base, 0x1000ull);
    CHECK_EQ(bars[2].length, 0x100ull);
    CHECK_EQ(bars[3].configRegister, 0x24);
    CHECK_EQ(bars[3].space, 2);
    CHECK(!bars[3].prefetchable);
    CHECK_EQ(bars[3].base, 0xdfb00000ull);
    CHECK_EQ(bars[3].length, 0x100000ull);
    CHECK_EQ(bars[4].configRegister, 0x30);
    CHECK_EQ(bars[4].base, 0xdfc00000ull);
    CHECK_EQ(bars[4].length, 0x20000ull);
    PciLocation at = {};
    CHECK(parsePciLocation(live, sizeof(live), &at)); // phys.hi carries the location too
    CHECK_EQ(at.bus, 3);
}

TEST(identify_assigned_addresses)
{
    const Bytes b = gpuBars();
    PciBar bars[kMaxPciBars] = {};
    CHECK_EQ(parseAssignedAddresses(b.data(), b.size(), bars, kMaxPciBars), size_t(5));
    CHECK_EQ(bars[0].configRegister, 0x10);
    CHECK_EQ(bars[0].space, 3);
    CHECK(bars[0].prefetchable);
    CHECK_EQ(bars[0].base, 0xc80000000ull);
    CHECK_EQ(bars[0].length, 0x40000000ull);
    CHECK_EQ(bars[2].space, 1);
    CHECK(!bars[2].prefetchable);
    CHECK_EQ(bars[3].configRegister, 0x24);
    CHECK_EQ(bars[3].space, 2);
    CHECK_EQ(bars[3].base, 0xdfb00000ull);
    CHECK_EQ(bars[4].configRegister, 0x30);

    // Room for fewer: the first ones, no write past max.
    PciBar two[3] = {};
    two[2].configRegister = 0xee;
    CHECK_EQ(parseAssignedAddresses(b.data(), b.size(), two, 2), size_t(2));
    CHECK_EQ(two[1].configRegister, 0x18);
    CHECK_EQ(two[2].configRegister, 0xee);

    // A trailing partial entry is ignored; every cut length decodes only whole entries.
    for (size_t cut = 0; cut <= b.size(); cut++) {
        PciBar out[kMaxPciBars] = {};
        CHECK_EQ(parseAssignedAddresses(b.data(), cut, out, kMaxPciBars), cut / 20);
    }

    // A zero-length entry is skipped, not counted.
    Bytes withEmpty;
    entry(&withEmpty, hiFor(3, true, 0x10), 0xc80000000ull, 0);
    entry(&withEmpty, hiFor(2, false, 0x24), 0xdfb00000ull, 0x100000ull);
    PciBar out[kMaxPciBars] = {};
    CHECK_EQ(parseAssignedAddresses(withEmpty.data(), withEmpty.size(), out, kMaxPciBars), size_t(1));
    CHECK_EQ(out[0].configRegister, 0x24);

    // A size above 4 GiB uses size.hi.
    Bytes big;
    entry(&big, hiFor(3, true, 0x10), 0x8000000000ull, 0x600000000ull);
    CHECK_EQ(parseAssignedAddresses(big.data(), big.size(), out, kMaxPciBars), size_t(1));
    CHECK_EQ(out[0].length, 0x600000000ull);

    CHECK_EQ(parseAssignedAddresses(nullptr, 100, out, kMaxPciBars), size_t(0));
    CHECK_EQ(parseAssignedAddresses(b.data(), b.size(), nullptr, kMaxPciBars), size_t(0));
}

TEST(identify_console_placement)
{
    const Bytes b = gpuBars();
    PciBar bars[kMaxPciBars] = {};
    const size_t n = parseAssignedAddresses(b.data(), b.size(), bars, kMaxPciBars);
    ConsolePlacement place;

    // 2560x1440 at 32 bpp, 1 MiB into the VRAM aperture.
    CHECK(placeConsole(0xc80100000ull, 10240, 1440, bars, n, &place));
    CHECK(place.inside);
    CHECK_EQ(place.configRegister, 0x10);
    CHECK_EQ(place.offset, 0x100000ull);
    CHECK_EQ(place.bytes, 10240ull * 1440);

    // Exactly filling the end of the aperture is inside; one byte more is not.
    const uint64_t end = 0xc80000000ull + 0x40000000ull;
    CHECK(placeConsole(end - 10240ull * 1440, 10240, 1440, bars, n, &place));
    CHECK(place.inside);
    CHECK(placeConsole(end - 10240ull * 1440 + 1, 10240, 1440, bars, n, &place));
    CHECK(!place.inside);
    // The aperture's end is the next BAR's base: there it lies in that BAR.
    CHECK(placeConsole(end, 10240, 1440, bars, n, &place));
    CHECK(place.inside);
    CHECK_EQ(place.configRegister, 0x18);
    CHECK_EQ(place.offset, 0ull);

    // Below every BAR, and in the I/O BAR's numbers: not inside a memory BAR.
    CHECK(placeConsole(0x80000000ull, 10240, 1440, bars, n, &place));
    CHECK(!place.inside);
    CHECK(placeConsole(0x1000, 0x10, 1, bars, n, &place));
    CHECK(!place.inside);

    // In the register BAR (a 32-bit memory BAR) when it fits there.
    CHECK(placeConsole(0xdfb00000ull, 0x1000, 0x10, bars, n, &place));
    CHECK(place.inside);
    CHECK_EQ(place.configRegister, 0x24);

    // No size, an overflowing size, no BARs.
    CHECK(!placeConsole(0xc80000000ull, 0, 1440, bars, n, &place));
    CHECK(!placeConsole(0xc80000000ull, 10240, 0, bars, n, &place));
    CHECK(!placeConsole(0xc80000000ull, UINT64_MAX / 2, 3, bars, n, &place));
    CHECK(placeConsole(0xc80000000ull, 10240, 1440, nullptr, 0, &place));
    CHECK(!place.inside);
    CHECK(!placeConsole(0xc80000000ull, 10240, 1440, bars, n, nullptr));
}

// The kernel's console base has flags in its low two bits; the address without them is where the framebuffer starts.
TEST(identify_console_base_flags)
{
    CHECK_EQ(consoleBaseAddress(0xc80000001ull), 0xc80000000ull); // rungs 1A and 1B
    CHECK_EQ(consoleBaseFlags(0xc80000001ull), 1u);
    CHECK_EQ(consoleBaseAddress(0xc80000003ull), 0xc80000000ull);
    CHECK_EQ(consoleBaseFlags(0xc80000003ull), 3u);
    CHECK_EQ(consoleBaseAddress(0xc80000004ull), 0xc80000004ull); // bit 2 is part of the address
    CHECK_EQ(consoleBaseFlags(0xc80000004ull), 0u);
    CHECK_EQ(consoleBaseAddress(~0ull), ~3ull);

    const Bytes b = gpuBars();
    PciBar bars[kMaxPciBars] = {};
    const size_t n = parseAssignedAddresses(b.data(), b.size(), bars, kMaxPciBars);
    ConsolePlacement place;
    CHECK(placeConsole(consoleBaseAddress(0xc80000001ull), 10240, 1440, bars, n, &place));
    CHECK(place.inside);
    CHECK_EQ(place.configRegister, 0x10);
    CHECK_EQ(place.offset, 0ull); // not 1, as rung 1A/1B's binary reported
}

TEST(identify_vfct_statuses)
{
    IdentifyResult r;
    CHECK(identifyFromVfct(nullptr, 0, 0x1002, 0x744c, nullptr, &r) == IdentifyStatus::NoVfct);
    CHECK(r.status == IdentifyStatus::NoVfct);
    const uint8_t notVfct[] = {'S', 'S', 'D', 'T', 0, 0, 0, 0};
    CHECK(identifyFromVfct(notVfct, sizeof(notVfct), 0x1002, 0x744c, nullptr, &r) == IdentifyStatus::NoVfct);
    CHECK(identifyFromVfct(notVfct, 3, 0x1002, 0x744c, nullptr, &r) == IdentifyStatus::NoVfct);

    // A VFCT table whose only image is for another device.
    Bytes t(0x4c, 0);
    std::memcpy(&t[0], "VFCT", 4);
    t[0x34] = 0x4c;
    Bytes header(28, 0);
    header[12] = 0x02;
    header[13] = 0x10;
    header[14] = 0x4e; // 1002:164e, the iGPU
    header[15] = 0x16;
    const Bytes junk(0x400, 0x5a);
    header[24] = static_cast<uint8_t>(junk.size());
    header[25] = static_cast<uint8_t>(junk.size() >> 8);
    t.insert(t.end(), header.begin(), header.end());
    t.insert(t.end(), junk.begin(), junk.end());
    Bytes end(28, 0);
    t.insert(t.end(), end.begin(), end.end());
    const uint32_t total = static_cast<uint32_t>(t.size());
    t[4] = static_cast<uint8_t>(total);
    t[5] = static_cast<uint8_t>(total >> 8);
    CHECK(identifyFromVfct(t.data(), t.size(), 0x1002, 0x744c, nullptr, &r) == IdentifyStatus::NoImage);
    CHECK_EQ(r.imageLength, size_t(0));

    // The same table asked for the iGPU: an image is found, and the parser refuses junk without 55 AA.
    CHECK(identifyFromVfct(t.data(), t.size(), 0x1002, 0x164e, nullptr, &r) == IdentifyStatus::ParseFailed);
    CHECK_EQ(r.imageLength, junk.size());
    CHECK(r.vbiosError == VbiosError::BadSignature);
    CHECK(!r.idMatches);
    CHECK_EQ(r.info.pathCount, 0);

    CHECK(identifyFromVfct(t.data(), t.size(), 0x1002, 0x744c, nullptr, nullptr) == IdentifyStatus::NoVfct);
}

TEST(identify_names)
{
    CHECK(std::strcmp(identifyStatusName(IdentifyStatus::Ok), "ok") == 0);
    CHECK(std::strcmp(identifyStatusName(IdentifyStatus::NoImage), "no image for this device in VFCT") == 0);
    CHECK(std::strcmp(vbiosErrorName(VbiosError::BadTable), "table missing or out of bounds") == 0);
    CHECK(std::strcmp(connectorName(VbiosConnector::DisplayPort), "DP") == 0);
    CHECK(std::strcmp(connectorName(VbiosConnector::HdmiA), "HDMI") == 0);
    CHECK(std::strcmp(transmitterName(0), "A") == 0);
    CHECK(std::strcmp(transmitterName(4), "E") == 0);
    CHECK(std::strcmp(transmitterName(6), "G") == 0);
    CHECK(std::strcmp(transmitterName(7), "?") == 0);
    CHECK(std::strcmp(transmitterName(0xff), "?") == 0);
    CHECK(std::strcmp(identifyStatusName(static_cast<IdentifyStatus>(99)), "?") == 0);
    CHECK(std::strcmp(vbiosErrorName(static_cast<VbiosError>(99)), "?") == 0);
    CHECK(std::strcmp(connectorName(static_cast<VbiosConnector>(99)), "?") == 0);
}
