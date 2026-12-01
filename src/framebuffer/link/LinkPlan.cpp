// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "LinkPlan.h"

namespace rgpu {
namespace {

// amdgpu caps the DSC target at 16 bpp (dc_dsc_get_policy_for_timing); bridge 0005 shows 16.0 at 8 and 10 bpc.
constexpr uint32_t kDscMaxTargetBpp = 16;
constexpr uint32_t kDscMinTargetBpp = 8;

// Beyond this no display mode is real, and the arithmetic below would overflow. EDID timings are bounded by isUsable, but
// macOS can propose a timing of its own.
constexpr uint64_t kMaxPlannedClockHz = uint64_t{1} << 40;

bool planable(const Timing &t, uint8_t bitsPerComponent)
{
    return t.pixelClockHz != 0 && t.pixelClockHz <= kMaxPlannedClockHz && bitsPerComponent != 0;
}

// The fewest slices that reach the pixel rate and divide the line evenly.
uint8_t dscSliceCount(const DpSink &sink, const Timing &t)
{
    constexpr struct {
        uint8_t bit;
        uint8_t slices;
    } kCaps[] = {{0, 1}, {1, 2}, {3, 4}, {4, 6}, {5, 8}, {6, 10}, {7, 12}};
    for (const auto &cap : kCaps) {
        if (!(sink.dscSliceCaps & (1u << cap.bit)) || t.hActive % cap.slices != 0)
            continue;
        const uint64_t throughput = static_cast<uint64_t>(sink.dscSliceMPixels) * 1000000u * cap.slices;
        if (throughput >= t.pixelClockHz && t.hActive <= static_cast<uint32_t>(sink.dscMaxSliceWidth) * cap.slices)
            return cap.slices;
    }
    return 0;
}

} // namespace

uint64_t dpPayloadBps(DpRate rate, uint8_t lanes, bool fec)
{
    const uint64_t symbols = static_cast<uint64_t>(rate) * 270000000u * lanes; // bit/s on the wire
    const uint64_t payload = symbols / 10 * 8;                                 // 8b/10b
    return fec ? payload / 100 * 97 : payload;                                 // FEC, with amdgpu's margin
}

DpLinkPlan planDpLink(const DpSink &sink, const Timing &timing, uint8_t bitsPerComponent)
{
    constexpr DpRate kRates[] = {DpRate::Rbr, DpRate::Hbr, DpRate::Hbr2, DpRate::Hbr3};
    constexpr uint8_t kLanes[] = {1, 2, 4};
    DpLinkPlan plan{};
    if (!planable(timing, bitsPerComponent))
        return plan;
    plan.requiredBps = timing.pixelClockHz * 3u * bitsPerComponent;
    for (DpRate rate : kRates)
        for (uint8_t lanes : kLanes) {
            if (rate > sink.maxRate || lanes > sink.maxLanes)
                continue;
            plan.rate = rate;
            plan.lanes = lanes;
            plan.availableBps = dpPayloadBps(rate, lanes, sink.fec);
            if (plan.availableBps >= plan.requiredBps) {
                plan.ok = true;
                return plan;
            }
        }
    // The widest link isn't enough: compress. DSC over 8b/10b requires FEC.
    if (!sink.dsc || !sink.fec || bitsPerComponent > sink.dscMaxBpc || timing.interlaced)
        return plan;
    const uint8_t slices = dscSliceCount(sink, timing);
    uint64_t bppX16 = plan.availableBps * 16u / timing.pixelClockHz;
    if (bppX16 > kDscMaxTargetBpp * 16u)
        bppX16 = kDscMaxTargetBpp * 16u;
    if (slices == 0 || bppX16 < kDscMinTargetBpp * 16u)
        return plan;
    plan.ok = true;
    plan.dsc = true;
    plan.dscBppX16 = static_cast<uint16_t>(bppX16);
    plan.dscSlices = slices;
    plan.requiredBps = timing.pixelClockHz * bppX16 / 16u;
    return plan;
}

HdmiSink hdmiSink(const DisplayInfo &info)
{
    HdmiSink s{};
    s.maxTmdsMHz = info.hdmi.maxTmdsMHz != 0 ? info.hdmi.maxTmdsMHz : uint16_t{165};
    if (info.hdmiForum.present) {
        if (info.hdmiForum.maxTmdsMHz > s.maxTmdsMHz)
            s.maxTmdsMHz = info.hdmiForum.maxTmdsMHz;
        s.scdc = info.hdmiForum.scdcPresent;
        s.maxFrl = info.hdmiForum.maxFrlRate;
    }
    if (!s.scdc && s.maxTmdsMHz > 340) // above 340 Mcsc TMDS is scrambled, and scrambling is set up through SCDC
        s.maxTmdsMHz = 340;
    return s;
}

HdmiLinkPlan planHdmiLink(const HdmiSink &sink, const Timing &timing, uint8_t bitsPerComponent)
{
    HdmiLinkPlan plan{};
    if (!planable(timing, bitsPerComponent))
        return plan;
    plan.tmdsCharacterHz = timing.pixelClockHz * bitsPerComponent / 8u;
    plan.payloadBps = timing.pixelClockHz * 3u * bitsPerComponent;
    if (plan.tmdsCharacterHz > static_cast<uint64_t>(sink.maxTmdsMHz) * 1000000u)
        plan.mode = HdmiMode::Frl;
    else if (plan.tmdsCharacterHz > 340000000u) // HDMI 2.0 requires scrambling above 340 Mcsc
        plan.mode = HdmiMode::TmdsScrambled;
    else
        plan.mode = HdmiMode::Tmds;
    plan.ok = plan.mode != HdmiMode::Frl && (plan.mode != HdmiMode::TmdsScrambled || sink.scdc);
    return plan;
}

} // namespace rgpu
