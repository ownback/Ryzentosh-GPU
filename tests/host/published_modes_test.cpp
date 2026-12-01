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

#include <cstddef>
#include <cstdlib>
#include <memory>
#include <set>

using namespace rgpu;

namespace {

constexpr DpSink kSink = {DpRate::Hbr3, 4, true, true, 0x0f, 340, 2560, 12};

std::unique_ptr<DisplayInfo> parse(const synthetic::Bytes &b)
{
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(b.data(), b.size(), 0, info.get()) == EdidError::None);
    return info;
}

PublishPolicy displayPort()
{
    PublishPolicy p{};
    p.transport = Transport::DisplayPort;
    p.msaTimingParIgnored = true;
    p.hdmiHdrMaxHz = 120;
    p.dp = kSink;
    return p;
}

PublishPolicy hdmi(const DisplayInfo &info)
{
    PublishPolicy p{};
    p.transport = Transport::Hdmi;
    p.hdmiHdrMaxHz = 120;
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

// Invariants that hold for every display.
void checkConsistent(const PublishedModes &p)
{
    CHECK(!p.truncated);
    std::set<uint32_t> ids;
    for (uint16_t i = 0; i < p.count; i++) {
        const PublishedMode &m = p.modes[i];
        CHECK(m.id != 0 && m.id <= 0x7fffffffu);
        CHECK(ids.insert(m.id).second);
        const bool variable = m.variant == ModeVariant::Vrr || m.variant == ModeVariant::VrrHdr10;
        const bool hdr = m.variant == ModeVariant::Hdr10 || m.variant == ModeVariant::VrrHdr10;
        CHECK_EQ(m.blankingExtension != 0, variable);
        CHECK_EQ(m.bitsPerComponent, hdr ? 10 : 8);
        // Each variant copies a fixed mode, and each HDR10 twin has an SDR partner with the same blanking.
        bool base = false, partner = false;
        for (uint16_t j = 0; j < p.count; j++) {
            const PublishedMode &o = p.modes[j];
            if (!sameTiming(o.timing, m.timing))
                continue;
            base = base || o.variant == ModeVariant::Fixed;
            partner = partner || o.variant == (variable ? ModeVariant::Vrr : ModeVariant::Fixed);
        }
        CHECK(base);
        CHECK(partner);
        const ModeAttributes a = modeAttributes(m);
        CHECK_EQ(a.dynamicRange, hdr ? kIORangeDynamicRangeHDR10 : kIORangeDynamicRangeSDR);
        CHECK_EQ(a.dynamicRange & p.limits.dynamicRange, a.dynamicRange);
        CHECK_EQ(a.bitsPerComponent & p.limits.bitsPerComponent, a.bitsPerComponent);
        CHECK_EQ(a.colorimetry & p.limits.colorimetry, a.colorimetry);
        CHECK_EQ(a.pixelEncoding & p.limits.pixelEncoding, a.pixelEncoding);
        CHECK(m.timing.pixelClockHz >= p.limits.minPixelClockHz && m.timing.pixelClockHz <= p.limits.maxPixelClockHz);
        CHECK(vTotal(m.timing) + m.blankingExtension <= p.limits.maxVTotal);
        CHECK(p.limits.minRefreshHz * 1000 <= m.refreshMilliHz && m.refreshMilliHz <= p.limits.maxRefreshHz * 1000);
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
    CHECK(find(*p, 1440, 120, ModeVariant::Hdr10) != nullptr);
}

TEST(published_hdmi_reference)
{
    const auto info = parse(synthetic::referenceHdmi());
    const auto p = publish(*info, hdmi(*info));
    checkConsistent(*p);
    CHECK(!p->vrr); // CoreDisplay keeps HDMI VRR off
    CHECK(p->hdr10);
    // TMDS up to 600 Mcsc: 1440p120 and 1440p144 at 8 bpc. 1440p240 needs FRL, which is not planned yet.
    CHECK(find(*p, 1440, 120, ModeVariant::Fixed) != nullptr);
    CHECK(find(*p, 1440, 240, ModeVariant::Fixed) == nullptr);
    // 1440p120 at 10 bpc is 622 Mcsc: FRL as well. 1080p120 HDR fits in TMDS.
    CHECK(find(*p, 1440, 120, ModeVariant::Hdr10) == nullptr);
    CHECK(find(*p, 1440, 60, ModeVariant::Hdr10) != nullptr);
    CHECK(find(*p, 1080, 120, ModeVariant::Hdr10) != nullptr);
    CHECK_EQ(p->limits.maxPixelClockHz <= 600000000u, true);

    // Scrambling needs SCDC: without it only modes up to 340 Mcsc remain.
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
    CHECK_EQ(r.charSizeHorizontalActive, 1);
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

    CHECK(parseEdid(tmds.data(), tmds.size(), 0, info.get()) == EdidError::None);
    p = publish(*info, hdmi(*info));
    checkConsistent(*p);
    CHECK_EQ(count(*p, ModeVariant::Fixed), 27); // of 30; the other 3 need FRL
    CHECK_EQ(count(*p, ModeVariant::Hdr10), 22);
    CHECK(!p->vrr && p->hdr10);
    CHECK(find(*p, 1440, 240, ModeVariant::Fixed) == nullptr); // needs FRL (issue #21)
    CHECK(find(*p, 1440, 120, ModeVariant::Fixed) != nullptr);

    // The motherboard HDMI port sees the same monitor and offers the same modes.
    const auto igpu = capture::readFile(root + "/C-igpu-hdmi/edid.bin");
    CHECK(parseEdid(igpu.data(), igpu.size(), 0, info.get()) == EdidError::None);
    const auto q = publish(*info, hdmi(*info));
    CHECK_EQ(q->count, p->count);
    for (uint16_t i = 0; i < q->count; i++)
        CHECK_EQ(q->modes[i].id, p->modes[i].id);
}
