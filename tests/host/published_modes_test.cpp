// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The variants each output offers, against the rules of RB-0007 section 3 (CoreDisplay) and RB-0006 (the captures).

#include "check.h"
#include "synthetic_edid.h"

#include "../../src/framebuffer/display/AppleTiming.h"
#include "../../src/framebuffer/display/PublishedModes.h"
#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../tools/edidtool/linux_capture.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>

using namespace rgpu;

namespace {

constexpr DpSink kSink = {DpRate::Hbr3, 4, true, true, 0x3b, 340, 2560, 12};

std::unique_ptr<DisplayInfo> parse(const synthetic::Bytes &b)
{
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(b.data(), b.size(), 0, info.get()) == EdidError::None);
    return info;
}

// The tests start from the default policy, as a framebuffer would, and add the sink.
PublishPolicy displayPort()
{
    PublishPolicy p = defaultPublishPolicy(Transport::DisplayPort);
    p.msaTimingParIgnored = true;
    p.dp = kSink;
    return p;
}

PublishPolicy hdmi(const DisplayInfo &info)
{
    PublishPolicy p = defaultPublishPolicy(Transport::Hdmi);
    p.hdmi = hdmiSink(info);
    return p;
}

std::unique_ptr<PublishedModes> publish(const DisplayInfo &info, const PublishPolicy &policy)
{
    auto list = std::make_unique<ModeList>();
    buildModeList(info, ModePolicy{0, 0}, list.get());
    auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(info, *list, policy, out.get());
    return out;
}

int count(const PublishedModes &p, ModeVariant v)
{
    int n = 0;
    for (uint16_t i = 0; i < p.count; i++)
        n += p.modes[i].variant == v;
    return n;
}

const PublishedMode *find(const PublishedModes &p, uint16_t h, uint32_t hz, ModeVariant v)
{
    for (uint16_t i = 0; i < p.count; i++)
        if (p.modes[i].timing.vActive == h && (p.modes[i].refreshMilliHz + 500) / 1000 == hz && p.modes[i].variant == v)
            return &p.modes[i];
    return nullptr;
}

// Every limit of the box is the smallest or largest value among the modes.
void checkBox(const PublishedModes &p)
{
    const auto smallest = [&](auto value) {
        auto v = value(p.modes[0]);
        for (uint16_t i = 1; i < p.count; i++)
            v = std::min(v, value(p.modes[i]));
        return v;
    };
    const auto largest = [&](auto value) {
        auto v = value(p.modes[0]);
        for (uint16_t i = 1; i < p.count; i++)
            v = std::max(v, value(p.modes[i]));
        return v;
    };
    using M = const PublishedMode &;
    const TimingLimits &l = p.limits;
    const auto clock = [](M m) { return m.timing.pixelClockHz; };
    const auto line = [](M m) { return lineRateHz(m.timing); };
    const auto hActive = [](M m) { return uint32_t{m.timing.hActive}; };
    const auto vActive = [](M m) { return uint32_t{m.timing.vActive}; };
    const auto hBlank = [](M m) { return uint32_t{m.timing.hBlank}; };
    const auto vBlank = [](M m) { return uint32_t{m.timing.vBlank}; };
    const auto hOffset = [](M m) { return uint32_t{m.timing.hFrontPorch}; };
    const auto vOffset = [](M m) { return uint32_t{m.timing.vFrontPorch}; };
    const auto hSync = [](M m) { return uint32_t{m.timing.hSyncWidth}; };
    const auto vSync = [](M m) { return uint32_t{m.timing.vSyncWidth}; };
    CHECK_EQ(l.minPixelClockHz, smallest(clock));
    CHECK_EQ(l.maxPixelClockHz, largest(clock));
    CHECK_EQ(l.maxRefreshHz, largest([](M m) { return (m.refreshMilliHz + 999) / 1000; }));
    CHECK_EQ(l.minLineRateHz, smallest(line));
    CHECK_EQ(l.maxLineRateHz, largest(line));
    CHECK_EQ(l.maxHTotal, largest([](M m) { return uint32_t{hTotal(m.timing)}; }));
    CHECK_EQ(l.maxVTotal, largest([](M m) { return vTotal(m.timing) + m.blankingExtension; }));
    CHECK_EQ(l.minHActive, smallest(hActive));
    CHECK_EQ(l.maxHActive, largest(hActive));
    CHECK_EQ(l.minVActive, smallest(vActive));
    CHECK_EQ(l.maxVActive, largest(vActive));
    CHECK_EQ(l.minHBlanking, smallest(hBlank));
    CHECK_EQ(l.maxHBlanking, largest(hBlank));
    CHECK_EQ(l.minVBlanking, smallest(vBlank));
    CHECK_EQ(l.maxVBlanking, largest([](M m) { return m.timing.vBlank + m.blankingExtension; }));
    CHECK_EQ(l.minHSyncOffset, smallest(hOffset));
    CHECK_EQ(l.maxHSyncOffset, largest(hOffset));
    CHECK_EQ(l.minVSyncOffset, smallest(vOffset));
    CHECK_EQ(l.maxVSyncOffset, largest(vOffset));
    CHECK_EQ(l.minHSyncWidth, smallest(hSync));
    CHECK_EQ(l.maxHSyncWidth, largest(hSync));
    CHECK_EQ(l.minVSyncWidth, smallest(vSync));
    CHECK_EQ(l.maxVSyncWidth, largest(vSync));
}

// Invariants that hold for every display.
void checkConsistent(const PublishedModes &p)
{
    CHECK(!p.truncated);
    std::set<uint32_t> ids;
    uint32_t slowestHz = ~0u;
    for (uint16_t i = 0; i < p.count; i++) {
        const PublishedMode &m = p.modes[i];
        CHECK(m.id != 0 && (m.id & 0xc0000000u) == 0); // 0 is the current mode, bit 30 an alias, bit 31 Apple's
        CHECK(ids.insert(m.id).second);
        const bool variable = m.variant == ModeVariant::Vrr || m.variant == ModeVariant::VrrHdr10;
        const bool hdr = m.variant == ModeVariant::Hdr10 || m.variant == ModeVariant::VrrHdr10;
        CHECK_EQ(m.blankingExtension != 0, variable);
        CHECK_EQ(m.bitsPerComponent, hdr ? 10 : 8);
        // Each variant copies a fixed mode, and each HDR10 twin has an SDR partner with the same blanking.
        bool base = false, partner = false, twin = m.variant != ModeVariant::VrrHdr10;
        for (uint16_t j = 0; j < p.count; j++) {
            const PublishedMode &o = p.modes[j];
            if (!sameTiming(o.timing, m.timing))
                continue;
            base = base || o.variant == ModeVariant::Fixed;
            partner = partner || o.variant == (variable ? ModeVariant::Vrr : ModeVariant::Fixed);
            twin = twin || o.variant == ModeVariant::Hdr10; // a link that can't carry HDR10 can't carry it variable either
        }
        CHECK(base);
        CHECK(partner);
        CHECK(twin);
        const ModeAttributes a = modeAttributes(m);
        CHECK_EQ(a.dynamicRange, hdr ? kIORangeDynamicRangeHDR10 : kIORangeDynamicRangeSDR);
        CHECK_EQ(a.dynamicRange & p.limits.dynamicRange, a.dynamicRange);
        CHECK_EQ(a.bitsPerComponent & p.limits.bitsPerComponent, a.bitsPerComponent);
        CHECK_EQ(a.colorimetry & p.limits.colorimetry, a.colorimetry);
        CHECK_EQ(a.pixelEncoding & p.limits.pixelEncoding, a.pixelEncoding);
        CHECK(m.timing.pixelClockHz >= p.limits.minPixelClockHz && m.timing.pixelClockHz <= p.limits.maxPixelClockHz);
        CHECK(vTotal(m.timing) + m.blankingExtension <= p.limits.maxVTotal);
        CHECK(p.limits.minRefreshHz * 1000 <= m.refreshMilliHz && m.refreshMilliHz <= p.limits.maxRefreshHz * 1000);
        // The box reaches down to the slowest frame of a variable mode, and not further than the slowest of all modes.
        const uint64_t frame = static_cast<uint64_t>(hTotal(m.timing)) * (vTotal(m.timing) + m.blankingExtension);
        const uint32_t slowest = static_cast<uint32_t>(m.timing.pixelClockHz / frame);
        slowestHz = std::min(slowestHz, std::min(slowest, m.refreshMilliHz / 1000));
    }
    if (p.count > 0) {
        CHECK_EQ(p.limits.minRefreshHz, slowestHz);
        checkBox(p);
    }
    CHECK_EQ((p.limits.syncFlags & kIORangeSupportsVRR) != 0, p.vrr);
    CHECK_EQ((p.limits.dynamicRange & kIORangeDynamicRangeHDR10) != 0, p.hdr10);
}

} // namespace

// The masks are Apple's: a changed header would change what we declare.
TEST(published_constants_match_the_sdk)
{
    PublishedMode m{};
    m.variant = ModeVariant::Fixed;
    CHECK_EQ(modeAttributes(m).pixelEncoding, kIORangePixelEncodingRGB444);
    CHECK_EQ(modeAttributes(m).bitsPerComponent, kIORangeBitsPerColorComponent8);
    CHECK_EQ(modeAttributes(m).colorimetry, kIORangeColorimetryNativeRGB);
    CHECK_EQ(modeAttributes(m).dynamicRange, kIORangeDynamicRangeSDR);
    m.variant = ModeVariant::VrrHdr10;
    CHECK_EQ(modeAttributes(m).bitsPerComponent, kIORangeBitsPerColorComponent10);
    CHECK_EQ(modeAttributes(m).colorimetry, kIORangeColorimetryBT2020);
    CHECK_EQ(modeAttributes(m).dynamicRange, kIORangeDynamicRangeHDR10);
    CHECK(static_cast<uint32_t>(kIODisplayModeIDReservedBase) == 0x80000000u);
}

TEST(published_displayport_reference)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto p = publish(*info, displayPort());
    checkConsistent(*p);
    CHECK(p->vrr);
    CHECK(p->hdr10);
    CHECK_EQ(p->modes[p->preferredIndex].timing.vActive, 1440);
    CHECK_EQ(p->modes[p->preferredIndex].variant == ModeVariant::Fixed, true);

    // 1440p240: every variant, DSC where Linux uses it.
    const PublishedMode *fixed = find(*p, 1440, 240, ModeVariant::Fixed);
    const PublishedMode *vrr = find(*p, 1440, 240, ModeVariant::Vrr);
    const PublishedMode *hdr = find(*p, 1440, 240, ModeVariant::Hdr10);
    const PublishedMode *both = find(*p, 1440, 240, ModeVariant::VrrHdr10);
    CHECK(fixed && vrr && hdr && both);
    if (!fixed || !vrr || !hdr || !both)
        return;
    CHECK(fixed->dsc && hdr->dsc);
    CHECK(sameTiming(fixed->timing, both->timing));
    CHECK_EQ(vrr->blankingExtension, verticalBlankingExtension(fixed->timing, 48));
    CHECK_EQ(both->blankingExtension, vrr->blankingExtension);
    // The slowest frame is not slower than the display's 48 Hz floor, and within a line of it.
    const uint64_t lines = vTotal(vrr->timing) + vrr->blankingExtension;
    CHECK(vrr->timing.pixelClockHz >= lines * hTotal(vrr->timing) * 48);
    CHECK(vrr->timing.pixelClockHz < (lines + 1) * hTotal(vrr->timing) * 48);

    // One variable mode per size; 60 Hz 1440p is not a second one.
    CHECK(find(*p, 1440, 120, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 1440, 120, ModeVariant::Vrr) == nullptr);
    CHECK(find(*p, 1440, 120, ModeVariant::Hdr10) != nullptr);
    CHECK_EQ(count(*p, ModeVariant::VrrHdr10), count(*p, ModeVariant::Vrr));
}

TEST(published_vrr_needs_every_condition)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    PublishPolicy policy = displayPort();
    policy.msaTimingParIgnored = false;
    auto p = publish(*info, policy);
    CHECK(!p->vrr);
    CHECK_EQ(count(*p, ModeVariant::Vrr) + count(*p, ModeVariant::VrrHdr10), 0);
    checkConsistent(*p);

    DisplayInfo copy = *info;
    copy.continuousFrequency = false;
    CHECK(!publish(copy, displayPort())->vrr);
    copy = *info;
    copy.interface = DigitalInterface::Undefined;
    CHECK(!publish(copy, displayPort())->vrr);

    // With the display's own 48 Hz floor the limits box reaches 48, with a 60 Hz floor it ends at the slowest fixed mode.
    p = publish(*info, displayPort());
    CHECK_EQ(p->limits.minRefreshHz, 48u);
    policy = displayPort();
    policy.vrrFloorHz = 60;
    CHECK_EQ(publish(*info, policy)->limits.minRefreshHz, 59u);

    // A floor raises the slowest rate; a floor at the top leaves nothing.
    policy = displayPort();
    policy.vrrFloorHz = 60;
    p = publish(*info, policy);
    const PublishedMode *vrr = find(*p, 1440, 240, ModeVariant::Vrr);
    CHECK(vrr != nullptr);
    if (vrr)
        CHECK_EQ(vrr->blankingExtension, verticalBlankingExtension(vrr->timing, 60));
    policy.vrrFloorHz = 240;
    CHECK(!publish(*info, policy)->vrr);

    // A range that ends below the fastest fixed mode: the fastest mode inside it varies, the faster one stays fixed.
    copy = *info;
    copy.displayId.dynamicRange.present = false;
    copy.amd.present = true;
    copy.amd.minRefreshHz = 48;
    copy.amd.maxRefreshHz = 144;
    p = publish(copy, displayPort());
    checkConsistent(*p);
    CHECK(find(*p, 1440, 240, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 1440, 240, ModeVariant::Vrr) == nullptr);
    CHECK(find(*p, 1440, 144, ModeVariant::Vrr) != nullptr);
}

// A mode that could vary by less than 10 Hz stays fixed. 800x600 at 60.3 Hz is such a mode for a 60 Hz floor.
TEST(published_vrr_needs_room_to_vary)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    PublishPolicy policy = displayPort();
    policy.vrrFloorHz = 60;
    const auto p = publish(*info, policy);
    checkConsistent(*p);
    CHECK(find(*p, 600, 60, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 600, 60, ModeVariant::Vrr) == nullptr);
    CHECK(find(*p, 1440, 240, ModeVariant::Vrr) != nullptr);

    // Exactly 10 Hz of room is enough, one millihertz less isn't. The base mode is the fastest of its size.
    ModeList list{};
    list.modes[0].timing = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true); // 60.000 Hz
    list.modes[0].refreshMilliHz = 60000;
    list.count = 1;
    const auto build = [&](uint16_t minHz) {
        auto copy = std::make_unique<DisplayInfo>(*info);
        copy->displayId.dynamicRange.present = false;
        copy->amd.present = true;
        copy->amd.freeSync = true;
        copy->amd.minRefreshHz = minHz;
        copy->amd.maxRefreshHz = 240;
        auto out = std::make_unique<PublishedModes>();
        buildPublishedModes(*copy, list, displayPort(), out.get());
        return out;
    };
    CHECK(build(50)->vrr);
    CHECK(!build(51)->vrr);
    list.modes[0].refreshMilliHz = 59999;
    CHECK(!build(50)->vrr);
}

// Interlaced and YCbCr-4:2:0-only modes are never offered.
TEST(published_skips_interlaced_and_420_only)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    ModeList list{};
    const Timing good = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    list.modes[0] = {good, 60000, 0, 0, 0};
    list.modes[1] = {good, 60000, 0, 0, 0};
    list.modes[1].timing.interlaced = true;
    list.modes[2] = {good, 60000, 0, kTimingYcbcr420Only, 0};
    list.modes[2].timing.pixelClockHz += 1000000; // a different timing
    list.count = 3;
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, list, displayPort(), out.get());
    CHECK_EQ(count(*out, ModeVariant::Fixed), 1);
}

// HDR10 needs 10 bpc on the display as well, and VRR only exists on DisplayPort.
TEST(published_conditions_are_all_checked)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    DisplayInfo copy = *info;
    CHECK(publish(copy, displayPort())->hdr10);
    copy.bitsPerColor = 8;
    CHECK(!publish(copy, displayPort())->hdr10);

    copy = *info;
    const auto hdmiOut = publish(copy, [&] {
        PublishPolicy p = hdmi(*info);
        p.msaTimingParIgnored = true; // meaningless on HDMI, but must not open a path to VRR
        return p;
    }());
    CHECK(!hdmiOut->vrr); // interface is DisplayPort in this EDID, so only the transport says no
    CHECK_EQ(hdmiOut->limits.syncFlags & kIORangeSupportsVRR, 0);
}

TEST(published_ids_probe_and_wrap)
{
    auto p = std::make_unique<PublishedModes>();
    CHECK_EQ(freePublishedModeId(*p, 5), 5u); // nothing listed yet
    p->count = 3;
    p->modes[0].id = 5;
    p->modes[1].id = 6;
    p->modes[2].id = 0x3fffffff;
    CHECK_EQ(freePublishedModeId(*p, 5), 7u);          // the next free one after a run
    CHECK_EQ(freePublishedModeId(*p, 4), 4u);
    CHECK_EQ(freePublishedModeId(*p, 0x3fffffff), 1u); // wraps to 1, not 0 and not into the alias range
    p->modes[1].id = 0x3ffffffe;
    CHECK_EQ(freePublishedModeId(*p, 0x3ffffffd), 0x3ffffffdu);
    p->modes[2].id = 4;
    CHECK_EQ(freePublishedModeId(*p, 0x3ffffffe), 0x3fffffffu); // the last ID is usable
    p->modes[1].id = 6;
    p->modes[2].id = 0x3fffffff;
    p->modes[0].id = 1;
    CHECK_EQ(freePublishedModeId(*p, 0x3fffffff), 2u);
    // A caller's mistake can't produce an ID that IOGraphics or the framebuffer would misread.
    CHECK_EQ(freePublishedModeId(*p, 0), 2u); // 0 becomes 1, which is taken
    CHECK_EQ(freePublishedModeId(*p, 0x40000000), 2u);
    CHECK_EQ(freePublishedModeId(*p, 0x40000009), 9u);
    CHECK_EQ(freePublishedModeId(*p, 0x80000009), 9u);
    CHECK_EQ(freePublishedModeId(*p, 0xffffffff), 2u);
    p->count = 0;
    CHECK_EQ(freePublishedModeId(*p, 0), 1u);
    CHECK_EQ(freePublishedModeId(*p, 0xffffffff), 0x3fffffffu);
}

// IOGraphics treats an ID with bit 30 as an alias and doesn't call the driver (issue #28).
TEST(published_ids_stay_out_of_the_reserved_ranges)
{
    Timing t = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    unsigned upper = 0;
    for (unsigned i = 0; i < 4096; i++) {
        t.pixelClockHz += 1000;
        const uint32_t id = publishedModeId(t, ModeVariant::Fixed);
        CHECK(id != 0 && id <= 0x3fffffffu);
        upper += id > 0x1fffffffu ? 1 : 0;
    }
    CHECK(upper > 1500 && upper < 2600); // and they use the range they have
    CHECK_EQ(kMaxPublishedModeId, 0x3fffffffu);
}

// A changed hash renumbers every mode a user has chosen. Two modes that hash alike get different IDs.
TEST(published_id_is_frozen_and_depends_on_every_field)
{
    const Timing t = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    const uint32_t id = publishedModeId(t, ModeVariant::Fixed);
    CHECK_EQ(id, 764892999u); // FNV-1a of the fields, 30 bits; computed separately
    const auto differs = [&](auto change) {
        Timing other = t;
        change(other);
        return publishedModeId(other, ModeVariant::Fixed) != id;
    };
    CHECK(differs([](Timing &o) { o.pixelClockHz++; }));
    CHECK(differs([](Timing &o) { o.hActive++; }));
    CHECK(differs([](Timing &o) { o.hFrontPorch++; }));
    CHECK(differs([](Timing &o) { o.hSyncWidth++; }));
    CHECK(differs([](Timing &o) { o.hBlank++; }));
    CHECK(differs([](Timing &o) { o.vActive++; }));
    CHECK(differs([](Timing &o) { o.vFrontPorch++; }));
    CHECK(differs([](Timing &o) { o.vSyncWidth++; }));
    CHECK(differs([](Timing &o) { o.vBlank++; }));
    CHECK(differs([](Timing &o) { o.hSyncPositive = !o.hSyncPositive; }));
    CHECK(differs([](Timing &o) { o.vSyncPositive = !o.vSyncPositive; }));
    CHECK(differs([](Timing &o) { o.interlaced = !o.interlaced; }));

    const auto info = parse(synthetic::referenceDisplayPort());
    const auto list = std::make_unique<ModeList>();
    list->modes[0] = list->modes[1] = {t, 60000, 0, 0, 0};
    list->count = 2;
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, *list, displayPort(), out.get());
    CHECK_EQ(count(*out, ModeVariant::Fixed), 2);
    CHECK_EQ(out->modes[0].id, id);
    CHECK_EQ(out->modes[1].id, id + 1);
}

// Every field of the limits reaches its own member. Distinct numbers show swaps.
TEST(apple_range_fields_map_one_to_one)
{
    TimingLimits l{};
    l.minPixelClockHz = 1001; l.maxPixelClockHz = 1002;
    l.minRefreshHz = 1003; l.maxRefreshHz = 1004;
    l.minLineRateHz = 1005; l.maxLineRateHz = 1006;
    l.maxHTotal = 1007; l.maxVTotal = 1008;
    l.minHActive = 1009; l.maxHActive = 1010; l.minVActive = 1011; l.maxVActive = 1012;
    l.minHBlanking = 1013; l.maxHBlanking = 1014; l.minVBlanking = 1015; l.maxVBlanking = 1016;
    l.minHSyncOffset = 1017; l.maxHSyncOffset = 1018; l.minHSyncWidth = 1019; l.maxHSyncWidth = 1020;
    l.minVSyncOffset = 1021; l.maxVSyncOffset = 1022; l.minVSyncWidth = 1023; l.maxVSyncWidth = 1024;
    l.syncFlags = 21; l.pixelEncoding = 22; l.bitsPerComponent = 23; l.colorimetry = 24; l.dynamicRange = 25;
    IODisplayTimingRangeV2 r;
    memset(&r, 0xff, sizeof(r)); // must be cleared first
    fillTimingRange(l, &r);
    CHECK_EQ(r.version, kIOTimingRangeV2);
    CHECK_EQ(r.minPixelClock, 1001u); CHECK_EQ(r.maxPixelClock, 1002u);
    CHECK_EQ(r.minFrameRate, 1003u); CHECK_EQ(r.maxFrameRate, 1004u);
    CHECK_EQ(r.minLineRate, 1005u); CHECK_EQ(r.maxLineRate, 1006u);
    CHECK_EQ(r.maxHorizontalTotal, 1007u); CHECK_EQ(r.maxVerticalTotal, 1008u);
    CHECK_EQ(r.minHorizontalActiveClocks, 1009u); CHECK_EQ(r.maxHorizontalActiveClocks, 1010u);
    CHECK_EQ(r.minVerticalActiveClocks, 1011u); CHECK_EQ(r.maxVerticalActiveClocks, 1012u);
    CHECK_EQ(r.minHorizontalBlankingClocks, 1013u); CHECK_EQ(r.maxHorizontalBlankingClocks, 1014u);
    CHECK_EQ(r.minVerticalBlankingClocks, 1015u); CHECK_EQ(r.maxVerticalBlankingClocks, 1016u);
    CHECK_EQ(r.minHorizontalSyncOffsetClocks, 1017u); CHECK_EQ(r.maxHorizontalSyncOffsetClocks, 1018u);
    CHECK_EQ(r.minHorizontalPulseWidthClocks, 1019u); CHECK_EQ(r.maxHorizontalPulseWidthClocks, 1020u);
    CHECK_EQ(r.minVerticalSyncOffsetClocks, 1021u); CHECK_EQ(r.maxVerticalSyncOffsetClocks, 1022u);
    CHECK_EQ(r.minVerticalPulseWidthClocks, 1023u); CHECK_EQ(r.maxVerticalPulseWidthClocks, 1024u);
    CHECK_EQ(r.supportedSyncFlags, 21u); CHECK_EQ(r.supportedPixelEncoding, 22u);
    CHECK_EQ(r.supportedBitsPerColorComponent, 23u); CHECK_EQ(r.supportedColorimetryModes, 24u);
    CHECK_EQ(r.supportedDynamicRangeModes, 25u);
    CHECK_EQ(r.maxNumLinks, 1u);
    CHECK_EQ(r.maxLink0PixelClock, 0u); // not a limit of ours
    CHECK_EQ(r.minLink0PixelClock, 0u);

    IODetailedTimingInformationV2 d;
    memset(&d, 0xff, sizeof(d));
    PublishedMode m{};
    m.timing = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    fillDetailedTiming(m, &d);
    CHECK_EQ(d.signalLevels, 0u); // a field the code never sets
    CHECK_EQ(d.horizontalBorderLeft, 0u);
    CHECK_EQ(d.verticalBorderBottom, 0u);
}

TEST(published_hdr_needs_display_and_link)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    DisplayInfo copy = *info;
    copy.hdr.present = false;
    auto p = publish(copy, displayPort());
    CHECK(!p->hdr10);
    CHECK_EQ(p->limits.dynamicRange, kIORangeDynamicRangeSDR);
    CHECK_EQ(p->limits.bitsPerComponent, kIORangeBitsPerColorComponent8);
    checkConsistent(*p);

    // A link that carries 1440p120 at 8 bpc but not at 10: the mode stays, its twin goes.
    PublishPolicy narrow = displayPort();
    narrow.dp = {DpRate::Hbr2, 4, false, false, 0, 0, 0, 0};
    p = publish(*info, narrow);
    checkConsistent(*p);
    CHECK(find(*p, 1440, 240, ModeVariant::Fixed) == nullptr);
    CHECK(find(*p, 1440, 144, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 1440, 144, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*p, 1440, 144, ModeVariant::Vrr) != nullptr);
    CHECK(find(*p, 1440, 144, ModeVariant::VrrHdr10) == nullptr);
    CHECK(find(*p, 1440, 120, ModeVariant::Hdr10) != nullptr);

    // The same link with DSC: 1440p144 fits uncompressed at 8 bpc, its twins are compressed.
    narrow.dp = {DpRate::Hbr2, 4, true, true, 0x3b, 340, 2560, 12};
    p = publish(*info, narrow);
    checkConsistent(*p);
    const PublishedMode *sdr = find(*p, 1440, 144, ModeVariant::Fixed), *hdr = find(*p, 1440, 144, ModeVariant::Hdr10);
    CHECK(sdr && hdr);
    if (!sdr || !hdr)
        return;
    CHECK(!sdr->dsc && sdr->dscSlices == 0 && sdr->dscBppX16 == 0);
    const DpLinkPlan plan = planDpLink(narrow.dp, hdr->timing, 10);
    CHECK(plan.ok && plan.dsc && plan.dscSlices != 0 && plan.dscBppX16 != 0);
    CHECK(hdr->dsc);
    CHECK_EQ(hdr->dscSlices, plan.dscSlices);
    CHECK_EQ(hdr->dscBppX16, plan.dscBppX16);
    const PublishedMode *fast = find(*p, 1440, 240, ModeVariant::Vrr), *both = find(*p, 1440, 240, ModeVariant::VrrHdr10);
    CHECK(fast && both);
    if (!fast || !both)
        return;
    const DpLinkPlan at8 = planDpLink(narrow.dp, fast->timing, 8), at10 = planDpLink(narrow.dp, fast->timing, 10);
    CHECK(fast->dsc && both->dsc);
    CHECK_EQ(fast->dscSlices, at8.dscSlices);
    CHECK_EQ(fast->dscBppX16, at8.dscBppX16);
    CHECK_EQ(both->dscSlices, at10.dscSlices);
    CHECK_EQ(both->dscBppX16, at10.dscBppX16);
}

// The variable twins take the link state of their own depth.
TEST(published_variable_twins_keep_their_link_state)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    auto list = std::make_unique<ModeList>();
    const auto all = std::make_unique<ModeList>();
    buildModeList(*info, ModePolicy{0, 0}, all.get());
    for (uint16_t i = 0; i < all->count; i++)
        if (all->modes[i].timing.vActive == 1440 && (all->modes[i].refreshMilliHz + 500) / 1000 == 144)
            list->modes[list->count++] = all->modes[i];
    CHECK_EQ(list->count, 1);
    PublishPolicy policy = displayPort();
    policy.dp = {DpRate::Hbr2, 4, true, true, 0x3b, 340, 2560, 12};
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, *list, policy, out.get());
    const PublishedMode *vrr = find(*out, 1440, 144, ModeVariant::Vrr), *both = find(*out, 1440, 144, ModeVariant::VrrHdr10);
    CHECK(vrr && both);
    if (!vrr || !both)
        return;
    CHECK(!vrr->dsc && both->dsc);
    CHECK_EQ(both->dscSlices, planDpLink(policy.dp, both->timing, 10).dscSlices);
}

TEST(published_skips_empty_timings)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const Timing good = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    const auto list = std::make_unique<ModeList>();
    for (int i = 0; i < 3; i++)
        list->modes[i] = {good, 60000, 0, 0, 0};
    list->modes[0].timing.hActive = list->modes[0].timing.hBlank = 0;
    list->modes[1].timing.vActive = list->modes[1].timing.vBlank = 0;
    list->count = 3;
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, *list, displayPort(), out.get());
    checkConsistent(*out);
    CHECK_EQ(count(*out, ModeVariant::Fixed), 1);
}

// The preferred mode keeps its place when a mode before it isn't offered, and a cut list stays marked.
TEST(published_preferred_and_truncated)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto list = std::make_unique<ModeList>();
    for (uint16_t i = 0; i < 4; i++)
        list->modes[i] = {synthetic::timing(148500u + 1000u * i, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true),
                          60000u + 404u * i, 0, 0, 0};
    list->modes[0].timing.interlaced = true;
    list->count = 4;
    list->preferredIndex = 2;
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, *list, displayPort(), out.get());
    CHECK_EQ(out->preferredIndex, 1);
    CHECK(sameTiming(out->modes[out->preferredIndex].timing, list->modes[2].timing));
    CHECK(!out->truncated);
    list->truncated = true;
    buildPublishedModes(*info, *list, displayPort(), out.get());
    CHECK(out->truncated);
}

// One variable mode per size: of equally fast ones the first, and width counts as well as height.
TEST(published_variable_base_rules)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto list = std::make_unique<ModeList>();
    const Timing a = synthetic::timing(297000, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true); // 120 Hz
    const Timing b = synthetic::timing(297000, 1920, 48, 44, 2200, 1080, 4, 5, 1125, true, true); // the same rate
    const Timing c = synthetic::timing(148500, 1280, 88, 44, 2200, 1080, 4, 5, 1125, true, true); // narrower and slower
    list->modes[0] = {a, 120000, 0, 0, 0};
    list->modes[1] = {b, 120000, 0, 0, 0};
    list->modes[2] = {c, 60000, 0, 0, 0};
    list->count = 3;
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, *list, displayPort(), out.get());
    checkConsistent(*out);
    CHECK_EQ(count(*out, ModeVariant::Vrr), 2);
    bool first = false, narrow = false;
    for (uint16_t i = 0; i < out->count; i++)
        if (out->modes[i].variant == ModeVariant::Vrr) {
            first = first || sameTiming(out->modes[i].timing, a);
            narrow = narrow || sameTiming(out->modes[i].timing, c);
        }
    CHECK(first && narrow);
}

// What the display can do decides the declared color spaces.
TEST(published_colorimetry)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto declared = [&](bool hdr, uint16_t colorimetry) {
        auto copy = std::make_unique<DisplayInfo>(*info);
        copy->hdr.present = hdr;
        copy->colorimetry = colorimetry;
        return publish(*copy, displayPort())->limits.colorimetry;
    };
    const int always = kIORangeColorimetryNativeRGB | kIORangeColorimetrysRGB;
    CHECK_EQ(declared(false, 0), always);
    CHECK_EQ(declared(false, kColorDciP3), always | kIORangeColorimetryDCIP3);
    CHECK_EQ(declared(false, kColorBt2020Rgb), always); // without HDR10 twins BT.2020 isn't offered
    CHECK_EQ(declared(true, kColorBt2020Rgb), always | kIORangeColorimetryBT2020);
    CHECK_EQ(declared(true, kColorBt2020Rgb | kColorDciP3), always | kIORangeColorimetryBT2020 | kIORangeColorimetryDCIP3);
}

// The mode list is sorted, so the smallest mode is usually the last one. The box must not depend on that.
TEST(published_box_holds_for_any_order)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto list = std::make_unique<ModeList>();
    buildModeList(*info, ModePolicy{0, 0}, list.get());
    std::reverse(list->modes, list->modes + list->count);
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*info, *list, displayPort(), out.get());
    CHECK(out->count > 4);
    checkConsistent(*out);
}

// The HDMI HDR rate ceiling includes its own rate.
TEST(published_hdmi_hdr_ceiling_is_inclusive)
{
    const auto info = parse(synthetic::referenceHdmi());
    const auto list = std::make_unique<ModeList>();
    list->modes[0] = {synthetic::timing(297000, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true), 120000, 0, 0, 0};
    list->count = 1;
    const auto twins = [&](uint16_t maxHz) {
        PublishPolicy policy = hdmi(*info);
        policy.hdmiHdrMaxHz = maxHz;
        const auto out = std::make_unique<PublishedModes>();
        buildPublishedModes(*info, *list, policy, out.get());
        return count(*out, ModeVariant::Hdr10);
    };
    CHECK_EQ(twins(120), 1);
    CHECK_EQ(twins(119), 0);
}

// The defaults are the owner's choices (#43): the display's own VRR floor; HDMI HDR10 twins up to 120 Hz and FRL 6G x3.
// Each part pins its value from both sides, so any change of a default fails it.
TEST(published_defaults_are_the_owners_choices)
{
    // VRR floor: the reference panel declares 48 Hz, and the default keeps it.
    const auto dpInfo = parse(synthetic::referenceDisplayPort());
    PublishPolicy dp = defaultPublishPolicy(Transport::DisplayPort);
    dp.msaTimingParIgnored = true;
    dp.dp = kSink;
    const auto p = publish(*dpInfo, dp);
    CHECK(p->vrr);
    CHECK_EQ(p->limits.minRefreshHz, 48u);
    // A display that declares a lower minimum keeps it: the default is the display's floor, not a fixed 48.
    DisplayInfo lower = *dpInfo;
    lower.displayId.dynamicRange.present = false;
    lower.amd.present = true;
    lower.amd.freeSync = true;
    lower.amd.minRefreshHz = 40;
    lower.amd.maxRefreshHz = 240;
    CHECK_EQ(publish(lower, dp)->limits.minRefreshHz, 40u);

    // HDMI rate ceiling, with modes the FRL ceiling doesn't stop (TMDS at 10 bpc): 1080p120 gets its HDR10 twin, 720p121
    // and 720p240 don't.
    const auto hdInfo = parse(synthetic::referenceHdmi());
    PublishPolicy hd = defaultPublishPolicy(Transport::Hdmi);
    hd.hdmi = hdmiSink(*hdInfo);
    const auto list = std::make_unique<ModeList>();
    list->modes[0] = {synthetic::timing(297000, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true), 120000, 0, 0, 0};
    list->modes[1] = {synthetic::timing(297000, 1280, 110, 40, 1650, 720, 5, 5, 750, true, true), 240000, 0, 0, 0};
    list->modes[2] = {synthetic::timing(149738, 1280, 110, 40, 1650, 720, 5, 5, 750, true, true), 121000, 0, 0, 0};
    list->count = 3;
    const auto out = std::make_unique<PublishedModes>();
    buildPublishedModes(*hdInfo, *list, hd, out.get());
    CHECK(find(*out, 1080, 120, ModeVariant::Fixed) != nullptr);
    CHECK(find(*out, 720, 121, ModeVariant::Fixed) != nullptr);
    CHECK(find(*out, 720, 240, ModeVariant::Fixed) != nullptr); // the link carries them
    CHECK(find(*out, 1080, 120, ModeVariant::Hdr10) != nullptr);
    CHECK(find(*out, 720, 121, ModeVariant::Hdr10) == nullptr); // above 120 Hz
    CHECK(find(*out, 720, 240, ModeVariant::Hdr10) == nullptr);

    // HDMI FRL ceiling: 1440p120 HDR needs 6G x3 and is offered; 2160p60 HDR needs 6G x4 and 2160p120 HDR 10G x4, and
    // neither is.
    const auto ref = publish(*hdInfo, hd);
    CHECK(find(*ref, 1440, 120, ModeVariant::Hdr10) != nullptr);
    CHECK(find(*ref, 2160, 60, ModeVariant::Fixed) != nullptr);
    CHECK(find(*ref, 2160, 60, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*ref, 2160, 120, ModeVariant::Fixed) != nullptr);
    CHECK(find(*ref, 2160, 120, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*ref, 1440, 240, ModeVariant::Hdr10) == nullptr);
}

TEST(published_hdmi_reference)
{
    const auto info = parse(synthetic::referenceHdmi());
    const auto p = publish(*info, hdmi(*info));
    checkConsistent(*p);
    CHECK(!p->vrr); // CoreDisplay keeps HDMI VRR off
    CHECK(p->hdr10);
    CHECK(find(*p, 1440, 120, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 1440, 240, ModeVariant::Fixed) != nullptr); // FRL 8G x4
    CHECK(find(*p, 2160, 120, ModeVariant::Fixed) != nullptr); // FRL 8G x4
    CHECK(find(*p, 1440, 120, ModeVariant::Hdr10) != nullptr); // FRL 6G x3
    CHECK(find(*p, 1440, 60, ModeVariant::Hdr10) != nullptr);
    CHECK(find(*p, 1080, 120, ModeVariant::Hdr10) != nullptr);
    CHECK(find(*p, 1440, 240, ModeVariant::Hdr10) == nullptr); // above the HDR ceiling

    // The caller lowers the FRL limit to what the cable carries: 4K120 HDR needs 10G x4, 4K120 SDR 8G x4.
    PublishPolicy cable = hdmi(*info);
    CHECK(find(*p, 2160, 120, ModeVariant::Hdr10) == nullptr); // 10G x4 is above the 6G x3 ceiling for HDR
    cable.hdmiHdrMaxFrl = FrlRate::R10x4;
    CHECK(find(*publish(*info, cable), 2160, 120, ModeVariant::Hdr10) != nullptr); // only the ceiling kept it out
    cable.hdmiHdrMaxFrl = FrlRate::R8x4;
    CHECK(find(*publish(*info, cable), 2160, 120, ModeVariant::Hdr10) == nullptr);
    cable.hdmiHdrMaxFrl = FrlRate::None;
    const auto onlyTmds = publish(*info, cable);
    CHECK(find(*onlyTmds, 1440, 120, ModeVariant::Hdr10) == nullptr); // needs 6G x3
    CHECK(find(*onlyTmds, 1440, 60, ModeVariant::Hdr10) != nullptr);  // TMDS
    CHECK(find(*onlyTmds, 1440, 120, ModeVariant::Fixed) != nullptr); // the ceiling is for HDR only
    cable = hdmi(*info);
    cable.hdmi.maxFrl = FrlRate::R8x4;
    auto c = publish(*info, cable);
    CHECK(find(*c, 2160, 120, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*c, 2160, 120, ModeVariant::Fixed) != nullptr);

    // Without FRL the TMDS modes remain: 1440p120 at 10 bpc is 622 Mcsc, 1440p120 at 8 bpc is 498.
    cable.hdmi.maxFrl = FrlRate::None;
    c = publish(*info, cable);
    CHECK(c->limits.maxPixelClockHz <= 600000000u);
    CHECK(find(*c, 1440, 120, ModeVariant::Fixed) != nullptr);
    CHECK(find(*c, 1440, 120, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*c, 1440, 240, ModeVariant::Fixed) == nullptr);

    // Scrambling and FRL need SCDC: without it only modes up to 340 Mcsc remain.
    PublishPolicy noScdc = hdmi(*info);
    noScdc.hdmi.scdc = false;
    CHECK(publish(*info, noScdc)->limits.maxPixelClockHz <= 340000000u);

    // The HDR ceiling is a policy, and only for HDR.
    PublishPolicy sixty = hdmi(*info);
    sixty.hdmiHdrMaxHz = 60;
    const auto low = publish(*info, sixty);
    CHECK(find(*low, 1080, 120, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*low, 1080, 120, ModeVariant::Fixed) != nullptr);
}

TEST(published_ids_are_stable_and_distinct)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    const auto a = publish(*info, displayPort()), b = publish(*info, displayPort());
    CHECK_EQ(a->count, b->count);
    for (uint16_t i = 0; i < a->count; i++)
        CHECK_EQ(a->modes[i].id, b->modes[i].id);
    // The ID belongs to the mode, not to what else is offered.
    PublishPolicy other = displayPort();
    other.msaTimingParIgnored = false;
    const auto c = publish(*info, other);
    for (uint16_t i = 0; i < c->count; i++) {
        bool found = false;
        for (uint16_t j = 0; j < a->count; j++)
            found = found || (a->modes[j].id == c->modes[i].id && sameTiming(a->modes[j].timing, c->modes[i].timing));
        CHECK(found);
    }
    Timing t = a->modes[0].timing;
    const uint32_t id = publishedModeId(t, ModeVariant::Fixed);
    CHECK(id != publishedModeId(t, ModeVariant::Vrr));
    t.vBlank++;
    CHECK(id != publishedModeId(t, ModeVariant::Fixed));
}

// Each published ID is its timing's and variant's own (no probing in the reference lists), so a mode has the same ID on
// DisplayPort and HDMI. CoreDisplay restores a saved mode by its ID first (INTERFACES.md, "Mode IDs in user space").
TEST(published_ids_are_the_modes_own)
{
    const auto dpInfo = parse(synthetic::referenceDisplayPort());
    const auto hdmiInfo = parse(synthetic::referenceHdmi());
    const auto dp = publish(*dpInfo, displayPort());
    const auto hd = publish(*hdmiInfo, hdmi(*hdmiInfo));
    for (const PublishedModes *list : {dp.get(), hd.get()})
        for (uint16_t i = 0; i < list->count; i++)
            CHECK_EQ(list->modes[i].id, publishedModeId(list->modes[i].timing, list->modes[i].variant));
    int shared = 0;
    for (uint16_t i = 0; i < dp->count; i++)
        for (uint16_t j = 0; j < hd->count; j++)
            if (dp->modes[i].variant == hd->modes[j].variant && sameTiming(dp->modes[i].timing, hd->modes[j].timing)) {
                CHECK_EQ(dp->modes[i].id, hd->modes[j].id);
                shared++;
            }
    CHECK(shared > 0);
}

// The offsets are the ones CoreDisplay reads on 25G241 (RB-0007 section 3).
TEST(apple_structures)
{
    CHECK_EQ(offsetof(IODetailedTimingInformationV2, verticalBlankingExtension), 0x84u);
    CHECK_EQ(offsetof(IODetailedTimingInformationV2, dynamicRange), 0x8eu);
    CHECK_EQ(offsetof(IODisplayTimingRangeV2, supportedSyncFlags), 0x34u);
    CHECK_EQ(offsetof(IODisplayTimingRangeV2, supportedDynamicRangeModes), 0xeau);

    const auto info = parse(synthetic::referenceDisplayPort());
    const auto p = publish(*info, displayPort());
    const PublishedMode *both = find(*p, 1440, 240, ModeVariant::VrrHdr10);
    const PublishedMode *fixed = find(*p, 1440, 240, ModeVariant::Fixed);
    CHECK(both && fixed);
    if (!both || !fixed)
        return;
    IODetailedTimingInformationV2 d;
    fillDetailedTiming(*both, &d);
    CHECK_EQ(d.pixelClock, 1056750000u);
    CHECK_EQ(d.minPixelClock, d.pixelClock);
    CHECK_EQ(d.maxPixelClock, d.pixelClock);
    CHECK_EQ(d.pixelEncoding, kIOPixelEncodingRGB444);
    CHECK_EQ(d.horizontalActive, 2560u);
    CHECK_EQ(d.horizontalActive + d.horizontalBlanking, 2720u);
    CHECK_EQ(d.horizontalSyncOffset, 48u);
    CHECK_EQ(d.horizontalSyncPulseWidth, 32u);
    CHECK_EQ(d.horizontalSyncConfig, kIOSyncPositivePolarity);
    CHECK_EQ(d.verticalActive, 1440u);
    CHECK_EQ(d.verticalActive + d.verticalBlanking, 1619u);
    CHECK_EQ(d.verticalSyncOffset, 3u);
    CHECK_EQ(d.verticalSyncPulseWidth, 5u);
    CHECK_EQ(d.verticalSyncConfig, 0u);
    CHECK_EQ(d.signalConfig, kIODigitalSignal);
    CHECK_EQ(d.numLinks, 1u);
    CHECK_EQ(d.verticalBlankingExtension, both->blankingExtension);
    CHECK_EQ(d.dynamicRange, kIODynamicRangeHDR10);
    CHECK_EQ(d.colorimetry, kIOColorimetryBT2020);
    CHECK_EQ(d.bitsPerColorComponent, kIOBitsPerColorComponent10);
    fillDetailedTiming(*fixed, &d);
    CHECK_EQ(d.verticalBlankingExtension, 0u);
    CHECK_EQ(d.dynamicRange, kIODynamicRangeSDR);

    IODisplayTimingRangeV2 r;
    fillTimingRange(p->limits, &r);
    CHECK_EQ(r.version, kIOTimingRangeV2);
    CHECK_EQ(r.maxPixelClock, 1056750000u);
    CHECK_EQ(r.maxFrameRate, 240u);
    CHECK_EQ(r.supportedSyncFlags, kIORangeSupportsSeparateSyncs | kIORangeSupportsVRR);
    CHECK_EQ(r.supportedDynamicRangeModes, kIORangeDynamicRangeSDR | kIORangeDynamicRangeHDR10);
    CHECK(r.maxVerticalTotal >= 1619 + both->blankingExtension);
    CHECK(r.maxVerticalBlankingClocks >= 179 + both->blankingExtension);
    CHECK_EQ(r.maxHorizontalActiveClocks, 2560u);
    for (const int size : {int{r.charSizeHorizontalActive}, int{r.charSizeHorizontalBlanking},
                           int{r.charSizeHorizontalSyncOffset}, int{r.charSizeHorizontalSyncPulse},
                           int{r.charSizeVerticalActive}, int{r.charSizeVerticalBlanking},
                           int{r.charSizeVerticalSyncOffset}, int{r.charSizeVerticalSyncPulse},
                           int{r.charSizeHorizontalTotal}, int{r.charSizeVerticalTotal}})
        CHECK_EQ(size, 1);
}

TEST(published_empty_list)
{
    const auto info = parse(synthetic::referenceDisplayPort());
    PublishPolicy none = displayPort();
    none.dp = {DpRate::Rbr, 0, false, false, 0, 0, 0, 0};
    const auto p = publish(*info, none);
    CHECK_EQ(p->count, 0);
    CHECK(!p->vrr && !p->hdr10);
    CHECK_EQ(p->limits.maxPixelClockHz, 0u);
    CHECK_EQ(p->limits.minPixelClockHz, 0u); // not left at the start value of the minimum search
    CHECK_EQ(p->limits.minRefreshHz, 0u);
    CHECK_EQ(p->limits.minHActive, 0u);
    CHECK_EQ(p->limits.minVSyncWidth, 0u);
}

TEST(ground_truth_published_modes)
{
    const char *dir = std::getenv("RYZENTOSH_BRIDGE_DIR");
    if (!dir || !*dir) {
        recordSkip("RYZENTOSH_BRIDGE_DIR is not set");
        return;
    }
    const std::string root = dir;
    const auto dp = capture::readFile(root + "/A-dgpu-dp/edid.bin"), tmds = capture::readFile(root + "/B-dgpu-hdmi/edid.bin");
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(dp.data(), dp.size(), 0, info.get()) == EdidError::None);
    auto p = publish(*info, displayPort());
    checkConsistent(*p);
    CHECK_EQ(count(*p, ModeVariant::Fixed), 11);
    CHECK_EQ(count(*p, ModeVariant::Hdr10), 11);
    CHECK_EQ(count(*p, ModeVariant::Vrr), 6);
    CHECK_EQ(count(*p, ModeVariant::VrrHdr10), 6);
    CHECK(p->vrr && p->hdr10);
    for (const ModeVariant v : {ModeVariant::Fixed, ModeVariant::Vrr, ModeVariant::Hdr10, ModeVariant::VrrHdr10})
        CHECK(find(*p, 1440, 240, v) != nullptr);
    CHECK_EQ(p->modes[p->preferredIndex].refreshMilliHz, 239970u);
    // With the 60 Hz floor of the product, modes within 10 Hz of it no longer vary.
    PublishPolicy sixty = displayPort();
    sixty.vrrFloorHz = 60;
    p = publish(*info, sixty);
    checkConsistent(*p);
    CHECK_EQ(count(*p, ModeVariant::Vrr), 3); // 1440p240, 1080p120, 1280x1024@75
    CHECK_EQ(count(*p, ModeVariant::VrrHdr10), 3);
    CHECK(find(*p, 1440, 240, ModeVariant::Vrr) && find(*p, 1080, 120, ModeVariant::Vrr) && find(*p, 1024, 75, ModeVariant::Vrr));

    CHECK(parseEdid(tmds.data(), tmds.size(), 0, info.get()) == EdidError::None);
    p = publish(*info, hdmi(*info));
    checkConsistent(*p);
    CHECK_EQ(count(*p, ModeVariant::Fixed), 30);
    CHECK_EQ(count(*p, ModeVariant::Hdr10), 23); // 144 and 240 Hz exceed the HDR rate ceiling, 4K above 6G x3 the FRL one
    CHECK(!p->vrr && p->hdr10);
    CHECK(find(*p, 1440, 240, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 1440, 240, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*p, 1440, 120, ModeVariant::Fixed) != nullptr);

    // The motherboard HDMI port sees the same monitor and offers the same modes.
    const auto igpu = capture::readFile(root + "/C-igpu-hdmi/edid.bin");
    CHECK(parseEdid(igpu.data(), igpu.size(), 0, info.get()) == EdidError::None);
    const auto q = publish(*info, hdmi(*info));
    CHECK_EQ(q->count, p->count);
    for (uint16_t i = 0; i < q->count; i++)
        CHECK_EQ(q->modes[i].id, p->modes[i].id);
}
