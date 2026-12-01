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
// path that isn't wired. Revision 5 keeps its records behind the paths.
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

    put16(&b, kGpio, 4 + 2 * 8);
    b[kGpio + 2] = 2;
    b[kGpio + 3] = 1;
    put32(&b, kGpio + 4, 0x1234);
    b[kGpio + 8] = 16;
    b[kGpio + 9] = 12;
    b[kGpio + 10] = 3;
    put32(&b, kGpio + 12, 0x5678);
    b[kGpio + 18] = 0x92;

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
    Bytes list = {1, 4, 0x92, 0x00, 2, 4, 3, 1, 3, 4, 0x10, 0x00, 4, 8, 0xa4, 0x1f, 0, 0, 0, 0, 0xff, 0};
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
    // An encoder list that also carries I2C, hot-plug, connector caps and speed: none of them counts.
    const Bytes encoderList = {1, 4, 0x95, 0, 2, 4, 9, 0, 3, 4, 0x77, 0, 4, 8, 1, 0, 0, 0, 0, 0, 20, 6, 0x08, 0x01, 0, 0,
                               20, 6, 0x01, 0, 0, 0, 0xff, 0};
    std::memcpy(&b[kObjects + 0x70], encoderList.data(), encoderList.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].ddcLine, 2);
    CHECK_EQ(info.paths[0].hpdPinId, 3);
    CHECK_EQ(info.paths[0].connectorCaps, 0x10);
    CHECK_EQ(info.paths[0].maxSpeedMHz, 8100u);
    CHECK_EQ(info.paths[0].encoderCaps, 0x108u); // the first caps record
    // Encoder capabilities in the display list, and repeated records: the first of each type counts.
    b = synthetic(4);
    const Bytes repeated = {1, 4, 0x92, 0, 1, 4, 0x97, 0, 2, 4, 3, 1, 2, 4, 6, 0, 3, 4, 0x10, 0, 3, 4, 0x20, 0, 4, 8, 0xa4,
                            0x1f, 0, 0, 0, 0, 4, 8, 1, 0, 0, 0, 0, 0, 20, 6, 0x55, 0, 0, 0, 0xff, 0};
    std::memcpy(&b[kObjects + 0x40], repeated.data(), repeated.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK_EQ(info.paths[0].ddcLine, 2);
    CHECK_EQ(info.paths[0].hpdPinId, 3);
    CHECK_EQ(info.paths[0].connectorCaps, 0x10);
    CHECK_EQ(info.paths[0].maxSpeedMHz, 8100u);
    CHECK_EQ(info.paths[0].encoderCaps, 0x108u); // not the one in the display list
    b = synthetic(5);
    std::memcpy(&b[kObjects + 0x40], repeated.data(), repeated.size());
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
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
    fixChecksum(&b);
    CHECK(parse(b, &info) == VbiosError::None);
    CHECK(!info.paths[0].hasDdc);
    CHECK_EQ(info.paths[0].ddcRawId, 0x12);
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
// HDMI-A-1 on the RX 7900 XTX, and one HDMI and one DisplayPort output on the Raphael iGPU).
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

    CHECK(findVfctImage(table.data(), table.size(), 0x1002, 0x164e, &image, &length));
    CHECK(parseVbios(image, length, &info) == VbiosError::None);
    CHECK_EQ(info.displayTableRevision, 4);
    CHECK_EQ(info.pathCount, 2);
    CHECK(info.paths[0].connector == VbiosConnector::HdmiA);
    CHECK(info.paths[1].connector == VbiosConnector::DisplayPort);
    CHECK((info.paths[1].encoderCaps & kEncoderUsbC) != 0); // as the firmware states; not tested
    CHECK((info.paths[1].encoderCaps & kEncoderHbr3) != 0);
    CHECK_EQ(info.paths[0].encoderCaps, 0x1e0fu);
    CHECK_EQ(info.paths[1].encoderCaps, 0x010fu);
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
