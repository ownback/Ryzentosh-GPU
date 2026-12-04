// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The synthetic image is invented: no bytes of a real video BIOS are in this repository. The ground-truth test reads
// the machine's own VFCT table through RYZENTOSH_VFCT and compares it with RB-0006.

#include "check.h"

#include "../../src/framebuffer/vbios/AtomBios.h"
#include "../../tools/edidtool/linux_capture.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace rgpu;

namespace {

using Bytes = std::vector<uint8_t>;

void put16(Bytes *b, size_t o, uint16_t v)
{
    (*b)[o] = static_cast<uint8_t>(v);
    (*b)[o + 1] = static_cast<uint8_t>(v >> 8);
}

void put32(Bytes *b, size_t o, uint32_t v)
{
    put16(b, o, static_cast<uint16_t>(v));
    put16(b, o + 2, static_cast<uint16_t>(v >> 16));
}

void fixChecksum(Bytes *b)
{
    (*b)[b->size() - 1] = 0;
    uint8_t sum = 0;
    for (const uint8_t v : *b)
        sum = static_cast<uint8_t>(sum + v);
    (*b)[b->size() - 1] = static_cast<uint8_t>(0u - sum);
}

constexpr size_t kRom = 0x100, kMaster = 0x140, kFirmware = 0x200, kDce = 0x240, kGpio = 0x280, kObjects = 0x300;

// Two display paths: DisplayPort on transmitter C (DDC line 2, HPD pin 3, 8100 MHz cap record) and HDMI on D, plus one
// path that isn't wired. Each revision has its own kind of connector capabilities record.
Bytes synthetic(uint8_t objectsRevision)
{
    Bytes b(0x1000, 0);
    b[0] = 0x55;
    b[1] = 0xaa;
    b[2] = static_cast<uint8_t>(b.size() / 512);
    b[0x2f] = 1;
    put16(&b, 0x18, 0xc0); // PCIR
    put16(&b, 0x48, kRom);
    put16(&b, 0x6e, 0x80);
    std::memcpy(&b[0x80], "113-SYNTH01.A01", 15);
    std::memcpy(&b[0xc0], "PCIR", 4);
    put16(&b, 0xc4, 0x1002);
    put16(&b, 0xc6, 0xabcd);
    put16(&b, kRom, 0x2c); // ATOM ROM header
    std::memcpy(&b[kRom + 4], "ATOM", 4);
    put16(&b, kRom + 0x20, kMaster);

    put16(&b, kMaster, 4 + 2 * 35); // master data table
    b[kMaster + 2] = 2;
    b[kMaster + 3] = 1;
    const auto index = [&](size_t i, size_t offset) { put16(&b, kMaster + 4 + 2 * i, static_cast<uint16_t>(offset)); };
    index(4, kFirmware);
    index(12, kGpio);
    index(22, kObjects);
    index(27, kDce);

    put16(&b, kFirmware, 64);
    b[kFirmware + 2] = 3;
    b[kFirmware + 3] = 4;
    put32(&b, kFirmware + 4, 0x01020304);
    put32(&b, kFirmware + 8, 50000);  // 500 MHz in units of 10 kHz
    put32(&b, kFirmware + 12, 10000); // 100 MHz

    put16(&b, kDce, 64);
    b[kDce + 2] = 4;
    b[kDce + 3] = 5;
    put32(&b, kDce + 4, 0x100);
    put32(&b, kDce + 8, 62500);  // 625 MHz
    put16(&b, kDce + 12, 10000); // 100 MHz
    put16(&b, kDce + 14, 5000);  // 50 MHz

    put16(&b, kGpio, 4 + 4 * 8);
    b[kGpio + 2] = 2;
    b[kGpio + 3] = 1;
    put32(&b, kGpio + 4, 0x1234);
    b[kGpio + 8] = 16;
    b[kGpio + 9] = 12;
    b[kGpio + 10] = 3;
    put32(&b, kGpio + 12, 0x5678);
    b[kGpio + 18] = 0x92;
    b[kGpio + 26] = 0x93;
    b[kGpio + 34] = 0x97;

    const size_t records = 0x40; // relative to the object table
    put16(&b, kObjects, 0x90);
    b[kObjects + 2] = 1;
    b[kObjects + 3] = objectsRevision;
    b[kObjects + 6] = 3;
    const auto path = [&](size_t i, uint16_t object, uint16_t recordsAt, uint16_t encoder, uint16_t encoderRecords, uint16_t tag) {
        const size_t p = kObjects + 8 + 16 * i;
        put16(&b, p, object);
        put16(&b, p + 2, recordsAt);
        put16(&b, p + 4, encoder);
        put16(&b, p + 8, encoderRecords);
        put16(&b, p + 12, tag);
    };
    path(0, 0x3113, static_cast<uint16_t>(records), 0x2120, objectsRevision == 4 ? 0x70 : 0, 0x0008);
    path(1, 0x320c, 0x58, 0x2220, 0, 0x0080);
    path(2, 0x3313, 0x58, 0x211e, 0, 0x0000); // no device tag: not wired
    const Bytes list = objectsRevision == 4
                           ? Bytes{1, 4, 0x92, 0, 2, 4, 3, 1, 23, 6, 0x10, 0, 0, 0, 4, 8, 0xa4, 0x1f, 0, 0, 0, 0, 0xff, 0}
                           : Bytes{1, 4, 0x92, 0, 2, 4, 3, 1, 3, 4, 0x10, 0, 4, 8, 0xa4, 0x1f, 0, 0, 0, 0, 0xff, 0};
    std::memcpy(&b[kObjects + records], list.data(), list.size());
    const Bytes encoderList = {20, 6, 0x08, 0x01, 0, 0, 0xff, 0};
    std::memcpy(&b[kObjects + 0x70], encoderList.data(), encoderList.size());
    const Bytes hdmiList = {1, 4, 0x93, 0, 2, 4, 5, 1, 0xff, 0};
    std::memcpy(&b[kObjects + 0x58], hdmiList.data(), hdmiList.size());
    fixChecksum(&b);
    return b;
}

VbiosError parse(const Bytes &b, VbiosInfo *out) { return parseVbios(b.data(), b.size(), out); }

Bytes vfct(const std::vector<Bytes> &images, const std::vector<uint16_t> &devices)
{
    Bytes t(0x4c, 0);
    std::memcpy(&t[0], "VFCT", 4);
    put32(&t, 0x34, 0x4c);
    for (size_t i = 0; i < images.size(); i++) {
        Bytes h(28, 0);
        put16(&h, 12, 0x1002);
        put16(&h, 14, devices[i]);
        put32(&h, 24, static_cast<uint32_t>(images[i].size()));
        t.insert(t.end(), h.begin(), h.end());
        t.insert(t.end(), images[i].begin(), images[i].end());
    }
    Bytes end(28, 0);
    t.insert(t.end(), end.begin(), end.end());
    put32(&t, 4, static_cast<uint32_t>(t.size()));
    return t;
}

} // namespace

TEST(vbios_reads_paths)
{
    for (const uint8_t revision : {uint8_t{4}, uint8_t{5}}) {
        VbiosInfo info;
        CHECK(parse(synthetic(revision), &info) == VbiosError::None);
        CHECK_EQ(std::strcmp(info.partNumber, "113-SYNTH01.A01"), 0);
        CHECK_EQ(info.pciVendor, 0x1002);
        CHECK_EQ(info.pciDevice, 0xabcd);
        CHECK_EQ(info.firmwareRevision, 0x01020304u);
        CHECK_EQ(info.bootupEngineKHz, 500000u);
        CHECK_EQ(info.bootupMemoryKHz, 100000u);
        CHECK_EQ(info.bootupDispclkKHz, 625000u);
        CHECK_EQ(info.dceRefclkKHz, 100000u);
        CHECK_EQ(info.i2cRefclkKHz, 50000u);
        CHECK_EQ(info.displayTableRevision, revision);
        CHECK_EQ(info.pathCount, 2); // the unwired path is skipped
        const VbiosPath &dp = info.paths[0];
        CHECK(dp.connector == VbiosConnector::DisplayPort);
        CHECK_EQ(dp.connectorInstance, 1);
        CHECK_EQ(dp.transmitter, 2); // UNIPHY1, first of the pair: C
        CHECK(dp.hasDdc && dp.hasHpd);
        CHECK_EQ(dp.ddcLine, 2);
        CHECK_EQ(dp.hpdPinId, 3);
        CHECK_EQ(dp.hpdPinState, 1);
        CHECK_EQ(dp.connectorCaps, 0x10);
        CHECK_EQ(dp.maxSpeedMHz, 8100u);
        CHECK_EQ(dp.encoderCaps, revision == 4 ? 0x108u : 0u);
        CHECK_EQ(dp.deviceTag, 8);
        CHECK(info.paths[1].connector == VbiosConnector::HdmiA);
        CHECK_EQ(info.paths[1].transmitter, 3);
        CHECK_EQ(info.paths[1].ddcLine, 3);
        CHECK_EQ(info.paths[1].hpdPinId, 5);
        const VbiosGpio *gpio = findVbiosGpio(info, 3);
        CHECK(gpio != nullptr && gpio->registerIndex == 0x1234 && gpio->shift == 16 && gpio->maskShift == 12);
        CHECK(findVbiosGpio(info, 0x92) != nullptr);
        CHECK(findVbiosGpio(info, 77) == nullptr);
    }
}

TEST(vbios_rejects_bad_images)
{
    VbiosInfo info;
    Bytes b = synthetic(5);
    CHECK(parseVbios(nullptr, 1000, &info) == VbiosError::TooShort);
    CHECK(parseVbios(b.data(), 0x40, &info) == VbiosError::TooShort);
    CHECK(parseVbios(b.data(), b.size() - 1, &info) == VbiosError::TooShort); // the size byte says more
    Bytes bad = b;
    bad[0] = 0;
    CHECK(parse(bad, &info) == VbiosError::BadSignature);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(info.checksumOk);
    bad = b;
    bad[0x300]++; // a patched image is parsed, and the caller learns that the sum is wrong
    CHECK(parse(bad, &info) == VbiosError::None);
    CHECK(!info.checksumOk);
    bad = b;
    bad[kRom + 4] = 'X';
    fixChecksum(&bad);
    CHECK(parse(bad, &info) == VbiosError::NoAtomHeader);
    bad = b;
    put16(&bad, kMaster + 4 + 2 * 22, 0); // no display object table
    fixChecksum(&bad);
    CHECK(parse(bad, &info) == VbiosError::BadTable);
    bad = b;
    put16(&bad, kMaster + 4 + 2 * 22, 0xffff); // beyond the image
    fixChecksum(&bad);
    CHECK(parse(bad, &info) == VbiosError::BadTable);
    bad = b;
    put16(&bad, kObjects, 0xf000); // longer than the image
    fixChecksum(&bad);
    CHECK(parse(bad, &info) == VbiosError::BadTable);
    bad = b;
    bad[kObjects + 3] = 9;
    fixChecksum(&bad);
    CHECK(parse(bad, &info) == VbiosError::Unsupported);
    // After an error nothing of the image is left in the result, not even the parts read before it.
    CHECK_EQ(info.partNumber[0], 0);
    CHECK_EQ(info.gpioCount, 0);
    CHECK_EQ(info.pciVendor, 0);
    CHECK_EQ(info.dceRefclkKHz, 0u);

    // Optional tables may be missing.
    bad = b;
    put16(&bad, kMaster + 4 + 2 * 4, 0);
    put16(&bad, kMaster + 4 + 2 * 27, 0);
    put16(&bad, kMaster + 4 + 2 * 12, 0);
    fixChecksum(&bad);
    CHECK(parse(bad, &info) == VbiosError::None);
    CHECK_EQ(info.gpioCount, 0);
    CHECK_EQ(info.dceRefclkKHz, 0u);
    CHECK_EQ(info.pathCount, 2);
}

TEST(vbios_records_stay_inside_their_table)
{
    // What each damaged record list leaves of the DisplayPort path: nothing that came after the damage.
    const auto dp = [](const Bytes &list) {
        Bytes b = synthetic(5);
        std::memcpy(&b[kObjects + 0x40], list.data(), list.size());
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        CHECK_EQ(info.pathCount, 2);
        return info.paths[0];
    };
    CHECK(!dp(Bytes{1, 200, 0x92, 0}).hasDdc);             // longer than the table
    CHECK(!dp(Bytes{1, 0, 0x92, 0}).hasDdc);               // no size: the list ends
    CHECK(!dp(Bytes{1, 1, 0x92, 0}).hasDdc);               // shorter than its own header
    CHECK(dp(Bytes{1, 4, 0x92, 0, 2, 0, 3, 1}).hasDdc);    // a good record before the damage counts
    CHECK(!dp(Bytes{1, 4, 0x92, 0, 2, 0, 3, 1}).hasHpd);   // and the one after it doesn't
    CHECK(!dp(Bytes{1, 2, 0xff, 0}).hasDdc);               // a record without a body
    const VbiosPath endless = dp(Bytes(0x60, 1));          // type 1, size 1, over and over
    CHECK(!endless.hasDdc);

    // A list that starts beyond the table, or exactly at its end, has no records.
    for (const uint16_t offset : {uint16_t{0x90}, uint16_t{0x8f}, uint16_t{0xffff}}) {
        Bytes b = synthetic(5);
        put16(&b, kObjects + 8 + 2, offset);
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        CHECK(!info.paths[0].hasDdc && !info.paths[0].hasHpd);
    }
    // An image whose path count exceeds what the table holds: two real paths and what the table ends with.
    Bytes b = synthetic(5);
    b[kObjects + 6] = 0xff;
    fixChecksum(&b);
    VbiosInfo info;
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(info.pathCount <= kMaxVbiosPaths);
    CHECK(info.pathCount >= 2 && info.paths[0].connector == VbiosConnector::DisplayPort);
}

// The records of a display path are read from its own list, the encoder capabilities from the encoder's list.
TEST(vbios_lists_and_first_records)
{
    VbiosInfo info;
    Bytes b = synthetic(4);
    // An encoder list that also carries I2C, hot-plug, connector caps and speed: none of them counts, whether or not the
    // display list has its own.
    const Bytes encoderList = {1, 4, 0x97, 0, 2, 4, 9, 0, 23, 6, 0x77, 0, 0, 0, 4, 8, 1, 0, 0, 0, 0, 0, 20, 6, 0x08, 0x01,
                               0, 0, 20, 6, 0x01, 0, 0, 0, 0xff, 0};
    put16(&b, kObjects, 0xa0);
    std::memcpy(&b[kObjects + 0x70], encoderList.data(), encoderList.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].ddcLine, 2);
    CHECK_EQ(info.paths[0].hpdPinId, 3);
    CHECK_EQ(info.paths[0].connectorCaps, 0x10);
    CHECK_EQ(info.paths[0].maxSpeedMHz, 8100u);
    CHECK_EQ(info.paths[0].encoderCaps, 0x108u); // the first caps record
    put16(&b, kObjects + 8 + 2, 0); // no display list
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(!info.paths[0].hasDdc && !info.paths[0].hasHpd);
    CHECK_EQ(info.paths[0].ddcRawId, 0);
    CHECK_EQ(info.paths[0].connectorCaps, 0u);
    CHECK_EQ(info.paths[0].maxSpeedMHz, 0u);
    CHECK_EQ(info.paths[0].encoderCaps, 0x108u);
    // Encoder capabilities in the display list, and repeated records: the first of each type counts.
    b = synthetic(4);
    const Bytes repeated = {1, 4, 0x92, 0, 1, 4, 0x97, 0, 2, 4, 3, 1, 2, 4, 6, 0, 3, 4, 0x10, 0, 3, 4, 0x20, 0, 4, 8, 0xa4,
                            0x1f, 0, 0, 0, 0, 4, 8, 1, 0, 0, 0, 0, 0, 20, 6, 0x55, 0, 0, 0, 0xff, 0};
    std::memcpy(&b[kObjects + 0x40], repeated.data(), repeated.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].ddcLine, 2);
    CHECK_EQ(info.paths[0].hpdPinId, 3);
    CHECK_EQ(info.paths[0].connectorCaps, 0u); // a type 3 record belongs to revision 5
    CHECK_EQ(info.paths[0].maxSpeedMHz, 8100u);
    CHECK_EQ(info.paths[0].encoderCaps, 0x108u); // not the one in the display list
    b = synthetic(5);
    std::memcpy(&b[kObjects + 0x40], repeated.data(), repeated.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].connectorCaps, 0x10);
    CHECK_EQ(info.paths[0].encoderCaps, 0u);

    // Revision 5 has no encoder list, so bytes at its place in the path aren't one.
    b = synthetic(5);
    put16(&b, kObjects + 8 + 8, 0x70);
    const Bytes caps = {20, 6, 0x08, 0x01, 0, 0, 0xff, 0};
    std::memcpy(&b[kObjects + 0x70], caps.data(), caps.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].encoderCaps, 0u);

    // Without bit 7 the id isn't an I2C pin pair.
    b = synthetic(5);
    b[kObjects + 0x40 + 2] = 0x12;
    b[kGpio + 10] = 0x12;
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(!info.paths[0].hasDdc);
    CHECK_EQ(info.paths[0].ddcRawId, 0x12);
}

// A DDC record counts when the GPIO table has its id, all eight bits of it (Apple's DC compares the byte, Linux's the
// three fields it consists of).
TEST(vbios_ddc_needs_a_gpio_entry)
{
    VbiosInfo info;
    const auto with = [&info](const Bytes &list) {
        Bytes b = synthetic(5);
        std::memcpy(&b[kObjects + 0x40], list.data(), list.size());
        fixChecksum(&b);
        CHECK(parse(b, &info) == VbiosError::None);
        return info.paths[0];
    };
    CHECK_EQ(with({1, 4, 0x9a, 0, 1, 4, 0x97, 0, 0xff, 0}).ddcLine, 7); // the next record that has one
    for (const uint8_t id : {uint8_t{0x9a}, uint8_t{0x12}, uint8_t{0x82}, uint8_t{0xd2}, uint8_t{0x90}}) {
        const VbiosPath p = with({1, 4, id, 0, 0xff, 0});
        CHECK(!p.hasDdc);
        CHECK_EQ(p.ddcRawId, 0);
        CHECK_EQ(p.ddcLine, 0);
    }
    // Every one of the eight bits counts; a line above 7 keeps its fourth bit.
    Bytes b = synthetic(5);
    b[kGpio + 34] = 0xad;
    fixChecksum(&b);
    const auto withId = [&info, &b](uint8_t id) {
        Bytes c = b;
        c[kObjects + 0x40 + 2] = id;
        fixChecksum(&c);
        CHECK(parse(c, &info) == VbiosError::None);
        return info.paths[0];
    };
    CHECK(withId(0xad).hasDdc);
    CHECK_EQ(withId(0xad).ddcLine, 13);
    for (unsigned bit = 0; bit < 8; bit++) {
        const VbiosPath p = withId(static_cast<uint8_t>(0xad ^ 1u << bit));
        CHECK(!p.hasDdc);
        CHECK_EQ(p.ddcRawId, 0);
    }

    b = synthetic(5);
    put16(&b, kMaster + 4 + 2 * 12, 0); // no GPIO table at all
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pathCount, 2);
    CHECK(!info.paths[0].hasDdc && info.paths[0].hasHpd);
}

// The DDC id is looked up in the whole GPIO table, as Linux and Apple's DC do, not only in the entries this parser
// copies. The table counts when its content revision is 1; its format revision doesn't matter.
TEST(vbios_ddc_searches_the_whole_gpio_table)
{
    VbiosInfo info;
    // A table of n entries at 0x800 whose last entry has the DDC id 0x92 and the others ids that no record uses.
    const auto table = [&info](size_t n, uint8_t format, uint8_t content, size_t size) {
        Bytes b = synthetic(5);
        b.resize(0x3000); // room for 300 entries
        b[2] = static_cast<uint8_t>(b.size() / 512);
        put16(&b, kMaster + 4 + 2 * 12, 0x800);
        put16(&b, 0x800, static_cast<uint16_t>(size));
        b[0x802] = format;
        b[0x803] = content;
        for (size_t i = 0; i < n; i++)
            b[0x804 + 8 * i + 6] = static_cast<uint8_t>(i + 1 == n ? 0x92 : 0x40 + i % 0x40);
        fixChecksum(&b);
        CHECK(parse(b, &info) == VbiosError::None);
        return info.paths[0];
    };
    for (const size_t n : {size_t{1}, size_t{33}, size_t{65}, size_t{70}, size_t{300}}) {
        const VbiosPath p = table(n, 2, 1, 4 + 8 * n);
        CHECK(p.hasDdc);
        CHECK_EQ(p.ddcLine, 2);
        CHECK_EQ(info.gpioTableEntries, n);
        CHECK_EQ(info.gpioCount, n < 64 ? n : 64);
        CHECK((findVbiosGpio(info, 0x92) != nullptr) == (n <= 64));
    }
    CHECK(table(70, 2, 1, 4 + 8 * 70 - 1).hasDdc == false); // the last entry lacks a byte
    CHECK_EQ(info.gpioTableEntries, 69);
    for (const uint8_t format : {uint8_t{1}, uint8_t{3}, uint8_t{0}}) {
        CHECK(table(3, format, 1, 4 + 8 * 3).hasDdc);
        CHECK_EQ(info.gpioCount, 3);
    }
    // The content byte counts whole here, unlike other tables' revisions: Linux and Apple's DC compare it with 1.
    for (const uint8_t content : {uint8_t{0}, uint8_t{2}, uint8_t{0x21}, uint8_t{0x41}, uint8_t{0x81}, uint8_t{0xc1}}) {
        CHECK(!table(3, 2, content, 4 + 8 * 3).hasDdc);
        CHECK_EQ(info.gpioTableEntries, 0);
        CHECK_EQ(info.gpioCount, 0);
    }
}

// Connector capabilities: record type 23 with 32 bits in revision 4, type 3 with 16 bits in revision 5.
TEST(vbios_connector_caps_by_revision)
{
    const auto caps = [](uint8_t revision, const Bytes &list) {
        Bytes b = synthetic(revision);
        std::memcpy(&b[kObjects + 0x40], list.data(), list.size());
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        return info.paths[0].connectorCaps;
    };
    const Bytes both = {3, 4, 0x11, 0x22, 3, 4, 0x33, 0, 23, 6, 0x44, 0x55, 0x66, 0x77, 23, 6, 1, 0, 0, 0, 0xff, 0};
    CHECK_EQ(caps(4, both), 0x77665544u);
    CHECK_EQ(caps(5, both), 0x2211u);
    CHECK_EQ(caps(4, {3, 4, 0x11, 0x22, 0xff, 0}), 0u);
    CHECK_EQ(caps(5, {23, 6, 0x44, 0x55, 0x66, 0x77, 0xff, 0}), 0u);
    CHECK_EQ(caps(4, {23, 5, 0x44, 0x55, 0x66, 0xff, 0}), 0u);
    CHECK_EQ(caps(4, {23, 7, 0x44, 0x55, 0x66, 0x77, 0, 0xff, 0}), 0x77665544u);
    CHECK_EQ(caps(5, {3, 3, 0x11, 0xff, 0}), 0u);
}

// A path needs a connector object, an encoder and a device tag.
TEST(vbios_paths_need_encoder_and_tag)
{
    const auto count = [](uint16_t encoder, uint16_t tag) {
        Bytes b = synthetic(5);
        put16(&b, kObjects + 8 + 4, encoder);
        put16(&b, kObjects + 8 + 12, tag);
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        return static_cast<int>(info.pathCount);
    };
    CHECK_EQ(count(0x2120, 8), 2);
    CHECK_EQ(count(0, 8), 1);
    CHECK_EQ(count(0x2120, 0), 1);
    CHECK_EQ(count(0x0120, 8), 2); // an encoder this parser doesn't know is still one
    CHECK_EQ(count(0x2100, 8), 2); // both are 16 bits wide
    CHECK_EQ(count(0x0020, 8), 2);
    CHECK_EQ(count(0x2120, 0x0100), 2);
}

// Table revisions have six bits.
TEST(vbios_revision_bits)
{
    VbiosInfo info;
    for (const uint8_t high : {uint8_t{0x40}, uint8_t{0x80}, uint8_t{0xc0}}) {
        Bytes b = synthetic(5);
        for (const size_t table : {kFirmware, kDce, kGpio, kObjects}) {
            b[table + 2] = static_cast<uint8_t>(b[table + 2] | high);
            if (table != kGpio) // its content byte counts whole (vbios_ddc_searches_the_whole_gpio_table)
                b[table + 3] = static_cast<uint8_t>(b[table + 3] | high);
        }
        fixChecksum(&b);
        CHECK(parse(b, &info) == VbiosError::None);
        CHECK_EQ(info.displayTableRevision, 5);
        CHECK_EQ(info.pathCount, 2);
        CHECK_EQ(info.gpioCount, 4);
        CHECK_EQ(info.bootupEngineKHz, 500000u);
        CHECK_EQ(info.dceRefclkKHz, 100000u);
    }
    for (const size_t at : {size_t{2}, size_t{3}}) // bits 4 and 5 count, in both bytes
        for (const uint8_t bit : {uint8_t{0x10}, uint8_t{0x20}}) {
            Bytes b = synthetic(5);
            b[kObjects + at] = static_cast<uint8_t>(b[kObjects + at] | bit);
            fixChecksum(&b);
            CHECK(parse(b, &info) == VbiosError::Unsupported);
        }
}

// Object ids: only the named bits count (ObjectID.h), and UNIPHY3 has one transmitter.
TEST(vbios_object_ids)
{
    const auto with = [](uint16_t object, uint16_t encoder) {
        Bytes b = synthetic(5);
        put16(&b, kObjects + 8, object);
        put16(&b, kObjects + 8 + 4, encoder);
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        return info;
    };
    CHECK_EQ(with(0xb113, 0x2120).pathCount, 2);                       // reserved bit 15 of the type
    CHECK_EQ(with(0xb113, 0x2120).paths[0].connectorInstance, 1);
    CHECK_EQ(with(0x3913, 0x2120).paths[0].connectorInstance, 1);      // reserved bit 11 of the instance
    CHECK_EQ(with(0x3113, 0x2920).paths[0].transmitter, 2);            // UNIPHY1, first instance: C
    CHECK_EQ(with(0x3113, 0x2125).paths[0].transmitter, 6);            // UNIPHY3: G
    CHECK_EQ(with(0x3113, 0x2225).paths[0].transmitter, 0xff);         // there is no second
    CHECK_EQ(with(0x3113, 0x2221).paths[0].transmitter, 5);            // UNIPHY2: F
    CHECK_EQ(with(0x3113, 0x2020).paths[0].transmitter, 0xff);         // instance 0
    CHECK_EQ(with(0x2113, 0x2120).pathCount, 1);                       // an encoder isn't a connector
}

// Every connector and encoder id this parser knows (ObjectID.h), and the neighbours it doesn't.
TEST(vbios_every_object_id)
{
    const auto with = [](uint16_t object, uint16_t encoder) {
        Bytes b = synthetic(5);
        put16(&b, kObjects + 8, object);
        put16(&b, kObjects + 8 + 4, encoder);
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        return info.paths[0];
    };
    const struct { uint8_t id; VbiosConnector connector; } connectors[] = {
        {0x00, VbiosConnector::Unknown}, {0x01, VbiosConnector::Dvi}, {0x02, VbiosConnector::Dvi}, {0x03, VbiosConnector::Dvi},
        {0x04, VbiosConnector::Dvi}, {0x05, VbiosConnector::Unknown}, {0x0b, VbiosConnector::Unknown},
        {0x0c, VbiosConnector::HdmiA}, {0x0d, VbiosConnector::Unknown}, {0x0e, VbiosConnector::Unknown},
        {0x12, VbiosConnector::Unknown}, {0x13, VbiosConnector::DisplayPort}, {0x14, VbiosConnector::Edp},
        {0x15, VbiosConnector::Unknown}, {0x16, VbiosConnector::Unknown}, {0x17, VbiosConnector::UsbC},
        {0x18, VbiosConnector::Unknown}};
    for (const auto &c : connectors)
        CHECK(with(static_cast<uint16_t>(0x3100 | c.id), 0x2120).connector == c.connector);
    const struct { uint16_t encoder; uint8_t transmitter; } encoders[] = {
        {0x211e, 0}, {0x221e, 1}, {0x2120, 2}, {0x2220, 3}, {0x2121, 4}, {0x2221, 5}, {0x2125, 6}, {0x2225, 0xff},
        {0x211d, 0xff}, {0x211f, 0xff}, {0x2122, 0xff}, {0x2124, 0xff}, {0x2126, 0xff}, {0x2320, 0xff}, {0x2020, 0xff},
        {0x3120, 0xff}, {0x1120, 0xff}};
    for (const auto &e : encoders)
        CHECK_EQ(with(0x3113, e.encoder).transmitter, e.transmitter);
}

// The path list: its last entry counts, what follows it doesn't, and a table too short for its count holds what fits.
TEST(vbios_path_list_bounds)
{
    const auto put = [](Bytes *b, size_t i, uint16_t object) {
        const size_t p = kObjects + 8 + 16 * i;
        put16(b, p, object);
        put16(b, p + 2, 0);
        put16(b, p + 4, 0x2120);
        put16(b, p + 12, 1);
    };
    VbiosInfo info;
    Bytes b = synthetic(5);
    for (size_t i = 0; i < 4; i++)
        put(&b, i, static_cast<uint16_t>(0x3113 + 0x100 * i)); // instances 1 to 4
    b[kObjects + 6] = 3;
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pathCount, 3);
    for (uint8_t i = 0; i < 3; i++)
        CHECK_EQ(info.paths[i].connectorInstance, i + 1);

    b[kObjects + 6] = 9;
    put16(&b, kObjects, 8 + 16 * 2 + 15); // two whole entries
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pathCount, 2);
    put16(&b, kObjects, 8 + 16 * 3);
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pathCount, 3);
    put16(&b, kObjects, 8); // no entry at all, but a whole header
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pathCount, 0);
    put16(&b, kObjects, 7);
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::BadTable);
    // A table that is only a header is a table: of an unknown revision, or too short.
    put16(&b, kObjects, 4);
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::BadTable);
    b[kObjects + 3] = 9;
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::Unsupported);
    put16(&b, kObjects, 3);
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::BadTable);

    // Offset 0 means no records. The table's own header would otherwise read as a DDC record: type 1, size 4.
    b = synthetic(5);
    put(&b, 0, 0x3113);
    put16(&b, kObjects, 0x0401);
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].ddcRawId, 0);
}

TEST(vbios_record_lengths)
{
    const auto dp = [](const Bytes &list) {
        Bytes b = synthetic(5);
        std::memcpy(&b[kObjects + 0x40], list.data(), list.size());
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        return info.paths[0];
    };
    CHECK(dp({1, 4, 0x92, 0, 0xff, 0}).hasDdc);                       // the shortest record of each type, and one byte less
    CHECK(!dp({1, 3, 0x92, 0xff, 0}).hasDdc);
    CHECK(dp({2, 4, 3, 1, 0xff, 0}).hasHpd);
    CHECK(!dp({2, 3, 3, 0xff, 0, 0}).hasHpd);
    CHECK_EQ(dp({3, 4, 0x10, 0, 0xff, 0}).connectorCaps, 0x10);
    CHECK_EQ(dp({3, 3, 0x10, 0xff, 0}).connectorCaps, 0);
    CHECK_EQ(dp({4, 8, 0xa4, 0x1f, 0, 0, 0, 0, 0xff, 0}).maxSpeedMHz, 8100u);
    CHECK_EQ(dp({4, 7, 0xa4, 0x1f, 0, 0, 0, 0xff, 0}).maxSpeedMHz, 0u);
    const auto encoder = [](const Bytes &list) {
        Bytes b = synthetic(4);
        std::memcpy(&b[kObjects + 0x70], list.data(), list.size());
        fixChecksum(&b);
        VbiosInfo info;
        CHECK(parse(b, &info) == VbiosError::None);
        return info.paths[0].encoderCaps;
    };
    CHECK_EQ(encoder({20, 6, 0x08, 0x01, 0, 0, 0xff, 0}), 0x108u);
    CHECK_EQ(encoder({20, 5, 0x08, 0x01, 0, 0xff, 0}), 0u);
    CHECK_EQ(encoder({20, 8, 0x08, 0x01, 0x02, 0x03, 9, 9, 0xff, 0}), 0x03020108u);
    CHECK(dp({9, 2, 1, 4, 0x92, 0, 0xff, 0}).hasDdc);                 // a record without a body is passed over
    CHECK(!dp({0xff, 4, 0, 0, 1, 4, 0x92, 0, 0xff, 0}).hasDdc);       // the end mark ends the list whatever its size
    CHECK(!dp({1, 4, 0x01, 0, 0xff, 0}).hasDdc);                      // bit 0 isn't the I2C mark
    // A record that ends exactly with the table is whole.
    Bytes b = synthetic(5);
    put16(&b, kObjects + 8 + 2, 0x8c);
    const Bytes last = {1, 4, 0x92, 0};
    std::memcpy(&b[kObjects + 0x8c], last.data(), last.size()); // the table is 0x90 long
    fixChecksum(&b);
    VbiosInfo info;
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(info.paths[0].hasDdc);
    put16(&b, kObjects, 0x8f);
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(!info.paths[0].hasDdc);
}

// The optional tables: exact sizes, revisions, and a table that ends with the image.
TEST(vbios_optional_tables)
{
    VbiosInfo info;
    const auto changed = [&info](auto change) {
        Bytes b = synthetic(5);
        change(b);
        CHECK(parse(b, &info) == VbiosError::None); // the sum is wrong, which only the caller cares about
        return info;
    };
    CHECK_EQ(changed([](Bytes &b) { put16(&b, kFirmware, 16); }).bootupMemoryKHz, 100000u);
    CHECK_EQ(changed([](Bytes &b) { put16(&b, kFirmware, 15); }).bootupEngineKHz, 0u);
    for (const uint8_t revision : {uint8_t{2}, uint8_t{4}})
        CHECK_EQ(changed([&](Bytes &b) { b[kFirmware + 2] = revision; }).firmwareRevision, 0u);
    CHECK_EQ(changed([](Bytes &b) { put16(&b, kDce, 16); }).i2cRefclkKHz, 50000u);
    CHECK_EQ(changed([](Bytes &b) { put16(&b, kDce, 15); }).dceRefclkKHz, 0u);
    for (const uint8_t revision : {uint8_t{3}, uint8_t{5}})
        CHECK_EQ(changed([&](Bytes &b) { b[kDce + 2] = revision; }).bootupDispclkKHz, 0u);
    CHECK_EQ(changed([](Bytes &b) { b[kGpio + 2] = 1; }).gpioCount, 4); // the format revision isn't looked at
    CHECK_EQ(changed([](Bytes &b) { b[kGpio + 3] = 2; }).gpioCount, 0);

    const size_t end = synthetic(5).size();
    CHECK_EQ(changed([&](Bytes &b) {
        std::memcpy(&b[end - 16], &b[kFirmware], 16);
        put16(&b, end - 16, 16);
        put16(&b, kMaster + 4 + 2 * 4, static_cast<uint16_t>(end - 16));
    }).bootupMemoryKHz, 100000u);
    CHECK_EQ(changed([&](Bytes &b) {
        std::memcpy(&b[end - 16], &b[kDce], 16);
        put16(&b, end - 16, 16);
        put16(&b, kMaster + 4 + 2 * 27, static_cast<uint16_t>(end - 16));
    }).i2cRefclkKHz, 50000u);

    // The master list reaches exactly to the display engine's entry, or one byte less.
    CHECK_EQ(changed([](Bytes &b) { put16(&b, kMaster, 4 + 2 * 28); }).dceRefclkKHz, 100000u);
    CHECK_EQ(changed([](Bytes &b) { put16(&b, kMaster, 4 + 2 * 28 - 1); }).dceRefclkKHz, 0u);

    // Four GPIO entries; what lies behind the table isn't a fifth one.
    const VbiosInfo gpio = changed([](Bytes &b) { b[kGpio + 4 + 32 + 6] = 77; });
    CHECK_EQ(gpio.gpioCount, 4);
    CHECK(findVbiosGpio(gpio, 77) == nullptr);
    CHECK(findVbiosGpio(gpio, 0) == nullptr); // the unused entries aren't searched
    CHECK_EQ(gpio.gpioTableEntries, 4);
    const VbiosInfo full = changed([](Bytes &b) {
        put16(&b, kGpio, 4 + 8 * 80);
        put16(&b, kMaster + 4 + 2 * 12, 0x800);
        std::memcpy(&b[0x800], &b[kGpio], 4);
        for (uint8_t i = 0; i < 80; i++)
            b[0x804 + 8u * i + 6] = static_cast<uint8_t>(i + 1);
    });
    CHECK_EQ(full.gpioCount, 64);
    CHECK_EQ(full.gpioTableEntries, 80);
    CHECK(findVbiosGpio(full, 64) != nullptr && findVbiosGpio(full, 65) == nullptr);
}

TEST(vbios_header_fields)
{
    VbiosInfo info;
    const auto name = [&info](const char *text, size_t length) {
        Bytes b = synthetic(5);
        std::memset(&b[0x80], 0, 0x40);
        std::memcpy(&b[0x80], text, length);
        CHECK(parse(b, &info) == VbiosError::None);
        return std::string(info.partNumber);
    };
    CHECK(name("A!~Z", 4) == "A!~Z"); // the first and last printing characters
    CHECK(name("AB CD", 5) == "AB");
    CHECK(name("AB\x7f" "CD", 5) == "AB");
    CHECK(name("AB\x80" "CD", 5) == "AB");
    Bytes b = synthetic(5);
    b[0x2f] = 0; // no string by the header's own count
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.partNumber[0], 0);
    b = synthetic(5);
    put16(&b, 0x6e, 0); // no pointer: the image's first bytes aren't a name
    b[0] = 0x55;
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.partNumber[0], 0);
    b = synthetic(5);
    put16(&b, 0x6e, static_cast<uint16_t>(b.size() - 1)); // the last byte of the image
    b[b.size() - 1] = 'Q';
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(std::strcmp(info.partNumber, "Q"), 0);

    b = synthetic(5);
    b[0xc0] = 'X'; // not a PCI data structure
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pciVendor, 0);
    b = synthetic(5);
    put16(&b, 0x18, static_cast<uint16_t>(b.size() - 8)); // ends with the image
    std::memcpy(&b[b.size() - 8], "PCIR\x02\x10\xcd\xab", 8);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(info.pciVendor == 0x1002 && info.pciDevice == 0xabcd);
    put16(&b, 0x18, static_cast<uint16_t>(b.size() - 7));
    std::memcpy(&b[b.size() - 7], "PCIR\x02\x10\xcd", 7);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.pciVendor, 0);

    b = synthetic(5);
    b[2] = 0; // no size
    CHECK(parse(b, &info) == VbiosError::TooShort);
    b = synthetic(5);
    put16(&b, 0x48, 0);
    std::memcpy(&b[4], "ATOM", 4); // no header pointer, even if the bytes would fit
    CHECK(parse(b, &info) == VbiosError::NoAtomHeader);
    b = synthetic(5);
    const size_t at = b.size() - 0x24; // the header ends with the image
    std::memcpy(&b[at], &b[kRom], 0x24);
    put16(&b, 0x48, static_cast<uint16_t>(at));
    CHECK(parse(b, &info) == VbiosError::None);
    put16(&b, 0x48, static_cast<uint16_t>(at + 1));
    std::memcpy(&b[at + 5], "ATOM", 4);
    CHECK(parse(b, &info) == VbiosError::NoAtomHeader);
}

// Offset 0 means "no table". In an image this large the signature 55 AA would read as a table of 0xaa55 bytes.
TEST(vbios_offset_zero_is_no_table)
{
    Bytes b = synthetic(5);
    b.resize(0x10000, 0);
    b[2] = static_cast<uint8_t>(b.size() / 512);
    VbiosInfo info;
    CHECK(parse(b, &info) == VbiosError::None);
    Bytes bad = b;
    put16(&bad, kMaster + 4 + 2 * 22, 0);
    CHECK(parse(bad, &info) == VbiosError::BadTable); // and not a table of an unknown revision
    bad = b;
    put16(&bad, kRom + 0x20, 0);
    CHECK(parse(bad, &info) == VbiosError::BadTable);
}

TEST(vfct_header)
{
    const Bytes a = synthetic(5), t = vfct({a}, {0x1111});
    const uint8_t *image = nullptr;
    size_t length = 0;
    CHECK(findVfctImage(t.data(), t.size(), 0x1002, 0x1111, &image, &length));
    for (size_t i = 0; i < 4; i++) { // each letter of the signature
        Bytes bad = t;
        bad[i] ^= 0x20;
        CHECK(!findVfctImage(bad.data(), bad.size(), 0x1002, 0x1111, &image, &length));
    }
    for (const size_t size : {size_t{0}, size_t{1}, size_t{4}, size_t{0x4b}}) {
        const Bytes cut(t.begin(), t.begin() + static_cast<long>(size)); // ASan sees a read past the end
        CHECK(!findVfctImage(cut.data(), cut.size(), 0x1002, 0x1111, &image, &length));
    }
    // An empty entry for the same device is passed over for the real one behind it.
    Bytes empty(0x4c + 28, 0);
    std::memcpy(empty.data(), t.data(), 0x4c);
    put16(&empty, 0x4c + 12, 0x1002);
    put16(&empty, 0x4c + 14, 0x1111);
    empty.insert(empty.end(), t.begin() + 0x4c, t.end());
    put32(&empty, 4, static_cast<uint32_t>(empty.size()));
    CHECK(findVfctImage(empty.data(), empty.size(), 0x1002, 0x1111, &image, &length));
    CHECK_EQ(length, a.size());
    // The table's own length is the limit, also when more bytes follow.
    Bytes shorter = t;
    put32(&shorter, 4, static_cast<uint32_t>(0x4c + 28 + a.size() - 1));
    CHECK(!findVfctImage(shorter.data(), shorter.size(), 0x1002, 0x1111, &image, &length));
    put32(&shorter, 4, static_cast<uint32_t>(0x4c + 28 + a.size()));
    CHECK(findVfctImage(shorter.data(), shorter.size(), 0x1002, 0x1111, &image, &length));
}

// The two fixed-size arrays are full exactly at their limits.
TEST(vbios_output_limits)
{
    Bytes b = synthetic(5);
    put16(&b, kObjects, 0x200);
    b[kObjects + 6] = 12;
    for (size_t i = 0; i < 12; i++) {
        const size_t p = kObjects + 8 + 16 * i;
        put16(&b, p, static_cast<uint16_t>(0x3113 | i % 7 << 8));
        put16(&b, p + 2, 0);
        put16(&b, p + 4, 0x2120);
        put16(&b, p + 12, 1);
    }
    const std::string longName(40, 'A');
    std::memcpy(&b[0x80], longName.data(), longName.size());
    fixChecksum(&b);
    const auto info = std::make_unique<VbiosInfo>();
    CHECK(parse(b, info.get()) == VbiosError::None);
    CHECK_EQ(info->pathCount, kMaxVbiosPaths);
    CHECK_EQ(std::strlen(info->partNumber), sizeof(info->partNumber) - 1);
    CHECK_EQ(info->partNumber[sizeof(info->partNumber) - 1], 0);
}

TEST(vfct_lookup)
{
    const Bytes a = synthetic(5), c = synthetic(4);
    const Bytes t = vfct({a, c}, {0x1111, 0x2222});
    const uint8_t *image = nullptr;
    size_t length = 0;
    CHECK(findVfctImage(t.data(), t.size(), 0x1002, 0x2222, &image, &length));
    CHECK_EQ(length, c.size());
    VbiosInfo info;
    CHECK(parseVbios(image, length, &info) == VbiosError::None);
    CHECK_EQ(info.displayTableRevision, 4);
    CHECK(!findVfctImage(t.data(), t.size(), 0x1002, 0x3333, &image, &length));
    CHECK(!findVfctImage(t.data(), t.size(), 0x10de, 0x1111, &image, &length));
    CHECK(!findVfctImage(nullptr, 100, 0x1002, 0x1111, &image, &length));
    Bytes bad = t;
    put32(&bad, 0x4c + 24, 0xffffffff); // an image length beyond the table
    CHECK(!findVfctImage(bad.data(), bad.size(), 0x1002, 0x1111, &image, &length));
    bad = t;
    put32(&bad, 0x34, 0xfffffff0);
    CHECK(!findVfctImage(bad.data(), bad.size(), 0x1002, 0x1111, &image, &length));
    // An empty entry is skipped and a first image inside the header isn't accepted.
    Bytes withEmpty = t;
    put32(&withEmpty, 0x4c + 24, 0);
    put16(&withEmpty, 0x4c + 12, 0x1002);
    Bytes empty(28, 0);
    withEmpty = Bytes(0x4c, 0);
    std::memcpy(&withEmpty[0], "VFCT", 4);
    put32(&withEmpty, 0x34, 0x4c);
    withEmpty.insert(withEmpty.end(), empty.begin(), empty.end()); // vendor and length 0: no image
    const size_t real = withEmpty.size();
    withEmpty.resize(real + 28 + a.size() + 28, 0);
    put16(&withEmpty, real + 12, 0x1002);
    put16(&withEmpty, real + 14, 0x1111);
    put32(&withEmpty, real + 24, static_cast<uint32_t>(a.size()));
    std::memcpy(&withEmpty[real + 28], a.data(), a.size());
    put32(&withEmpty, 4, static_cast<uint32_t>(withEmpty.size()));
    CHECK(findVfctImage(withEmpty.data(), withEmpty.size(), 0x1002, 0x1111, &image, &length));
    CHECK_EQ(length, a.size());
    for (const uint32_t first : {uint32_t{0}, uint32_t{0x30}, uint32_t{0x4b}}) {
        bad = t;
        put32(&bad, 0x34, first);
        CHECK(!findVfctImage(bad.data(), bad.size(), 0x1002, 0x1111, &image, &length));
    }
    // Also when a whole image header is there: it would overlap the table's own fields.
    for (const size_t first : {size_t{0x4b}, size_t{0x4c}, size_t{0x4d}}) {
        Bytes moved(first, 0);
        std::memcpy(&moved[0], t.data(), 0x40);
        put32(&moved, 0x34, static_cast<uint32_t>(first));
        moved.insert(moved.end(), t.begin() + 0x4c, t.end());
        put32(&moved, 4, static_cast<uint32_t>(moved.size()));
        CHECK_EQ(findVfctImage(moved.data(), moved.size(), 0x1002, 0x1111, &image, &length), first >= 0x4c);
    }
    // Two identical cards: device and function decide, the bus is preferred but may differ.
    Bytes twins = vfct({a, c}, {0x1111, 0x1111});
    const size_t second = 0x4c + 28 + a.size();
    put32(&twins, 0x4c, 3), put32(&twins, 0x4c + 4, 0), put32(&twins, 0x4c + 8, 0);
    put32(&twins, second, 4), put32(&twins, second + 4, 1), put32(&twins, second + 8, 0);
    const VfctAddress other = {4, 1, 0}, renumbered = {9, 1, 0}, missing = {4, 2, 0}, byBus = {3, 0, 0};
    const auto revision = [&](const VfctAddress &at) {
        if (!findVfctImage(twins.data(), twins.size(), 0x1002, 0x1111, &image, &length, &at))
            return 0;
        VbiosInfo found;
        CHECK(parseVbios(image, length, &found) == VbiosError::None);
        return static_cast<int>(found.displayTableRevision);
    };
    CHECK_EQ(revision(byBus), 5);
    CHECK_EQ(revision(other), 4);
    CHECK_EQ(revision(renumbered), 4); // the bus changed, device and function still say which
    CHECK_EQ(revision(missing), 0);
    // Same device and function on two buses: the bus picks. Then another function on the same device.
    put32(&twins, second + 4, 0);
    CHECK_EQ(revision(VfctAddress{4, 0, 0}), 4);
    CHECK_EQ(revision(VfctAddress{3, 0, 0}), 5);
    CHECK_EQ(revision(VfctAddress{9, 0, 0}), 5); // an unknown bus: the first with that device and function
    put32(&twins, second + 8, 1);
    CHECK_EQ(revision(VfctAddress{4, 0, 1}), 4);
    CHECK_EQ(revision(VfctAddress{4, 0, 2}), 0);
    for (size_t n = 0; n < t.size(); n += 7) { // any truncation
        const Bytes cut(t.begin(), t.begin() + static_cast<long>(n));
        if (findVfctImage(cut.data(), cut.size(), 0x1002, 0x2222, &image, &length))
            CHECK(image >= cut.data() && image + length <= cut.data() + cut.size());
    }
}

TEST(vbios_mutation_fuzz)
{
    uint32_t state = 0x41544f4d;
    const auto random = [&state] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };
    const char *env = std::getenv("RYZENTOSH_FUZZ_ITERATIONS");
    const int iterations = env ? std::atoi(env) : 20000;
    for (int n = 0; n < iterations; n++) {
        Bytes b = synthetic(random() % 2 ? 4 : 5);
        const int changes = 1 + static_cast<int>(random() % 10);
        for (int i = 0; i < changes; i++) {
            const size_t at = random() % 4 == 0 ? random() % b.size() : 0x100 + random() % 0x300; // the tables
            b[at] = static_cast<uint8_t>(random());
        }
        fixChecksum(&b);
        const size_t length = random() % 4 == 0 ? random() % (b.size() + 1) : b.size();
        const Bytes exact(b.begin(), b.begin() + static_cast<long>(length)); // ASan sees any read past the end
        VbiosInfo info;
        if (parseVbios(exact.data(), exact.size(), &info) != VbiosError::None)
            continue;
        CHECK(info.pathCount <= kMaxVbiosPaths && info.gpioCount <= kMaxVbiosGpios);
        CHECK(std::memchr(info.partNumber, 0, sizeof(info.partNumber)) != nullptr);
        for (uint8_t i = 0; i < info.pathCount; i++)
            CHECK(info.paths[i].transmitter <= 6 || info.paths[i].transmitter == 0xff);
    }
}

// RYZENTOSH_VFCT: the machine's own VFCT ACPI table, outside the repository. Expected: RB-0006 (DP-1 to DP-3 and
// HDMI-A-1 on the RX 7900 XTX, and one HDMI and one DisplayPort output on the Raphael iGPU). A table from a boot with the
// iGPU off has no iGPU image: the firmware lists only the GPUs it started (INTERFACES.md). The iGPU half is then skipped
// with that reason, not failed: a missing image says nothing about the parser.
TEST(ground_truth_vbios)
{
    const char *path = std::getenv("RYZENTOSH_VFCT");
    if (!path || !*path) {
        recordSkip("RYZENTOSH_VFCT is not set");
        return;
    }
    const auto table = capture::readFile(path);
    const uint8_t *image = nullptr;
    size_t length = 0;
    VbiosInfo info;
    CHECK(findVfctImage(table.data(), table.size(), 0x1002, 0x744c, &image, &length));
    CHECK(parseVbios(image, length, &info) == VbiosError::None);
    CHECK_EQ(info.pciDevice, 0x744c);
    CHECK_EQ(std::strncmp(info.partNumber, "113-31XFSHBS1.L04", 17), 0); // bridge 0001 vbios_version.txt
    CHECK_EQ(info.pathCount, 4);
    int dp = 0, hdmi = 0;
    bool transmitters[8] = {}, pins[8] = {}, lines[16] = {};
    for (uint8_t i = 0; i < info.pathCount; i++) {
        const VbiosPath &p = info.paths[i];
        dp += p.connector == VbiosConnector::DisplayPort;
        hdmi += p.connector == VbiosConnector::HdmiA;
        CHECK(p.hasDdc && p.hasHpd);
        CHECK(p.transmitter < 8 && !transmitters[p.transmitter]); // each wire once
        CHECK(p.hpdPinId < 8 && !pins[p.hpdPinId]);
        CHECK(!lines[p.ddcLine]);
        if (p.transmitter < 8)
            transmitters[p.transmitter] = true;
        if (p.hpdPinId < 8)
            pins[p.hpdPinId] = true;
        lines[p.ddcLine] = true;
        CHECK(findVbiosGpio(info, p.ddcRawId) != nullptr);
        CHECK(findVbiosGpio(info, p.hpdPinId) != nullptr);
    }
    // The rows of RB-0008. The transmitter is A=0, B=1, ...
    const struct {
        uint8_t instance, transmitter, line, hpd;
        uint32_t speed;
    } expected[] = {{1, 0, 3, 4, 13500}, {2, 4, 4, 5, 13500}, {3, 1, 2, 3, 13500}, {4, 3, 0, 1, 12000}};
    for (const auto &e : expected) {
        const VbiosPath *found = nullptr;
        for (uint8_t i = 0; i < info.pathCount; i++)
            if (info.paths[i].connectorInstance == e.instance)
                found = &info.paths[i];
        CHECK(found != nullptr);
        if (found == nullptr)
            continue;
        CHECK_EQ(found->transmitter, e.transmitter);
        CHECK_EQ(found->ddcLine, e.line);
        CHECK_EQ(found->hpdPinId, e.hpd);
        CHECK_EQ(found->maxSpeedMHz, e.speed);
        CHECK(found->connector == (e.instance == 4 ? VbiosConnector::HdmiA : VbiosConnector::DisplayPort));
    }
    CHECK_EQ(info.bootupDispclkKHz, 625000u);
    CHECK_EQ(info.i2cRefclkKHz, 50000u);
    // The hot-plug register bits and mask shifts of RB-0008.
    const struct {
        uint8_t id, shift, maskShift;
    } bits[] = {{1, 0, 0}, {3, 16, 16}, {4, 24, 20}, {5, 26, 24}};
    for (const auto &e : bits) {
        const VbiosGpio *gpio = findVbiosGpio(info, e.id);
        CHECK(gpio != nullptr && gpio->registerIndex == 0x5db5 && gpio->shift == e.shift && gpio->maskShift == e.maskShift);
    }
    CHECK_EQ(dp, 3);
    CHECK_EQ(hdmi, 1);
    CHECK_EQ(info.dceRefclkKHz, 100000u);
    // Counts only, so that a failure above can be read (an id beyond the copy is no defect).
    std::printf("     dGPU: %u paths, %u GPIO entries, %u copied\n", info.pathCount, info.gpioTableEntries, info.gpioCount);

    if (!findVfctImage(table.data(), table.size(), 0x1002, 0x164e, &image, &length)) {
        recordSkip("dGPU half ran; iGPU half skipped: this table has no 1002:164e image (iGPU not started by the firmware)");
        return;
    }
    CHECK(parseVbios(image, length, &info) == VbiosError::None);
    std::printf("     iGPU: %u paths, %u GPIO entries, %u copied\n", info.pathCount, info.gpioTableEntries, info.gpioCount);
    CHECK_EQ(info.displayTableRevision, 4);
    CHECK_EQ(info.pathCount, 2);
    CHECK(info.paths[0].connector == VbiosConnector::HdmiA);
    CHECK(info.paths[1].connector == VbiosConnector::DisplayPort);
    CHECK((info.paths[1].encoderCaps & kEncoderUsbC) != 0); // as the firmware states; not tested
    CHECK((info.paths[1].encoderCaps & kEncoderHbr3) != 0);
    CHECK_EQ(info.paths[0].encoderCaps, 0x1e0fu);
    CHECK_EQ(info.paths[1].encoderCaps, 0x010fu);
    for (uint8_t i = 0; i < info.pathCount; i++) {
        const VbiosPath &p = info.paths[i];
        CHECK(p.hasDdc && p.hasHpd); // a ddcLine of 0 alone would also be a dropped record
        CHECK(findVbiosGpio(info, p.ddcRawId) != nullptr);
        CHECK(findVbiosGpio(info, p.hpdPinId) != nullptr);
    }
    CHECK_EQ(info.paths[0].transmitter, 0);
    CHECK_EQ(info.paths[0].ddcLine, 0);
    CHECK_EQ(info.paths[0].hpdPinId, 1);
    CHECK_EQ(info.paths[1].transmitter, 2);
    CHECK_EQ(info.paths[1].ddcLine, 2);
    CHECK_EQ(info.paths[1].hpdPinId, 3);
    CHECK_EQ(info.bootupDispclkKHz, 625000u);
    CHECK_EQ(info.dceRefclkKHz, 24000u);
    CHECK_EQ(info.i2cRefclkKHz, 24000u);
}
