// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "check.h"
#include "synthetic_edid.h"

#include "../../src/framebuffer/display/PublishedModes.h"
#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../src/framebuffer/edid/ModeList.h"
#include "../../src/framebuffer/edid/TimingFormulas.h"
#include "../../src/framebuffer/edid/TimingTables.h"

#include <cstdlib>
#include <cstring>
#include <memory>

using namespace rgpu;

namespace {

std::unique_ptr<DisplayInfo> parse(const synthetic::Bytes &b, EdidError expected = EdidError::None, uint32_t options = 0)
{
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(b.data(), b.size(), options, info.get()) == expected);
    return info;
}

std::unique_ptr<ModeList> modes(const DisplayInfo &info, uint32_t flags = 0, uint64_t maxClock = 0)
{
    auto list = std::make_unique<ModeList>();
    buildModeList(info, ModePolicy{flags, maxClock}, list.get());
    return list;
}

bool has(const ModeList &list, uint16_t w, uint16_t h, uint32_t milliHz)
{
    for (uint16_t i = 0; i < list.count; i++) {
        const uint32_t r = list.modes[i].refreshMilliHz;
        if (list.modes[i].timing.hActive == w && list.modes[i].timing.vActive == h && r + 20 > milliHz && r < milliHz + 20)
            return true;
    }
    return false;
}

const Mode *find(const ModeList &list, uint16_t w, uint16_t h, uint32_t milliHz)
{
    for (uint16_t i = 0; i < list.count; i++) {
        const uint32_t r = list.modes[i].refreshMilliHz;
        if (list.modes[i].timing.hActive == w && list.modes[i].timing.vActive == h && r + 20 > milliHz && r < milliHz + 20)
            return &list.modes[i];
    }
    return nullptr;
}

} // namespace

TEST(header_and_checksum_errors)
{
    const auto good = synthetic::referenceDisplayPort();
    DisplayInfo *info = new DisplayInfo;
    CHECK(parseEdid(good.data(), 127, 0, info) == EdidError::TooShort);
    auto bad = good;
    bad[1] = 0;
    CHECK(parseEdid(bad.data(), bad.size(), 0, info) == EdidError::BadHeader);
    bad = good;
    bad[60] ^= 1;
    CHECK(parseEdid(bad.data(), bad.size(), 0, info) == EdidError::BadChecksum);
    CHECK(parseEdid(bad.data(), bad.size(), kAllowBadBaseChecksum, info) == EdidError::None);
    CHECK((info->warnings & kWarnBaseChecksum) != 0);
    bad = good;
    bad[18] = 2;
    synthetic::fixChecksum(&bad, 0);
    CHECK(parseEdid(bad.data(), bad.size(), 0, info) == EdidError::Unsupported);
    delete info;
}

TEST(base_block_fields)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    CHECK(std::strcmp(info->manufacturer, "RYZ") == 0);
    CHECK_EQ(info->productCode, 0x1234);
    CHECK_EQ(info->manufactureYear, 2026);
    CHECK_EQ(info->edidRevision, 4);
    CHECK(info->digital);
    CHECK_EQ(info->bitsPerColor, 12);
    CHECK(info->interface == DigitalInterface::DisplayPort);
    CHECK(info->continuousFrequency);
    CHECK_EQ(info->gammaX100, 220);
    CHECK(std::strcmp(info->productName, "SYNTH DP") == 0);
    CHECK(info->range.present);
    CHECK_EQ(info->range.minVerticalHz, 48);
    CHECK_EQ(info->range.maxVerticalHz, 240);
    CHECK_EQ(info->range.minHorizontalKHz, 390);
    CHECK_EQ(info->range.maxHorizontalKHz, 390);
    CHECK_EQ(info->range.maxPixelClockMHz, 1060);
    CHECK_EQ(info->blocksParsed, 3);
    CHECK_EQ(info->warnings, 0u);
}

TEST(range_limit_offsets)
{
    // Only the 10b and 11b codes add 255: bit 1 the maximum, both bits the minimum too.
    const struct {
        uint8_t code;
        int minV, maxV;
    } cases[] = {{0, 48, 144}, {1, 48, 144}, {2, 48, 399}, {3, 303, 399}};
    for (const auto &c : cases) {
        synthetic::BaseOptions o;
        o.descriptors = {synthetic::rangeDescriptor(48, 144, 30, 200, 60, c.code, 1)};
        const auto info = parse(synthetic::base(o));
        CHECK_EQ(info->range.minVerticalHz, c.minV);
        CHECK_EQ(info->range.maxVerticalHz, c.maxV);
    }
    synthetic::BaseOptions o; // EDID 1.3 has no offsets
    o.revision = 3;
    o.descriptors = {synthetic::rangeDescriptor(48, 144, 30, 200, 60, 0x0f, 0)};
    CHECK_EQ(parse(synthetic::base(o))->range.maxVerticalHz, 144);
}

TEST(displayport_reference_modes)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto list = modes(*info);
    CHECK(has(*list, 2560, 1440, 239970));
    CHECK(has(*list, 2560, 1440, 143991));
    CHECK(has(*list, 2560, 1440, 119998));
    CHECK(has(*list, 2560, 1440, 59951));
    CHECK(has(*list, 1920, 1080, 120000));
    CHECK(has(*list, 1920, 1080, 119880)); // 1000/1001 partner of VIC 63
    CHECK(has(*list, 1920, 1080, 60000));
    CHECK(!has(*list, 1920, 1080, 59940)); // not declared through a VIC
    CHECK(has(*list, 1280, 1024, 75025));
    CHECK(has(*list, 1024, 768, 60004));
    CHECK(has(*list, 800, 600, 60317));
    CHECK(has(*list, 640, 480, 59940));
    CHECK(!has(*list, 640, 480, 60000));
    CHECK_EQ(list->count, 11);
    CHECK_EQ(list->modes[list->preferredIndex].refreshMilliHz, 239970u);

    const auto partners = modes(*info, kPolicyPartnerOfMatchingTimings);
    CHECK(has(*partners, 640, 480, 60000));
    CHECK(has(*partners, 1920, 1080, 59940));
    CHECK_EQ(partners->count, 13);

    const auto capped = modes(*info, 0, 600000000);
    CHECK(!has(*capped, 2560, 1440, 239970));
    CHECK(has(*capped, 2560, 1440, 143991));
}

TEST(hdmi_reference_modes)
{
    const auto info = parse(synthetic::referenceHdmi());
    CHECK_EQ(info->warnings, 0u);
    const auto list = modes(*info);
    CHECK_EQ(list->count, 30);
    CHECK(has(*list, 3840, 2160, 120000));
    CHECK(has(*list, 3840, 2160, 119880));
    CHECK(has(*list, 3840, 2160, 23976));
    CHECK(has(*list, 3840, 2160, 50000));
    CHECK(!has(*list, 3840, 2160, 49950));
    CHECK(has(*list, 720, 576, 50000));
    CHECK(has(*list, 720, 480, 59940));
    const Mode *uhd60 = find(*list, 3840, 2160, 60000);
    CHECK(uhd60 && (uhd60->flags & kTimingYcbcr420Also)); // capability map bits 0 and 1
    const Mode *uhd30 = find(*list, 3840, 2160, 30000);
    CHECK(uhd30 && !(uhd30->flags & kTimingYcbcr420Also));
    CHECK(uhd30 && (uhd30->sources & kSourceHdmiVic) && (uhd30->sources & kSourceCtaVic)); // HDMI VIC 1 = VIC 95
    const Mode *preferred = &list->modes[list->preferredIndex];
    CHECK_EQ(preferred->refreshMilliHz, 239970u);
    const Mode *first = find(*list, 2560, 1440, 59951);
    CHECK(first && !(first->flags & kTimingPreferred)); // EDID 1.3 without the preferred bit
}

TEST(hdr_and_vrr_capabilities)
{
    const auto dp = parse(synthetic::referenceDisplayPort());
    CHECK(supportsHdr10(*dp));
    CHECK_EQ(dp->hdr.eotfs, kEotfSdrGamma | kEotfPq);
    // CTA-861.3 formulas: 50 * 2^(115/32) = 603.666, 50 * 2^(79/32) = 276.782, 603.666 / 255^2 / 100 cd/m2.
    CHECK(std::abs(static_cast<int>(dp->hdr.maxLuminanceMilliNits) - 603666) <= 20);
    CHECK(std::abs(static_cast<int>(dp->hdr.maxFrameAverageMilliNits) - 276782) <= 20);
    CHECK_EQ(dp->hdr.minLuminanceMicroNits, 93u);
    CHECK(supportsRgbDepth(*dp, Transport::DisplayPort, 10));
    CHECK(supportsRgbDepth(*dp, Transport::DisplayPort, 12));
    CHECK(!supportsRgbDepth(*dp, Transport::DisplayPort, 16));

    const VrrRange range = declaredVrrRange(*dp, Transport::DisplayPort);
    CHECK(range.supported && range.source == VrrSource::AmdVendor);
    CHECK_EQ(range.minHz, 48);
    CHECK_EQ(range.maxHz, 240);
    const VrrRange product = withFloor(range, 60);
    CHECK(product.supported);
    CHECK_EQ(product.minHz, 60);
    CHECK_EQ(product.maxHz, 240);
    CHECK(!withFloor(range, 240).supported);
    CHECK_EQ(withFloor(range, 40).minHz, 48); // a lower floor never widens the range

    const auto list = modes(*dp);
    const Mode *fast = find(*list, 2560, 1440, 239970);
    CHECK(fast != nullptr);
    CHECK_EQ(verticalBlankingExtension(fast->timing, 60), 4856u);
    CHECK_EQ(verticalBlankingExtension(fast->timing, 48), 6474u);
    CHECK_EQ(verticalBlankingExtension(fast->timing, 240), 0u);
    const Mode *slow = find(*list, 2560, 1440, 59951);
    CHECK(slow != nullptr);
    CHECK_EQ(verticalBlankingExtension(slow->timing, 60), 0u); // a 60 Hz mode has no range at a 60 Hz floor

    const auto hdmi = parse(synthetic::referenceHdmi());
    const VrrRange h = declaredVrrRange(*hdmi, Transport::Hdmi);
    CHECK(h.supported && h.source == VrrSource::HdmiForum);
    CHECK_EQ(h.minHz, 48);
    CHECK_EQ(h.maxHz, 240);
    CHECK(hdmi->hdmiForum.scdcPresent);
    CHECK(hdmi->hdmiForum.maxFrlRate == FrlRate::R12x4);
    CHECK(!hdmi->hdmiForum.dsc12);
    CHECK(hdmi->hdmi.supportsAi);
    CHECK_EQ(hdmi->hdmi.maxTmdsMHz, 340);
    CHECK_EQ(hdmi->hdmiForum.maxTmdsMHz, 600);
    CHECK(supportsRgbDepth(*hdmi, Transport::Hdmi, 10));
    CHECK(!supportsRgbDepth(*hdmi, Transport::Hdmi, 16));
}

TEST(no_hdr_or_vrr_without_the_blocks)
{
    synthetic::BaseOptions o;
    o.features = 0x02;
    o.descriptors = {synthetic::detailed(synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true)),
                     synthetic::rangeDescriptor(48, 75, 30, 83, 17, 0, 1)};
    const auto info = parse(synthetic::base(o));
    CHECK(!supportsHdr10(*info));
    CHECK(!declaredVrrRange(*info, Transport::DisplayPort).supported); // range limits without continuous frequency
    CHECK(!declaredVrrRange(*info, Transport::Hdmi).supported);
}

TEST(extension_errors_are_contained)
{
    auto b = synthetic::referenceDisplayPort();
    b[128 + 20] ^= 0xff; // break the CTA block's checksum
    auto info = parse(b);
    CHECK((info->warnings & kWarnExtensionChecksum) != 0);
    CHECK(!info->ctaPresent);
    CHECK(info->displayId.present); // the next block still counts
    b = synthetic::referenceDisplayPort();
    b.resize(256); // the legacy stack's 2-of-3-blocks case
    info = parse(b);
    CHECK((info->warnings & kWarnTruncated) != 0);
    CHECK(!has(*modes(*info), 2560, 1440, 239970));
    CHECK(has(*modes(*info), 2560, 1440, 143991));
}

TEST(interlaced_detailed_timing)
{
    synthetic::BaseOptions o;
    Timing t = synthetic::timing(74250, 1920, 88, 44, 2200, 1080, 4, 10, 1125, true, true);
    t.interlaced = true;
    o.descriptors = {synthetic::detailed(t)};
    const auto info = parse(synthetic::base(o));
    CHECK_EQ(info->timingCount, 1);
    CHECK(sameTiming(info->timings[0].timing, t));
    CHECK_EQ(refreshMilliHz(info->timings[0].timing), 60000u);
    CHECK_EQ(modes(*info)->count, 0);
    CHECK_EQ(modes(*info, kPolicyInterlaced)->count, 1);
}

TEST(short_video_descriptor_encoding)
{
    // 0x90 = native VIC 16; 0xd2 = 210 is a VIC of its own, not native VIC 82; 0x80 is reserved; 21 is pixel repeated.
    const auto b = synthetic::join({[] {
                                        synthetic::BaseOptions o;
                                        o.extensions = 1;
                                        return synthetic::base(o);
                                    }(),
                                    synthetic::cta(0, {synthetic::dataBlock(2, {0x90, 0xd2, 0x80, 21, 220})}, {})});
    const auto info = parse(b);
    CHECK_EQ(info->timingCount, 2);
    CHECK_EQ(info->timings[0].vic, 16);
    CHECK((info->timings[0].flags & kTimingNative) != 0);
    CHECK_EQ(info->timings[1].vic, 210);
    CHECK(!(info->timings[1].flags & kTimingNative));
    CHECK((info->warnings & kWarnUnknownVic) != 0);
    CHECK((info->warnings & kWarnUnlistedVic) != 0);
}

TEST(ycbcr420_only_formats)
{
    const auto b = synthetic::join({[] {
                                        synthetic::BaseOptions o;
                                        o.extensions = 1;
                                        return synthetic::base(o);
                                    }(),
                                    synthetic::cta(0, {synthetic::dataBlock(2, {95}), synthetic::extendedBlock(14, {97})}, {})});
    const auto info = parse(b);
    const auto list = modes(*info);
    const Mode *only = find(*list, 3840, 2160, 60000);
    CHECK(only && (only->flags & kTimingYcbcr420Only));
    const Mode *partner = find(*list, 3840, 2160, 59940);
    CHECK(partner && (partner->flags & kTimingYcbcr420Only) && (partner->flags & kTimingFractionalRate));
    const Mode *plain = find(*list, 3840, 2160, 30000);
    CHECK(plain && !(plain->flags & kTimingYcbcr420Only));
}

TEST(hdmi_forum_vsdb_and_scdb_agree)
{
    const synthetic::Bytes fields = {1, 120, 0x80, 0x63, 0x1e, 0x30 | 0x40, 0x20, 0x8b, 0x64, 10}; // version onwards
    synthetic::Bytes vsdb = {0xd8, 0x5d, 0xc4};
    synthetic::Bytes scdb = {0, 0}; // reserved bytes after the extended tag
    vsdb.insert(vsdb.end(), fields.begin(), fields.end());
    scdb.insert(scdb.end(), fields.begin(), fields.end());
    const synthetic::Bytes blocks[] = {synthetic::dataBlock(3, vsdb), synthetic::extendedBlock(121, scdb)};
    for (const auto &block : blocks) {
        synthetic::BaseOptions o;
        o.extensions = 1;
        const auto info = parse(synthetic::join({synthetic::base(o), synthetic::cta(0, {block}, {})}));
        const HdmiForum &h = info->hdmiForum;
        CHECK(h.present);
        CHECK_EQ(h.maxTmdsMHz, 600);
        CHECK(h.maxFrlRate == FrlRate::R12x4);
        CHECK(h.allm && h.fastVactive && h.negativeMvrr && h.cinemaVrr);
        CHECK_EQ(h.vrrMinHz, 48);
        CHECK_EQ(h.vrrMaxHz, 0x120);
        CHECK(h.dsc12 && h.dscAllBpp && h.dsc10bpc && h.dsc12bpc && !h.dscNative420);
        CHECK(h.dscMaxFrlRate == FrlRate::R12x4);
        CHECK_EQ(h.dscMaxSlicesCode, 4);
        CHECK_EQ(h.dscTotalChunkKBytes, 10);
    }
}

TEST(extension_override_block)
{
    synthetic::BaseOptions o;
    o.extensions = 1;
    const auto base = synthetic::base(o);
    const auto first = synthetic::cta(0, {synthetic::extendedBlock(0x78, {2}), synthetic::dataBlock(2, {16})}, {});
    const auto second = synthetic::cta(0, {synthetic::dataBlock(2, {97})}, {});
    const auto all = synthetic::join({base, first, second});
    CHECK_EQ(edidBlocksToRead(all.data(), 128), 2u);
    CHECK_EQ(edidBlocksToRead(all.data(), 256), 3u);
    const auto info = parse(all);
    CHECK_EQ(info->extensionsDeclared, 2);
    CHECK(has(*modes(*info), 3840, 2160, 60000));
}

TEST(displayid_v2_blocks)
{
    const Timing t = synthetic::timing(1066500, 3440, 8, 32, 3520, 1440, 115, 8, 1683, true, false);
    const uint32_t minClock = 100000 - 1, maxClock = 1100000 - 1;
    const synthetic::Bytes dynamic = {static_cast<uint8_t>(minClock), static_cast<uint8_t>(minClock >> 8),
                                      static_cast<uint8_t>(minClock >> 16), static_cast<uint8_t>(maxClock),
                                      static_cast<uint8_t>(maxClock >> 8), static_cast<uint8_t>(maxClock >> 16),
                                      40, 104, 0x81}; // 40..360 Hz (bit 0 = max bit 8), seamless
    const synthetic::Bytes formula = {0x02, 0x7f, 0x07, 0x37, 0x04, 59}; // CVT-RB2 1920x1080@60
    synthetic::BaseOptions o;
    o.extensions = 1;
    const auto info = parse(synthetic::join(
        {synthetic::base(o),
         synthetic::displayId(0x20, {synthetic::displayIdBlock(0x22, 0, synthetic::displayIdDetailed(t, true, 1000)),
                                     synthetic::displayIdBlock(0x24, 0, formula),
                                     synthetic::displayIdBlock(0x25, 1, dynamic)})}));
    CHECK_EQ(info->warnings, 0u);
    CHECK_EQ(info->displayId.version, 0x20);
    CHECK_EQ(info->timingCount, 2);
    CHECK(sameTiming(info->timings[0].timing, t));
    CHECK((info->timings[0].flags & kTimingPreferred) != 0);
    CHECK_EQ(info->timings[1].timing.hActive, 1920);
    CHECK_EQ(hTotal(info->timings[1].timing), 2000u);
    const VrrRange r = declaredVrrRange(*info, Transport::DisplayPort);
    CHECK(r.supported && r.source == VrrSource::DisplayIdDynamicRange);
    CHECK_EQ(r.minHz, 40);
    CHECK_EQ(r.maxHz, 360);
}

TEST(established_and_standard_timings)
{
    synthetic::BaseOptions o;
    o.established[0] = 0xff;
    o.established[1] = 0xff;
    o.established[2] = 0x80;
    const auto info = parse(synthetic::base(o));
    CHECK_EQ(info->timingCount, 16); // 17 bits, the interlaced 1024x768 isn't a mode
    const auto list = modes(*info);
    CHECK(has(*list, 720, 400, 70082));
    CHECK(has(*list, 832, 624, 74551));
    CHECK(has(*list, 1152, 870, 75062));

    synthetic::BaseOptions s;
    s.standard = {0xa9, 0x40, 0x8b, 0xc0, 0x95, 0x00}; // 1600x1200@60 (DMT), 1360 16:9 = 1366x768, 1440x900@60 (DMT)
    const auto std = modes(*parse(synthetic::base(s)));
    CHECK(has(*std, 1600, 1200, 60000));
    CHECK(has(*std, 1366, 768, 59790));
    CHECK(has(*std, 1440, 900, 59887));
    CHECK_EQ(std->count, 3);
}

TEST(vic_table_rates)
{
    const struct {
        uint8_t vic;
        uint32_t milliHz;
        bool fractional;
    } rows[] = {{1, 60000, true},   {3, 60000, true},   {4, 60000, true},   {5, 60000, true},   {16, 60000, true},
                {18, 50000, false}, {19, 50000, false}, {20, 50000, false}, {32, 24000, true},  {33, 25000, false},
                {34, 30000, true},  {39, 50000, false}, {63, 120000, true}, {64, 100000, false}, {92, 120000, true},
                {97, 60000, true},  {107, 60000, true}, {117, 100000, false}, {118, 120000, true}, {126, 60000, true},
                {193, 120000, true}, {199, 60000, true}, {201, 120000, true}, {217, 120000, true}, {219, 120000, true}};
    for (const auto &r : rows) {
        Timing t{};
        bool f = false;
        CHECK(lookupVic(r.vic, &t, &f) == LookupResult::Found);
        CHECK_EQ(refreshMilliHz(t), r.milliHz);
        CHECK_EQ(f, r.fractional);
        bool isFractional = true;
        CHECK(findVic(t, &isFractional) != 0 && !isFractional);
    }
    int found = 0, unlisted = 0;
    for (int vic = 0; vic < 256; vic++) {
        Timing t{};
        bool f = false;
        switch (lookupVic(static_cast<uint8_t>(vic), &t, &f)) {
        case LookupResult::Found:
            found++;
            CHECK(isUsable(t));
            break;
        case LookupResult::Unlisted: unlisted++; break;
        case LookupResult::Unknown: CHECK(vic == 0 || (vic >= 128 && vic <= 192) || vic >= 220); break;
        }
    }
    CHECK_EQ(found + unlisted, 154); // VICs 1..127 and 193..219
    CHECK_EQ(unlisted, 32);
}

TEST(dmt_table_is_consistent)
{
    CHECK_EQ(dmtCount(), 87u); // 0x01..0x58 without the interlaced 0x0f
    for (size_t i = 0; i < dmtCount(); i++) {
        Timing t{};
        CHECK(lookupDmt(dmtIdAt(i), &t) && isUsable(t));
        const uint32_t hz = refreshMilliHz(t);
        CHECK(hz > 55000 && hz < 121000);
    }
}

TEST(cvt_reproduces_dmt)
{
    // DMT entries that the standard says come from CVT.
    const struct {
        uint8_t id;
        uint32_t milliHz;
        CvtBlanking blanking;
    } rows[] = {{0x16, 60000, CvtBlanking::Reduced},  {0x17, 60000, CvtBlanking::Standard},
                {0x1b, 60000, CvtBlanking::Reduced},  {0x1c, 60000, CvtBlanking::Standard},
                {0x29, 60000, CvtBlanking::Reduced},  {0x2a, 60000, CvtBlanking::Standard},
                {0x2b, 75000, CvtBlanking::Standard}, {0x2e, 60000, CvtBlanking::Reduced},
                {0x2f, 60000, CvtBlanking::Standard}, {0x39, 60000, CvtBlanking::Reduced},
                {0x3a, 60000, CvtBlanking::Standard}, {0x3c, 85000, CvtBlanking::Standard},
                {0x44, 60000, CvtBlanking::Reduced},  {0x45, 60000, CvtBlanking::Standard},
                {0x46, 75000, CvtBlanking::Standard}, {0x4c, 60000, CvtBlanking::Reduced},
                {0x4d, 60000, CvtBlanking::Standard}, {0x4f, 85000, CvtBlanking::Standard},
                {0x57, 60000, CvtBlanking::ReducedV2}};
    for (const auto &r : rows) {
        Timing dmt{}, cvt{};
        CHECK(lookupDmt(r.id, &dmt));
        CHECK(cvtTiming(dmt.hActive, dmt.vActive, r.milliHz, r.blanking, false, &cvt));
        if (!sameTiming(dmt, cvt))
            std::printf("    DMT 0x%02x: clock %llu vs %llu, ht %u vs %u, vt %u vs %u\n", r.id,
                        static_cast<unsigned long long>(dmt.pixelClockHz), static_cast<unsigned long long>(cvt.pixelClockHz),
                        hTotal(dmt), hTotal(cvt), vTotal(dmt), vTotal(cvt));
        CHECK(sameTiming(dmt, cvt));
    }
    Timing video{};
    CHECK(cvtTiming(4096, 2160, 60000, CvtBlanking::ReducedV2, true, &video));
    Timing dmt58{};
    CHECK(lookupDmt(0x58, &dmt58) && sameTiming(video, dmt58));
}

TEST(gtf_matches_a_published_example)
{
    // The GTF standard's 640x480@75 worked timing: totals and porches.
    Timing t{};
    CHECK(gtfTiming(640, 480, 75000, &t));
    CHECK_EQ(hTotal(t), 816u);
    CHECK_EQ(vTotal(t), 502u);
    CHECK_EQ(t.hSyncWidth, 64);
    CHECK_EQ(t.vSyncWidth, 3);
    CHECK_EQ(t.vFrontPorch, 1);
    CHECK_EQ(refreshMilliHz(t), 75000u);
    CHECK(!gtfTiming(0, 480, 60000, &t));
    CHECK(!gtfTiming(640, 480, 0, &t));
}

TEST(too_many_timings_are_reported)
{
    synthetic::Bytes all;
    synthetic::BaseOptions o;
    o.extensions = 12;
    all = synthetic::base(o);
    for (int i = 0; i < 12; i++) {
        synthetic::Bytes vics;
        for (uint8_t v = 60; v < 91; v++)
            vics.push_back(v);
        const auto x = synthetic::cta(0, {synthetic::dataBlock(2, vics)}, {});
        all.insert(all.end(), x.begin(), x.end());
    }
    const auto info = parse(all);
    CHECK_EQ(info->timingCount, kMaxDeclaredTimings);
    CHECK((info->warnings & kWarnTooManyTimings) != 0);
    CHECK(modes(*info)->truncated);
}

// Structured mutation: random byte changes with checksums repaired, so that the parser gets past the first gate.
// Runs under ASan and UBSan in CI; the assertions here are the invariants callers rely on.
TEST(mutation_fuzz)
{
    const synthetic::Bytes seeds[] = {synthetic::referenceDisplayPort(), synthetic::referenceHdmi()};
    uint32_t state = 0x52595a45;
    const auto random = [&state] {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };
    const char *env = std::getenv("RYZENTOSH_FUZZ_ITERATIONS");
    const int iterations = env ? std::atoi(env) : 60000;
    auto info = std::make_unique<DisplayInfo>();
    auto list = std::make_unique<ModeList>();
    auto published = std::make_unique<PublishedModes>();
    for (int n = 0; n < iterations; n++) {
        synthetic::Bytes b = seeds[random() % 2];
        const int changes = 1 + static_cast<int>(random() % 12);
        for (int i = 0; i < changes; i++)
            b[8 + random() % (b.size() - 8)] = static_cast<uint8_t>(random());
        b[18] = 1;
        for (size_t block = 0; block < b.size(); block += 128) {
            if (b[block] == 0x70 && b[block + 2] <= 121) { // the DisplayID section has its own checksum
                const size_t end = block + 5 + b[block + 2];
                uint8_t sum = 0;
                for (size_t i = block + 1; i < end; i++)
                    sum = static_cast<uint8_t>(sum + b[i]);
                b[end] = static_cast<uint8_t>(0u - sum);
            }
            synthetic::fixChecksum(&b, block);
        }
        const size_t length = random() % 4 == 0 ? random() % (b.size() + 1) : b.size();
        // An exactly sized heap copy lets ASan see any read past the end.
        const std::vector<uint8_t> exact(b.begin(), b.begin() + static_cast<long>(length));
        if (parseEdid(exact.data(), exact.size(), 0, info.get()) != EdidError::None)
            continue;
        CHECK(info->timingCount <= kMaxDeclaredTimings);
        CHECK(std::memchr(info->productName, 0, sizeof(info->productName)) != nullptr);
        for (uint16_t i = 0; i < info->timingCount; i++)
            CHECK(isUsable(info->timings[i].timing));
        buildModeList(*info, ModePolicy{random() % 4, 0}, list.get());
        CHECK(list->count <= kMaxModes);
        CHECK(list->count == 0 || list->preferredIndex < list->count);
        for (uint16_t i = 0; i < list->count; i++) {
            (void)verticalBlankingExtension(list->modes[i].timing, 60);
            for (uint16_t j = 0; j < i; j++)
                CHECK(!sameTiming(list->modes[i].timing, list->modes[j].timing));
        }
        (void)supportsHdr10(*info);
        PublishPolicy publish{};
        publish.transport = random() % 2 ? Transport::DisplayPort : Transport::Hdmi;
        publish.msaTimingParIgnored = random() % 2 != 0;
        publish.vrrFloorHz = static_cast<uint16_t>(random() % 100);
        publish.hdmiHdrMaxHz = 120;
        publish.hdmiHdrMaxFrl = static_cast<FrlRate>(random() % 7);
        publish.dp = {DpRate::Hbr3, 4, true, true, 0x3b, 340, 2560, 12};
        publish.hdmi = hdmiSink(*info);
        buildPublishedModes(*info, *list, publish, published.get());
        CHECK(published->count <= kMaxPublishedModes);
        CHECK(published->count == 0 || published->preferredIndex < published->count);
        for (uint16_t i = 0; i < published->count; i++) {
            CHECK(published->modes[i].id != 0 && published->modes[i].id <= 0x7fffffffu);
            for (uint16_t j = 0; j < i; j++)
                CHECK(published->modes[i].id != published->modes[j].id);
        }
    }
}
