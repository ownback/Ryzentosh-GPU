// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Formats the reference monitor does not use, plausibility limits and the timing tables. All bytes are made up.

#include "check.h"
#include "synthetic_edid.h"

#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../src/framebuffer/edid/ModeList.h"
#include "../../src/framebuffer/edid/TimingFormulas.h"
#include "../../src/framebuffer/edid/TimingTables.h"

#include <memory>

using namespace rgpu;

namespace {

std::unique_ptr<DisplayInfo> parse(const synthetic::Bytes &b)
{
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(b.data(), b.size(), 0, info.get()) == EdidError::None);
    return info;
}

std::unique_ptr<DisplayInfo> parseExtension(const synthetic::Bytes &extension, uint8_t revision = 4)
{
    synthetic::BaseOptions o;
    o.revision = revision;
    o.extensions = 1;
    return parse(synthetic::join({synthetic::base(o), extension}));
}

std::unique_ptr<DisplayInfo> parseDisplayIdBlock(uint8_t tag, uint8_t revision, const synthetic::Bytes &payload)
{
    return parseExtension(synthetic::displayId(0x12, {synthetic::displayIdBlock(tag, revision, payload)}));
}

const DeclaredTiming *declared(const DisplayInfo &info, uint16_t w, uint16_t h, uint32_t milliHz)
{
    for (uint16_t i = 0; i < info.timingCount; i++) {
        const uint32_t r = refreshMilliHz(info.timings[i].timing);
        if (info.timings[i].timing.hActive == w && info.timings[i].timing.vActive == h && r + 40 > milliHz && r < milliHz + 40)
            return &info.timings[i];
    }
    return nullptr;
}

synthetic::Bytes descriptorWith(uint8_t tag, const synthetic::Bytes &data)
{
    synthetic::Bytes d = {0, 0, 0, tag, 0};
    d.insert(d.end(), data.begin(), data.end());
    d.resize(18, 0);
    return d;
}

} // namespace

TEST(displayid_type_ii_detailed)
{
    // The layout is from memory of DisplayID 1.3 and checked against this parser only.
    // 1280x720, horizontal blanking 160, front 48, sync 32, vertical blanking 21, front 3, sync 5, 63.5 MHz.
    const uint32_t clock = 6350 - 1, ha = 1280 / 8 - 1, hb = 160 / 8 - 1;
    const synthetic::Bytes d = {static_cast<uint8_t>(clock), static_cast<uint8_t>(clock >> 8), static_cast<uint8_t>(clock >> 16),
                                0x88, // preferred, horizontal sync positive
                                static_cast<uint8_t>(ha), static_cast<uint8_t>((ha >> 8) | hb << 1),
                                (48 / 8 - 1) << 4 | (32 / 8 - 1), static_cast<uint8_t>(719 & 0xff), static_cast<uint8_t>(719 >> 8),
                                20, (3 - 1) << 4 | (5 - 1)};
    const auto info = parseDisplayIdBlock(0x04, 0, d);
    CHECK_EQ(info->timingCount, 1);
    const Timing &t = info->timings[0].timing;
    CHECK_EQ(t.pixelClockHz, 63500000u);
    CHECK_EQ(t.hActive, 1280);
    CHECK_EQ(t.hBlank, 160);
    CHECK_EQ(t.hFrontPorch, 48);
    CHECK_EQ(t.hSyncWidth, 32);
    CHECK_EQ(t.vActive, 720);
    CHECK_EQ(t.vBlank, 21);
    CHECK_EQ(t.vFrontPorch, 3);
    CHECK_EQ(t.vSyncWidth, 5);
    CHECK(t.hSyncPositive && !t.vSyncPositive);
    CHECK((info->timings[0].flags & kTimingPreferred) != 0);

    synthetic::Bytes interlaced = d;
    interlaced[3] |= 0x10;
    const auto skipped = parseDisplayIdBlock(0x04, 0, interlaced);
    CHECK_EQ(skipped->timingCount, 0);
    CHECK((skipped->warnings & kWarnUnsupportedBlock) != 0);
}

TEST(displayid_type_iv_code_types)
{
    // Bits 6-7 of the revision: DMT ids, CTA VICs or HDMI VICs. The same code 16 means different modes.
    const auto dmt = parseDisplayIdBlock(0x06, 0x00, {0x10});
    CHECK(declared(*dmt, 1024, 768, 60004) != nullptr);
    const auto cta = parseDisplayIdBlock(0x06, 0x40, {16});
    CHECK(declared(*cta, 1920, 1080, 60000) != nullptr);
    CHECK_EQ(cta->timingCount, 1);
    const auto hdmi = parseDisplayIdBlock(0x06, 0x80, {1, 9}); // HDMI VIC 1 is 4K30; 9 is none
    CHECK(declared(*hdmi, 3840, 2160, 30000) != nullptr);
    CHECK((hdmi->warnings & kWarnUnknownVic) != 0);
    const auto reserved = parseDisplayIdBlock(0x06, 0xc0, {16});
    CHECK_EQ(reserved->timingCount, 0);
    CHECK((reserved->warnings & kWarnUnsupportedBlock) != 0);
    const auto unknownDmt = parseDisplayIdBlock(0x06, 0x00, {0xfe});
    CHECK_EQ(unknownDmt->timingCount, 0);
    CHECK((unknownDmt->warnings & kWarnUnusableTiming) != 0);
}

TEST(displayid_cta_bitmap)
{
    const auto info = parseDisplayIdBlock(0x08, 0, {0x00, 0x80, 0x00, 0x40}); // VIC 16 and VIC 31
    CHECK(declared(*info, 1920, 1080, 60000) != nullptr);
    CHECK(declared(*info, 1920, 1080, 50000) != nullptr);
    CHECK_EQ(info->timingCount, 2);
}

TEST(displayid_type_i_interlaced_is_skipped)
{
    const Timing t = synthetic::timing(74250, 1920, 88, 44, 2200, 1080, 4, 10, 1125, true, true);
    synthetic::Bytes d = synthetic::displayIdDetailed(t, false, 10000);
    CHECK_EQ(parseDisplayIdBlock(0x03, 0, d)->timingCount, 1);
    d[3] |= 0x10;
    const auto info = parseDisplayIdBlock(0x03, 0, d);
    CHECK_EQ(info->timingCount, 0);
    CHECK((info->warnings & kWarnUnsupportedBlock) != 0);
}

TEST(cvt_three_byte_codes)
{
    // 1920x1080 16:9 at 60 Hz, once with standard and once with reduced blanking. Expected totals are the published ones.
    synthetic::BaseOptions o;
    o.descriptors = {descriptorWith(0xf8, {0x01, 0x1b, 0x24, 0x08}), descriptorWith(0xf8, {0x01, 0x1b, 0x24, 0x01})};
    const auto info = parse(synthetic::base(o));
    CHECK_EQ(info->timingCount, 2);
    const Timing &standard = info->timings[0].timing, &reduced = info->timings[1].timing;
    CHECK_EQ(standard.pixelClockHz, 173000000u);
    CHECK_EQ(hTotal(standard), 2576u);
    CHECK_EQ(vTotal(standard), 1120u);
    CHECK_EQ(reduced.pixelClockHz, 138500000u);
    CHECK_EQ(hTotal(reduced), 2080u);
    CHECK_EQ(vTotal(reduced), 1111u);

    o.descriptors = {descriptorWith(0xf8, {0x01, 0, 0, 0, 0, 0, 0})}; // empty codes are skipped
    CHECK_EQ(parse(synthetic::base(o))->timingCount, 0);
}

TEST(established_timings_iii)
{
    synthetic::BaseOptions o;
    o.descriptors = {descriptorWith(0xf7, {0x0a, 0x02, 0x40, 0x00, 0x00, 0x00, 0x00})};
    const auto info = parse(synthetic::base(o));
    CHECK_EQ(info->timingCount, 2);
    CHECK(declared(*info, 1024, 768, 84997) != nullptr); // byte 6 bit 1
    CHECK(declared(*info, 1280, 768, 59870) != nullptr); // byte 7 bit 6
}

TEST(standard_timings_outside_dmt)
{
    // 1696x954 at 60 Hz is no DMT mode. EDID 1.3 makes it with GTF; EDID 1.4 with CVT unless its range descriptor says GTF.
    Timing gtf{}, cvt{};
    CHECK(gtfTiming(1696, 954, 60000, &gtf));
    CHECK(cvtTiming(1696, 954, 60000, CvtBlanking::Standard, false, &cvt));
    CHECK(!sameTiming(gtf, cvt));
    const struct {
        uint8_t revision;
        bool range;
        uint8_t support;
        bool expectCvt;
    } rows[] = {{3, false, 0, false}, {4, false, 0, true},     {4, true, 0x01, true},
                {4, true, 0x04, true}, {4, true, 0x00, false}, {4, true, 0x02, false}};
    for (const auto &r : rows) {
        synthetic::BaseOptions o;
        o.revision = r.revision;
        o.standard = {0xb5, 0xc0};
        if (r.range)
            o.descriptors = {synthetic::rangeDescriptor(48, 75, 30, 83, 17, 0, r.support)};
        const auto info = parse(synthetic::base(o));
        CHECK_EQ(info->timingCount, 1);
        if (info->timingCount == 1)
            CHECK(sameTiming(info->timings[0].timing, r.expectCvt ? cvt : gtf));
    }
}

TEST(implausible_timings_are_dropped)
{
    const struct {
        Timing t;
        bool usable;
    } rows[] = {
        {synthetic::timing(655350, 1, 1, 1, 3, 1, 1, 1, 3, true, true), false},   // 1x1 at 73 MHz
        {synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true), true},
        {synthetic::timing(148500, 319, 88, 44, 2200, 1080, 4, 5, 1125, true, true), false},
        {synthetic::timing(148500, 320, 88, 44, 2200, 199, 4, 5, 300, true, true), false},
        {synthetic::timing(25175, 640, 16, 96, 800, 480, 10, 2, 525, false, false), true},
        {synthetic::timing(1100, 640, 16, 96, 800, 480, 10, 2, 525, false, false), true}, // 2.6 Hz
        {synthetic::timing(3000000, 640, 16, 96, 800, 480, 10, 2, 525, false, false), false}, // 7143 Hz
    };
    for (const auto &r : rows)
        CHECK_EQ(isUsable(r.t), r.usable);
    // 1 Hz and 1000 Hz are the limits, inclusive; interlaced timings count fields.
    Timing t = synthetic::timing(420, 640, 16, 96, 800, 480, 10, 2, 525, false, false);
    t.pixelClockHz = 420000; // one frame a second, below the 1 MHz clock limit
    CHECK(!isUsable(t));
    t = synthetic::timing(1000, 640, 16, 96, 800, 480, 10, 2, 525, false, false);
    t.pixelClockHz = 420000000ull; // 1000 Hz
    CHECK(isUsable(t));
    t.pixelClockHz = 420000001ull;
    CHECK(!isUsable(t));
    t.interlaced = true;
    t.pixelClockHz = 210000001ull; // 1000 Hz fields
    CHECK(!isUsable(t));

    // In an EDID: the corrupt descriptor becomes a warning, not a mode.
    synthetic::BaseOptions o;
    o.descriptors = {synthetic::detailed(synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true)),
                     synthetic::detailed(synthetic::timing(655350, 1, 1, 1, 3, 1, 1, 1, 3, true, true))};
    const auto info = parse(synthetic::base(o));
    CHECK_EQ(info->timingCount, 1);
    CHECK((info->warnings & kWarnUnusableTiming) != 0);
}

TEST(amd_block_versions)
{
    const auto amd = [](const synthetic::Bytes &payload) {
        return parseExtension(synthetic::cta(0, {synthetic::dataBlock(3, payload)}, {}));
    };
    const auto body = [](uint8_t version, uint8_t caps, uint8_t lo, uint8_t hi, size_t length) {
        synthetic::Bytes p = {0x1a, 0x00, 0x00, version, caps, lo, hi};
        p.resize(length, 0);
        return p;
    };
    auto info = amd(body(1, 1, 48, 144, 8));
    CHECK(info->amd.present && info->amd.freeSync);
    CHECK_EQ(info->amd.maxRefreshHz, 144);
    CHECK(declaredVrrRange(*info, Transport::DisplayPort).source == VrrSource::AmdVendor);
    info = amd(body(1, 0, 48, 144, 8)); // FreeSync bit clear
    CHECK(info->amd.present && !info->amd.freeSync);
    CHECK(declaredVrrRange(*info, Transport::DisplayPort).source != VrrSource::AmdVendor);
    CHECK(!declaredVrrRange(*info, Transport::Hdmi).supported);
    info = amd(body(2, 1, 48, 120, 13));
    CHECK_EQ(info->amd.maxRefreshHz, 120);

    // Version 3 has its own maximum: byte 13, bits 0-1 of byte 14, and from 21 bytes on two more bits in byte 20.
    synthetic::Bytes v3 = body(3, 1, 48, 255, 15);
    v3[13] = 104;
    v3[14] = 1; // 256 + 104
    info = amd(v3);
    CHECK_EQ(info->amd.maxRefreshHz, 360);
    v3.resize(21, 0);
    v3[20] = 1;
    info = amd(v3);
    CHECK_EQ(info->amd.maxRefreshHz, 1384);
    CHECK_EQ(amd(body(3, 1, 48, 240, 15))->amd.maxRefreshHz, 0); // byte 6 doesn't count

    for (const size_t length : {size_t{3}, size_t{7}}) { // too short for a version 1 block
        info = amd(body(1, 1, 48, 144, length));
        CHECK(!info->amd.present);
        CHECK((info->warnings & kWarnBadDataBlock) != 0);
    }
    CHECK(!amd(body(3, 1, 48, 144, 14))->amd.present);
    CHECK(!amd(body(2, 1, 48, 144, 12))->amd.present);
    CHECK(!amd(body(0, 1, 48, 144, 20))->amd.present);
}

TEST(hdmi_vrr_without_a_maximum)
{
    const synthetic::Bytes vsdb = {0xd8, 0x5d, 0xc4, 0x01, 120, 0x80, 0x60, 0x00, 48, 0};
    const auto info = parseExtension(synthetic::cta(0, {synthetic::dataBlock(3, vsdb)}, {}), 3);
    const VrrRange r = declaredVrrRange(*info, Transport::Hdmi);
    CHECK(r.supported && r.source == VrrSource::HdmiForum);
    CHECK_EQ(r.minHz, 48);
    CHECK_EQ(r.maxHz, kVrrNoMaximum);
    const VrrRange floor = withFloor(r, 60);
    CHECK(floor.supported && floor.minHz == 60 && floor.maxHz == kVrrNoMaximum);
    synthetic::Bytes none = vsdb;
    none[8] = 0; // no VRR
    CHECK(!declaredVrrRange(*parseExtension(synthetic::cta(0, {synthetic::dataBlock(3, none)}, {}), 3), Transport::Hdmi).supported);
}

// The minimum is in payload byte 9 with the upper bits of the maximum, whose lower byte is byte 10.
TEST(hdmi_vrr_block_lengths)
{
    const auto range = [](size_t length) {
        synthetic::Bytes vsdb = {0xd8, 0x5d, 0xc4, 0x01, 120, 0x80, 0x60, 0x00, 0x40 | 40, 0x00};
        vsdb.resize(length);
        const auto next = synthetic::dataBlock(2, {16}); // its header would read as a minimum of 1 Hz
        return declaredVrrRange(*parseExtension(synthetic::cta(0, {synthetic::dataBlock(3, vsdb), next}, {}), 3), Transport::Hdmi);
    };
    CHECK(!range(8).supported);
    CHECK(range(9).supported);
    CHECK_EQ(range(9).minHz, 40);
    CHECK_EQ(range(9).maxHz, kVrrNoMaximum); // no maximum without its lower byte
    CHECK(range(10).supported);
    CHECK_EQ(range(10).minHz, 40);
    CHECK_EQ(range(10).maxHz, 256);
}

TEST(hdmi_vrr_declaration_limits)
{
    const auto range = [](uint8_t minHz, uint16_t maxHz) {
        const auto info = [&] {
            synthetic::Bytes vsdb = {0xd8, 0x5d, 0xc4, 0x01, 120, 0x80, 0x60, 0x00,
                                     static_cast<uint8_t>(minHz | (maxHz >> 2 & 0xc0)), static_cast<uint8_t>(maxHz)};
            return parseExtension(synthetic::cta(0, {synthetic::dataBlock(3, vsdb)}, {}), 3);
        }();
        return declaredVrrRange(*info, Transport::Hdmi);
    };
    CHECK(range(1, 100).supported && range(48, 100).supported && range(48, 0).supported);
    CHECK_EQ(range(48, 100).maxHz, 100);
    CHECK(!range(49, 144).supported);
    CHECK(!range(48, 99).supported && !range(48, 1).supported);
}

TEST(every_ycbcr420_map_counts)
{
    const synthetic::Bytes video = {97, 95, 93, 94};
    const auto info = parseExtension(synthetic::cta(0, {synthetic::extendedBlock(15, {0x01}), synthetic::dataBlock(2, video),
                                                       synthetic::extendedBlock(15, {0x04})}, {}), 3);
    unsigned marked = 0;
    bool first = false, third = false;
    for (uint16_t i = 0; i < info->timingCount; i++) {
        const bool also = (info->timings[i].flags & kTimingYcbcr420Also) != 0;
        marked += also ? 1 : 0;
        first = first || (also && info->timings[i].vic == 97);
        third = third || (also && info->timings[i].vic == 93);
    }
    CHECK(first && third);
    CHECK_EQ(marked, 2u); // two maps, one video block: the second map is bit 2 of the block's entries
}

TEST(ycbcr420_maps_beyond_the_limit_are_dropped_with_a_warning)
{
    const auto parse = [](unsigned maps) {
        std::vector<synthetic::Bytes> blocks = {synthetic::dataBlock(2, {97, 95, 93, 94, 16, 31})};
        for (unsigned k = 0; k < maps; k++)
            blocks.push_back(synthetic::extendedBlock(15, {static_cast<uint8_t>(1u << k)}));
        return parseExtension(synthetic::cta(0, blocks, {}), 3);
    };
    const auto marked = [](const auto &info) {
        unsigned n = 0;
        for (uint16_t i = 0; i < info->timingCount; i++)
            n += (info->timings[i].flags & kTimingYcbcr420Also) != 0 ? 1 : 0;
        return n;
    };
    const auto four = parse(4), six = parse(6);
    CHECK_EQ(marked(four), 4u);
    CHECK((four->warnings & kWarnUnsupportedBlock) == 0);
    CHECK_EQ(marked(six), 4u);
    CHECK((six->warnings & kWarnUnsupportedBlock) != 0);
}

TEST(ycbcr420_map_may_precede_its_video_block)
{
    const auto info = parseExtension(synthetic::cta(0, {synthetic::extendedBlock(15, {0x01}), synthetic::dataBlock(2, {97, 95})}, {}), 3);
    bool marked = false, other = false;
    for (uint16_t i = 0; i < info->timingCount; i++) {
        marked = marked || (info->timings[i].vic == 97 && (info->timings[i].flags & kTimingYcbcr420Also));
        other = other || (info->timings[i].vic == 95 && (info->timings[i].flags & kTimingYcbcr420Also));
    }
    CHECK(marked && !other);
}

// Frozen so that a typo in any entry is found. The tables were compared with drm_edid.c entry by entry (PR #18).
TEST(timing_tables_are_frozen)
{
    uint64_t vicHash = 14695981039346656037ull, dmtHash = vicHash;
    const auto mix = [](uint64_t *hash, uint64_t v) {
        for (unsigned i = 0; i < 64; i += 8) {
            *hash ^= v >> i & 0xff;
            *hash *= 1099511628211ull;
        }
    };
    const auto mixTiming = [&mix](uint64_t *hash, const Timing &t) {
        mix(hash, t.pixelClockHz);
        mix(hash, static_cast<uint64_t>(t.hActive) << 48 | static_cast<uint64_t>(t.hFrontPorch) << 32 | static_cast<uint64_t>(t.hSyncWidth) << 16 | t.hBlank);
        mix(hash, static_cast<uint64_t>(t.vActive) << 48 | static_cast<uint64_t>(t.vFrontPorch) << 32 | static_cast<uint64_t>(t.vSyncWidth) << 16 | t.vBlank);
        mix(hash, static_cast<uint64_t>(t.hSyncPositive) | static_cast<uint64_t>(t.vSyncPositive) << 1 | static_cast<uint64_t>(t.interlaced) << 2);
    };
    for (unsigned vic = 1; vic < 256; vic++) {
        Timing t{};
        bool fractional = false;
        const LookupResult r = lookupVic(static_cast<uint8_t>(vic), &t, &fractional);
        mix(&vicHash, static_cast<uint64_t>(r) << 8 | fractional);
        if (r == LookupResult::Found)
            mixTiming(&vicHash, t);
    }
    for (size_t i = 0; i < dmtCount(); i++) {
        Timing t{};
        CHECK(lookupDmt(dmtIdAt(i), &t));
        mix(&dmtHash, dmtIdAt(i));
        mixTiming(&dmtHash, t);
    }
    CHECK_EQ(vicHash, 0x5e89b0e19415263full);
    CHECK_EQ(dmtHash, 0x34eb9440604f3ac6ull);
}
