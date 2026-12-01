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

FrlFit frlFits(FrlRate rate, const Timing &timing, uint8_t bitsPerComponent, uint32_t audioPacketsPerSecond)
{
    // All times are kept as fractions and compared by cross-multiplying, because kernel code has no floating point.
    using Wide = unsigned __int128;
    constexpr uint64_t kClockTolerance = 1005; // the fastest pixel clock, in thousandths
    constexpr uint64_t kAudioTolerance = 1001; // in thousandths
    constexpr uint64_t kAcrPackets = 3000;     // two audio clock regeneration packets per 1500 per second

    uint64_t gbps = 0, lanes = 0;
    switch (rate) {
    case FrlRate::R3x3: gbps = 3, lanes = 3; break;
    case FrlRate::R6x3: gbps = 6, lanes = 3; break;
    case FrlRate::R6x4: gbps = 6, lanes = 4; break;
    case FrlRate::R8x4: gbps = 8, lanes = 4; break;
    case FrlRate::R10x4: gbps = 10, lanes = 4; break;
    case FrlRate::R12x4: gbps = 12, lanes = 4; break;
    default: return {false, 0};
    }
    const uint64_t ha = timing.hActive, hb = timing.hBlank, clock = timing.pixelClockHz;
    if (!planable(timing, bitsPerComponent) || timing.interlaced || ha == 0 || hb == 0
        || (bitsPerComponent != 8 && bitsPerComponent != 10 && bitsPerComponent != 12 && bitsPerComponent != 16))
        return {false, 0};
    const uint64_t total = ha + hb;

    // A superblock is 4 character blocks of 510 characters and one start character per lane. The overheads are the
    // start characters, 32 Reed-Solomon characters, the 2.5 character map and 0.3 % reserve.
    const uint64_t superblock = 4 * 510 + lanes;
    const uint64_t overhead = 100 * (10 * lanes + 345) + 3 * superblock; // per 1000 superblocks of characters
    const uint64_t usable = 1000 * superblock - overhead;

    // Characters per second and lane at the slowest allowed bit rate (300 ppm low): bits / 18. `perLine` is the scaled
    // characters of all lanes in a line at the fastest pixel clock, and `lineDenominator` the scale.
    const uint64_t rateUnits = gbps * lanes * 999700000; // lanes x bits per second
    const uint64_t lineDenominator = 18 * kClockTolerance * clock;
    const uint64_t line = total * 1000 * rateUnits / lineDenominator; // whole characters

    // Audio packets of a line, rounded up; each takes 32 tri-bytes of the blanking, and 32 more are always kept.
    const uint64_t packetUnits = (audioPacketsPerSecond + kAcrPackets) * kAudioTolerance * total;
    const uint64_t packets = (packetUnits + kClockTolerance * clock - 1) / (kClockTolerance * clock);

    // The payload in tri-bytes: one per active and blanking pixel at 8 bpc. A partial tri-byte is sent as a whole one.
    const uint64_t active = (ha * bitsPerComponent + 7) / 8;
    const uint64_t blank = (hb * bitsPerComponent + 7) / 8;
    if (32 + 32 * packets > blank)
        return {false, 0};

    // Active data takes 3/2 characters per tri-byte. If the active period is too short, data moves into the blanking.
    const Wide capacity = static_cast<Wide>(usable) * rateUnits;
    const Wide activeNeeds = static_cast<Wide>(3 * active) * superblock * 9 * kClockTolerance * clock;
    const Wide blankNeeds = static_cast<Wide>(blank) * superblock * 18 * kClockTolerance * clock;
    if (capacity * hb < blankNeeds)
        return {false, 0};
    uint64_t borrowed = 0;
    if (capacity * ha < activeNeeds) {
        // Missing time, in pixels times capacity, times the average tri-bytes per pixel of the line.
        const Wide missing = (activeNeeds - capacity * ha) * (active + blank);
        constexpr uint64_t kMaxBorrowed = 400;
        if (missing > static_cast<Wide>(kMaxBorrowed) * total * capacity)
            return {false, 0};
        while (borrowed < kMaxBorrowed && static_cast<Wide>(borrowed) * total * capacity < missing)
            borrowed++;
    }

    // Run-length compression saves 7/8 of the blanking that carries nothing, less a margin of 4 characters. Only whole
    // blanking bytes count as free, so both roundings of the blanking count against the mode.
    const uint64_t blankBytes = hb * bitsPerComponent / 8, reserved = 32 * (1 + packets) + 7;
    const uint64_t free = blankBytes > reserved ? blankBytes - reserved : 0;
    const uint64_t saved = 7 * free > 32 ? (7 * free - 32) / 8 : 0;
    const uint64_t payload = (3 * active + 1) / 2 + blank - saved;
    if (payload * 1000 * superblock > static_cast<Wide>(line) * usable)
        return {false, 0};
    return {true, static_cast<uint16_t>(borrowed)};
}

HdmiLinkPlan planHdmiLink(const HdmiSink &sink, const Timing &timing, uint8_t bitsPerComponent)
{
    HdmiLinkPlan plan{};
    if (!planable(timing, bitsPerComponent))
        return plan;
    plan.tmdsCharacterHz = (timing.pixelClockHz * bitsPerComponent + 7u) / 8u; // up: a fraction above a limit is above it
    plan.payloadBps = timing.pixelClockHz * 3u * bitsPerComponent;
    if (plan.tmdsCharacterHz <= static_cast<uint64_t>(sink.maxTmdsMHz) * 1000000u) {
        const bool scrambled = plan.tmdsCharacterHz > 340000000u; // HDMI 2.0 requires scrambling, set up through SCDC
        plan.mode = scrambled ? HdmiMode::TmdsScrambled : HdmiMode::Tmds;
        plan.ok = !scrambled || sink.scdc;
        return plan;
    }
    plan.mode = HdmiMode::Frl;
    if (!sink.scdc)
        return plan;
    for (uint8_t r = 1; r <= static_cast<uint8_t>(sink.maxFrl) && r <= static_cast<uint8_t>(FrlRate::R12x4); r++) {
        const FrlFit fit = frlFits(static_cast<FrlRate>(r), timing, bitsPerComponent, kFrlAudioPacketsPerSecond);
        if (!fit.ok)
            continue;
        plan.ok = true;
        plan.frl = static_cast<FrlRate>(r);
        plan.frlBorrowed = fit.borrowed;
        break;
    }
    return plan;
}

} // namespace rgpu
