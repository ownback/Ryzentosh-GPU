// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "TimingFormulas.h"

namespace rgpu {
namespace {

constexpr uint64_t kPsPerSecondTimes1000 = 1000000000000000ull; // 1e15: period in ps = this / rate in mHz
constexpr uint64_t kMinVsyncBackPorchPs = 550000000ull;         // 550 us, CVT and GTF
constexpr uint64_t kReducedMinVblankPs = 460000000ull;          // 460 us, CVT reduced blanking

bool inputsOk(uint16_t hActive, uint16_t vActive, uint32_t refreshMilliHz)
{
    return hActive >= 64 && hActive <= 16384 && vActive >= 64 && vActive <= 8192 && refreshMilliHz >= 10000
        && refreshMilliHz <= 1000000;
}

// Vertical sync width encodes the aspect ratio in CVT. The standard compares cell-rounded widths.
uint16_t cvtVsyncWidth(uint32_t h, uint32_t v)
{
    if (v * 4 / 3 / 8 * 8 == h)
        return 4;
    if (v * 16 / 9 / 8 * 8 == h)
        return 5;
    if (v * 16 / 10 / 8 * 8 == h)
        return 6;
    if (v * 5 / 4 / 8 * 8 == h)
        return 7;
    if (v * 15 / 9 / 8 * 8 == h)
        return 7;
    return 10;
}

uint16_t u16(uint64_t v) { return static_cast<uint16_t>(v); }

// Horizontal blanking from the C' = 30, M' = 300 duty cycle for a line period of num / den ps.
// The ideal duty cycle in percent is 30 - 3 * num / (den * 1e7); A / B is duty / (100 - duty).
struct DutyRatio {
    uint64_t a, b;
};

bool dutyRatio(uint64_t num, uint64_t den, bool clampTo20, DutyRatio *out)
{
    const uint64_t scaled = den * 10000000ull;
    const uint64_t minus = 3 * num;
    if (clampTo20 && 10 * scaled < minus) { // duty below 20 %
        *out = {20, 80};
        return true;
    }
    if (30 * scaled <= minus)
        return false;
    *out = {30 * scaled - minus, 70 * scaled + minus};
    return true;
}

} // namespace

bool cvtTiming(uint16_t hActive, uint16_t vActive, uint32_t refreshMilliHz, CvtBlanking blanking, bool videoOptimized,
               Timing *out)
{
    if (!inputsOk(hActive, vActive, refreshMilliHz))
        return false;
    const uint64_t framePs = kPsPerSecondTimes1000 / refreshMilliHz;
    Timing t{};
    t.vActive = vActive;

    if (blanking == CvtBlanking::Standard) {
        const uint32_t h = hActive & ~7u;
        const uint16_t vsync = cvtVsyncWidth(h, vActive);
        const uint64_t den = static_cast<uint64_t>(vActive) + 3;
        if (framePs <= kMinVsyncBackPorchPs)
            return false;
        const uint64_t num = framePs - kMinVsyncBackPorchPs;
        uint64_t vsyncBackPorch = kMinVsyncBackPorchPs * den / num + 1;
        if (vsyncBackPorch < vsync + 6u)
            vsyncBackPorch = vsync + 6u;
        DutyRatio duty{};
        if (!dutyRatio(num, den, true, &duty))
            return false;
        const uint64_t hBlank = h * duty.a / duty.b / 16 * 16;
        const uint64_t total = h + hBlank;
        const uint64_t hsync = total * 8 / 100 / 8 * 8;
        if (hBlank / 2 < hsync)
            return false;
        t.hActive = u16(h);
        t.hBlank = u16(hBlank);
        t.hSyncWidth = u16(hsync);
        t.hFrontPorch = u16(hBlank - hBlank / 2 - hsync);
        t.vFrontPorch = 3;
        t.vSyncWidth = vsync;
        t.vBlank = u16(vsyncBackPorch + 3);
        t.pixelClockHz = total * den * 4000000ull / num * 250000ull; // steps of 0.25 MHz
        t.vSyncPositive = true;
    } else {
        const bool v2 = blanking == CvtBlanking::ReducedV2;
        const uint32_t h = v2 ? hActive : (hActive & ~7u);
        if (framePs <= kReducedMinVblankPs)
            return false;
        const uint16_t vsync = v2 ? uint16_t{8} : cvtVsyncWidth(h, vActive);
        const uint64_t minVblank = v2 ? 1u + 8u + 6u : 3u + vsync + 6u;
        uint64_t vblank = kReducedMinVblankPs * vActive / (framePs - kReducedMinVblankPs) + 1;
        if (vblank < minVblank)
            vblank = minVblank;
        t.hActive = u16(h);
        t.hBlank = v2 ? 80 : 160;
        t.hSyncWidth = 32;
        t.hFrontPorch = v2 ? 8 : 48;
        t.vBlank = u16(vblank);
        t.vSyncWidth = vsync;
        t.vFrontPorch = v2 ? u16(vblank - 8 - 6) : uint16_t{3};
        const uint64_t milliPixels = static_cast<uint64_t>(refreshMilliHz) * vTotal(t) * hTotal(t);
        if (v2 && videoOptimized)
            t.pixelClockHz = milliPixels / 1001 / 1000 * 1000;
        else if (v2)
            t.pixelClockHz = milliPixels / 1000000 * 1000; // steps of 1 kHz
        else
            t.pixelClockHz = milliPixels / 250000000 * 250000; // steps of 0.25 MHz
        t.hSyncPositive = true;
    }
    if (!isUsable(t))
        return false;
    *out = t;
    return true;
}

bool gtfTiming(uint16_t hActive, uint16_t vActive, uint32_t refreshMilliHz, Timing *out)
{
    if (!inputsOk(hActive, vActive, refreshMilliHz))
        return false;
    const uint64_t framePs = kPsPerSecondTimes1000 / refreshMilliHz;
    if (framePs <= kMinVsyncBackPorchPs)
        return false;
    const uint64_t h = (static_cast<uint64_t>(hActive) + 4) / 8 * 8;
    const uint64_t num = framePs - kMinVsyncBackPorchPs;
    const uint64_t den = static_cast<uint64_t>(vActive) + 1;
    const uint64_t vsyncBackPorch = (kMinVsyncBackPorchPs * den + num / 2) / num;
    if (vsyncBackPorch < 4)
        return false;
    const uint64_t lines = vActive + vsyncBackPorch + 1;
    DutyRatio duty{};
    if (!dutyRatio(framePs, lines, false, &duty))
        return false;
    const uint64_t hBlank = (h * duty.a + 8 * duty.b) / (16 * duty.b) * 16;
    const uint64_t total = h + hBlank;
    const uint64_t hsync = (total * 8 + 400) / 800 * 8;
    if (hBlank / 2 <= hsync)
        return false;
    Timing t{};
    t.hActive = u16(h);
    t.hBlank = u16(hBlank);
    t.hSyncWidth = u16(hsync);
    t.hFrontPorch = u16(hBlank / 2 - hsync);
    t.vActive = vActive;
    t.vBlank = u16(vsyncBackPorch + 1);
    t.vFrontPorch = 1;
    t.vSyncWidth = 3;
    t.vSyncPositive = true;
    t.pixelClockHz = total * lines * refreshMilliHz / 1000;
    if (!isUsable(t))
        return false;
    *out = t;
    return true;
}

} // namespace rgpu
