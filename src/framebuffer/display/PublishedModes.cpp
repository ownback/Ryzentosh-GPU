// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "PublishedModes.h"

namespace rgpu {
namespace {

// kIORangeSupports* sync flags, kIORange* masks (IOGraphicsTypes.h).
constexpr uint16_t kSyncSeparate = 0x0001, kSyncVrr = 0x0010;
constexpr uint16_t kEncodingRgb444 = 0x0001;
constexpr uint16_t kBpc8 = 0x0002, kBpc10 = 0x0004;
constexpr uint16_t kRangeColorNativeRgb = 0x0001, kRangeColorSrgb = 0x0002, kRangeColorDciP3 = 0x0004,
                   kRangeColorBt2020 = 0x0100;
constexpr uint16_t kRangeSdr = 0x0001, kRangeHdr10 = 0x0002;

constexpr uint8_t kSdrBits = 8, kHdrBits = 10;

// A variable mode has to vary by a visible amount. A mode whose own rate is within 10 Hz of the floor stays fixed. This
// is our choice: CoreDisplay's threshold, if it has one, isn't known.
constexpr uint32_t kMinVrrSpanMilliHz = 10000;

// Refresh rates in Hz that a whole-number interface rounds to: the display's own list is in mHz.
uint32_t floorHz(uint32_t milliHz) { return milliHz / 1000; }
uint32_t ceilHz(uint32_t milliHz) { return (milliHz + 999) / 1000; }

// Any number as a mode ID that IOGraphics passes to the driver.
uint32_t validModeId(uint32_t id)
{
    id &= kMaxPublishedModeId;
    return id == 0 ? 1 : id;
}

bool hdr10Wanted(const DisplayInfo &info, Transport transport)
{
    return supportsHdr10(info) && supportsRgbDepth(info, transport, kHdrBits);
}

struct LinkInfo {
    bool ok;
    bool dsc;
    uint16_t bppX16;
    uint8_t slices;
    FrlRate frl; // None unless the mode needs FRL
};

// Whether this output can show the timing at the depth, and which link state it needs.
LinkInfo linkFor(const PublishPolicy &policy, const Timing &timing, uint8_t bits)
{
    if (policy.transport == Transport::DisplayPort) {
        const DpLinkPlan plan = planDpLink(policy.dp, timing, bits);
        return {plan.ok, plan.dsc, plan.dscBppX16, plan.dscSlices, FrlRate::None};
    }
    const HdmiLinkPlan plan = planHdmiLink(policy.hdmi, timing, bits);
    return {plan.ok, false, 0, 0, plan.ok ? plan.frl : FrlRate::None};
}

void put(PublishedModes *out, const Timing &timing, uint32_t refreshMilliHz, ModeVariant variant, uint8_t bits,
         uint32_t extension, const LinkInfo &link)
{
    if (out->count >= kMaxPublishedModes) {
        out->truncated = true;
        return;
    }
    PublishedMode &p = out->modes[out->count];
    p.id = freePublishedModeId(*out, publishedModeId(timing, variant));
    p.timing = timing;
    p.refreshMilliHz = refreshMilliHz;
    p.blankingExtension = extension;
    p.variant = variant;
    p.bitsPerComponent = bits;
    p.dsc = link.dsc;
    p.dscBppX16 = link.bppX16;
    p.dscSlices = link.slices;
    out->count++;
}

void limitsStart(TimingLimits *l)
{
    *l = TimingLimits{};
    l->minPixelClockHz = ~uint64_t{0};
    l->minRefreshHz = l->minLineRateHz = l->minHActive = l->minVActive = l->minHBlanking = l->minVBlanking = ~0u;
    l->minHSyncOffset = l->minHSyncWidth = l->minVSyncOffset = l->minVSyncWidth = ~0u;
}

uint32_t smaller(uint32_t a, uint32_t b) { return a < b ? a : b; }
uint32_t larger(uint32_t a, uint32_t b) { return a > b ? a : b; }

void limitsAdd(TimingLimits *l, const PublishedMode &p)
{
    const Timing &t = p.timing;
    l->minPixelClockHz = t.pixelClockHz < l->minPixelClockHz ? t.pixelClockHz : l->minPixelClockHz;
    l->maxPixelClockHz = t.pixelClockHz > l->maxPixelClockHz ? t.pixelClockHz : l->maxPixelClockHz;
    // The slowest frame of a variable mode is the one with the whole extension. The box covers it.
    const uint64_t lines = static_cast<uint64_t>(vTotal(t)) + p.blankingExtension;
    const uint64_t slowest = t.pixelClockHz / (static_cast<uint64_t>(hTotal(t)) * lines); // rounded down
    l->minRefreshHz = smaller(l->minRefreshHz, smaller(floorHz(p.refreshMilliHz), static_cast<uint32_t>(slowest)));
    l->maxRefreshHz = larger(l->maxRefreshHz, ceilHz(p.refreshMilliHz));
    const uint32_t line = lineRateHz(t);
    l->minLineRateHz = smaller(l->minLineRateHz, line);
    l->maxLineRateHz = larger(l->maxLineRateHz, line);
    l->maxHTotal = larger(l->maxHTotal, hTotal(t));
    l->maxVTotal = larger(l->maxVTotal, vTotal(t) + p.blankingExtension);
    l->minHActive = smaller(l->minHActive, t.hActive);
    l->maxHActive = larger(l->maxHActive, t.hActive);
    l->minVActive = smaller(l->minVActive, t.vActive);
    l->maxVActive = larger(l->maxVActive, t.vActive);
    l->minHBlanking = smaller(l->minHBlanking, t.hBlank);
    l->maxHBlanking = larger(l->maxHBlanking, t.hBlank);
    l->minVBlanking = smaller(l->minVBlanking, t.vBlank);
    l->maxVBlanking = larger(l->maxVBlanking, t.vBlank + p.blankingExtension);
    l->minHSyncOffset = smaller(l->minHSyncOffset, t.hFrontPorch);
    l->maxHSyncOffset = larger(l->maxHSyncOffset, t.hFrontPorch);
    l->minHSyncWidth = smaller(l->minHSyncWidth, t.hSyncWidth);
    l->maxHSyncWidth = larger(l->maxHSyncWidth, t.hSyncWidth);
    l->minVSyncOffset = smaller(l->minVSyncOffset, t.vFrontPorch);
    l->maxVSyncOffset = larger(l->maxVSyncOffset, t.vFrontPorch);
    l->minVSyncWidth = smaller(l->minVSyncWidth, t.vSyncWidth);
    l->maxVSyncWidth = larger(l->maxVSyncWidth, t.vSyncWidth);
}

bool vrrPossible(const DisplayInfo &info, const PublishPolicy &policy, VrrRange *range)
{
    // CoreDisplay's conditions for a DisplayPort panel (RB-0007 section 3). HDMI VRR is off there by default.
    if (policy.transport != Transport::DisplayPort || !policy.msaTimingParIgnored || !info.digital
        || info.interface != DigitalInterface::DisplayPort || !info.continuousFrequency)
        return false;
    *range = withFloor(declaredVrrRange(info, policy.transport), policy.vrrFloorHz);
    return range->supported;
}

// One variable mode per size: the fastest fixed mode inside the display's range, and the first of equals. The range's
// limits are whole numbers of Hz.
bool isVariableBase(const PublishedModes &out, uint16_t index, uint16_t fixedCount, uint16_t maxHz)
{
    const PublishedMode &m = out.modes[index];
    if (floorHz(m.refreshMilliHz) > maxHz)
        return false;
    for (uint16_t i = 0; i < fixedCount; i++) {
        const PublishedMode &p = out.modes[i];
        if (p.timing.hActive != m.timing.hActive || p.timing.vActive != m.timing.vActive
            || floorHz(p.refreshMilliHz) > maxHz)
            continue;
        if (p.refreshMilliHz > m.refreshMilliHz || (p.refreshMilliHz == m.refreshMilliHz && i < index))
            return false;
    }
    return true;
}

} // namespace

ModeAttributes modeAttributes(const PublishedMode &mode)
{
    if (mode.variant == ModeVariant::Hdr10 || mode.variant == ModeVariant::VrrHdr10)
        return {kEncodingRgb444, kBpc10, kRangeColorBt2020, kRangeHdr10};
    return {kEncodingRgb444, kBpc8, kRangeColorNativeRgb, kRangeSdr};
}

uint32_t publishedModeId(const Timing &t, ModeVariant variant)
{
    const uint64_t words[] = {t.pixelClockHz,
                              static_cast<uint64_t>(t.hActive) << 48 | static_cast<uint64_t>(t.hFrontPorch) << 32
                                  | static_cast<uint64_t>(t.hSyncWidth) << 16 | t.hBlank,
                              static_cast<uint64_t>(t.vActive) << 48 | static_cast<uint64_t>(t.vFrontPorch) << 32
                                  | static_cast<uint64_t>(t.vSyncWidth) << 16 | t.vBlank,
                              static_cast<uint64_t>(t.hSyncPositive) | static_cast<uint64_t>(t.vSyncPositive) << 1
                                  | static_cast<uint64_t>(t.interlaced) << 2 | static_cast<uint64_t>(variant) << 8};
    uint32_t hash = 2166136261u; // FNV-1a, 32 bits
    for (const uint64_t w : words)
        for (unsigned shift = 0; shift < 64; shift += 8) {
            hash ^= static_cast<uint32_t>(w >> shift & 0xff);
            hash *= 16777619u;
        }
    return validModeId(hash);
}

uint32_t freePublishedModeId(const PublishedModes &published, uint32_t wanted)
{
    // IDs of different modes must differ. The candidate order is fixed, so probing is deterministic.
    uint32_t id = validModeId(wanted);
    for (bool taken = true; taken;) {
        taken = false;
        for (uint16_t i = 0; i < published.count; i++)
            if (published.modes[i].id == id) {
                taken = true;
                id = id == kMaxPublishedModeId ? 1 : id + 1;
                break;
            }
    }
    return id;
}

PublishPolicy defaultPublishPolicy(Transport transport)
{
    PublishPolicy p{};
    p.transport = transport;
    p.vrrFloorHz = kDefaultVrrFloorHz;
    p.hdmiHdrMaxHz = kDefaultHdmiHdrMaxHz;
    p.hdmiHdrMaxFrl = kDefaultHdmiHdrMaxFrl;
    return p;
}

void buildPublishedModes(const DisplayInfo &info, const ModeList &list, const PublishPolicy &policy,
                         PublishedModes *out)
{
    out->count = 0;
    out->preferredIndex = 0;
    out->truncated = list.truncated;
    out->vrr = out->hdr10 = false;

    const bool hdrDisplay = hdr10Wanted(info, policy.transport);
    VrrRange vrr{};
    const bool vrrDisplay = vrrPossible(info, policy, &vrr);

    // Fixed modes first, so that a twin never precedes the mode it copies.
    for (uint16_t i = 0; i < list.count; i++) {
        const Mode &m = list.modes[i];
        if (m.timing.interlaced || (m.flags & kTimingYcbcr420Only) || hTotal(m.timing) == 0 || vTotal(m.timing) == 0)
            continue; // the mode list holds no empty timing, but the rates below divide by its size
        const LinkInfo link = linkFor(policy, m.timing, kSdrBits);
        if (!link.ok)
            continue;
        if (i == list.preferredIndex)
            out->preferredIndex = out->count;
        put(out, m.timing, m.refreshMilliHz, ModeVariant::Fixed, kSdrBits, 0, link);
    }

    const uint16_t fixedCount = out->count;
    for (uint16_t f = 0; f < fixedCount; f++) {
        const PublishedMode &m = out->modes[f];
        const LinkInfo sdrLink = {true, m.dsc, m.dscBppX16, m.dscSlices, FrlRate::None};
        const LinkInfo hdrLink = hdrDisplay ? linkFor(policy, m.timing, kHdrBits) : LinkInfo{};
        const bool hdmiTooFast = policy.transport == Transport::Hdmi
                                 && (floorHz(m.refreshMilliHz) > policy.hdmiHdrMaxHz || hdrLink.frl > policy.hdmiHdrMaxFrl);
        const bool hdr = hdrLink.ok && !hdmiTooFast;
        if (hdr)
            put(out, m.timing, m.refreshMilliHz, ModeVariant::Hdr10, kHdrBits, 0, hdrLink);

        if (!vrrDisplay || !isVariableBase(*out, f, fixedCount, vrr.maxHz)
            || m.refreshMilliHz < static_cast<uint32_t>(vrr.minHz) * 1000u + kMinVrrSpanMilliHz)
            continue;
        const uint32_t extension = verticalBlankingExtension(m.timing, vrr.minHz);
        if (extension == 0)
            continue;
        put(out, m.timing, m.refreshMilliHz, ModeVariant::Vrr, kSdrBits, extension, sdrLink);
        if (hdr)
            put(out, m.timing, m.refreshMilliHz, ModeVariant::VrrHdr10, kHdrBits, extension, hdrLink);
    }
    for (uint16_t i = fixedCount; i < out->count; i++) {
        const ModeVariant v = out->modes[i].variant;
        out->vrr = out->vrr || v == ModeVariant::Vrr;
        out->hdr10 = out->hdr10 || v == ModeVariant::Hdr10;
    }

    limitsStart(&out->limits);
    for (uint16_t i = 0; i < out->count; i++)
        limitsAdd(&out->limits, out->modes[i]);
    if (out->count == 0)
        out->limits = TimingLimits{};
    out->limits.pixelEncoding = kEncodingRgb444;
    out->limits.syncFlags = static_cast<uint16_t>(kSyncSeparate | (out->vrr ? kSyncVrr : 0));
    out->limits.bitsPerComponent = static_cast<uint16_t>(kBpc8 | (out->hdr10 ? kBpc10 : 0));
    out->limits.dynamicRange = static_cast<uint16_t>(kRangeSdr | (out->hdr10 ? kRangeHdr10 : 0));
    out->limits.colorimetry = static_cast<uint16_t>(
        kRangeColorNativeRgb | kRangeColorSrgb | ((info.colorimetry & kColorDciP3) != 0 ? kRangeColorDciP3 : 0)
        | (out->hdr10 ? kRangeColorBt2020 : 0));
}

} // namespace rgpu
