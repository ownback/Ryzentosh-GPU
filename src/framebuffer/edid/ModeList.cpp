// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "ModeList.h"

#include "TimingTables.h"

namespace rgpu {
namespace {

// Adds a timing, or merges it into the mode that already has it.
void addMode(ModeList *list, const Timing &t, uint16_t sources, uint16_t flags, uint8_t vic)
{
    for (uint16_t i = 0; i < list->count; i++) {
        Mode &m = list->modes[i];
        if (!sameTiming(m.timing, t))
            continue;
        m.sources = static_cast<uint16_t>(m.sources | sources);
        // 4:2:0-only holds only while every declaration says so.
        const uint16_t only = m.flags & flags & kTimingYcbcr420Only;
        m.flags = static_cast<uint16_t>(((m.flags | flags) & ~kTimingYcbcr420Only) | only);
        if (m.vic == 0)
            m.vic = vic;
        return;
    }
    if (list->count >= kMaxModes) {
        list->truncated = true;
        return;
    }
    Mode &m = list->modes[list->count++];
    m.timing = t;
    m.refreshMilliHz = refreshMilliHz(t);
    m.sources = sources;
    m.flags = flags;
    m.vic = vic;
}

bool allowed(const Timing &t, const ModePolicy &policy)
{
    if (t.interlaced && !(policy.flags & kPolicyInterlaced))
        return false;
    return policy.maxPixelClockHz == 0 || t.pixelClockHz <= policy.maxPixelClockHz;
}

// The other rate of a 60/59.94-style pair. False if the timing isn't such a CTA-861 format.
bool partnerTiming(const Timing &t, uint8_t vic, Timing *out, bool *partnerIsFractional)
{
    Timing base{};
    bool hasFractional = false, isFractional = false;
    if (vic == 0)
        vic = findVic(t, &isFractional);
    if (vic == 0 || lookupVic(vic, &base, &hasFractional) != LookupResult::Found || !hasFractional)
        return false;
    isFractional = !sameTiming(base, t);
    *out = base;
    if (!isFractional)
        out->pixelClockHz = toFractionalClock(base.pixelClockHz);
    *partnerIsFractional = !isFractional;
    return true;
}

// Sort key: preferred, area, width, refresh, clock. True if a goes before b.
bool before(const Mode &a, const Mode &b)
{
    const bool pa = (a.flags & kTimingPreferred) != 0, pb = (b.flags & kTimingPreferred) != 0;
    if (pa != pb)
        return pa;
    const uint32_t areaA = static_cast<uint32_t>(a.timing.hActive) * a.timing.vActive;
    const uint32_t areaB = static_cast<uint32_t>(b.timing.hActive) * b.timing.vActive;
    if (areaA != areaB)
        return areaA > areaB;
    if (a.timing.hActive != b.timing.hActive)
        return a.timing.hActive > b.timing.hActive;
    if (a.refreshMilliHz != b.refreshMilliHz)
        return a.refreshMilliHz > b.refreshMilliHz;
    return a.timing.pixelClockHz > b.timing.pixelClockHz;
}

void sortModes(ModeList *list)
{
    for (uint16_t i = 1; i < list->count; i++)
        for (uint16_t j = i; j > 0 && before(list->modes[j], list->modes[j - 1]); j--) {
            const Mode swap = list->modes[j];
            list->modes[j] = list->modes[j - 1];
            list->modes[j - 1] = swap;
        }
}

} // namespace

void buildModeList(const DisplayInfo &info, const ModePolicy &policy, ModeList *list)
{
    list->count = 0;
    list->preferredIndex = 0;
    list->truncated = (info.warnings & kWarnTooManyTimings) != 0;

    for (uint16_t i = 0; i < info.timingCount; i++) {
        const DeclaredTiming &d = info.timings[i];
        if (allowed(d.timing, policy))
            addMode(list, d.timing, d.sources, d.flags, d.vic);
    }

    // 1000/1001 partners. They inherit the 4:2:0 properties, never "native" or "preferred".
    const uint16_t declared = list->count;
    for (uint16_t i = 0; info.ctaPresent && i < declared; i++) {
        const Mode m = list->modes[i];
        const bool byVic = (m.sources & (kSourceCtaVic | kSourceHdmiVic)) != 0;
        if (!byVic && !(policy.flags & kPolicyPartnerOfMatchingTimings))
            continue;
        Timing partner{};
        bool fractional = false;
        if (!partnerTiming(m.timing, m.vic, &partner, &fractional) || !allowed(partner, policy))
            continue;
        uint16_t flags = m.flags & (kTimingYcbcr420Only | kTimingYcbcr420Also);
        if (fractional)
            flags |= kTimingFractionalRate;
        else
            list->modes[i].flags |= kTimingFractionalRate;
        addMode(list, partner, kSourceAlternate, flags, m.vic);
    }

    sortModes(list);

    // Several timings can be marked preferred (EDID 1.4 always marks one). DisplayID's is the display's own choice.
    for (uint16_t i = 0; i < list->count; i++)
        if ((list->modes[i].flags & kTimingPreferred) && (list->modes[i].sources & kSourceDisplayId)) {
            list->preferredIndex = i;
            break;
        }
}

VrrRange declaredVrrRange(const DisplayInfo &info, Transport transport)
{
    const VrrRange none{false, 0, 0, VrrSource::None};
    const auto range = [&none](uint16_t minHz, uint16_t maxHz, VrrSource source) {
        return minHz != 0 && minHz < maxHz ? VrrRange{true, minHz, maxHz, source} : none;
    };
    if (transport == Transport::Hdmi) {
        const HdmiForum &f = info.hdmiForum;
        const bool valid = f.vrrMinHz <= kHdmiVrrMaximumMin && (f.vrrMaxHz == 0 || f.vrrMaxHz >= kHdmiVrrMinimumMax);
        const VrrRange hdmi = range(f.vrrMinHz, f.vrrMaxHz == 0 ? kVrrNoMaximum : f.vrrMaxHz, VrrSource::HdmiForum);
        if (f.present && valid && hdmi.supported)
            return hdmi;
        return info.amd.present && info.amd.freeSync
                   ? range(info.amd.minRefreshHz, info.amd.maxRefreshHz, VrrSource::AmdVendor)
                   : none;
    }
    const DynamicRange &d = info.displayId.dynamicRange;
    if (d.present && d.seamless) {
        const VrrRange dynamic = range(d.minVerticalHz, d.maxVerticalHz, VrrSource::DisplayIdDynamicRange);
        if (dynamic.supported)
            return dynamic;
    }
    if (info.amd.present && info.amd.freeSync) {
        const VrrRange amd = range(info.amd.minRefreshHz, info.amd.maxRefreshHz, VrrSource::AmdVendor);
        if (amd.supported)
            return amd;
    }
    if (info.continuousFrequency && info.range.present)
        return range(info.range.minVerticalHz, info.range.maxVerticalHz, VrrSource::RangeLimits);
    return none;
}

VrrRange withFloor(const VrrRange &range, uint16_t floorHz)
{
    VrrRange r = range;
    if (r.supported && floorHz > r.minHz)
        r.minHz = floorHz;
    if (!r.supported || r.minHz >= r.maxHz)
        return VrrRange{false, 0, 0, VrrSource::None};
    return r;
}

uint32_t verticalBlankingExtension(const Timing &timing, uint16_t minHz)
{
    const uint32_t width = hTotal(timing);
    if (width == 0 || minHz == 0 || timing.interlaced)
        return 0;
    const uint64_t lines = timing.pixelClockHz / (static_cast<uint64_t>(width) * minHz);
    const uint32_t total = vTotal(timing);
    return lines > total ? static_cast<uint32_t>(lines - total) : 0;
}

bool supportsHdr10(const DisplayInfo &info)
{
    return info.hdr.present && (info.hdr.eotfs & kEotfPq) && (info.hdr.metadataTypes & 1)
        && (info.colorimetry & (kColorBt2020Rgb | kColorBt2020Ycc));
}

bool supportsRgbDepth(const DisplayInfo &info, Transport transport, uint8_t bitsPerComponent)
{
    if (bitsPerComponent == 8)
        return true;
    if (transport == Transport::Hdmi)
        switch (bitsPerComponent) {
        case 10: return (info.hdmi.deepColor & kDeepColor30) != 0;
        case 12: return (info.hdmi.deepColor & kDeepColor36) != 0;
        case 16: return (info.hdmi.deepColor & kDeepColor48) != 0;
        default: return false;
        }
    return bitsPerComponent >= 6 && bitsPerComponent % 2 == 0 && bitsPerComponent != 14
        && bitsPerComponent <= info.bitsPerColor;
}

} // namespace rgpu
