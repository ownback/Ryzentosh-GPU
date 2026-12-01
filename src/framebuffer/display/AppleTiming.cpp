// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "AppleTiming.h"

namespace rgpu {

void fillDetailedTiming(const PublishedMode &mode, IODetailedTimingInformationV2 *out)
{
    const Timing &t = mode.timing;
    const ModeAttributes a = modeAttributes(mode);
    *out = IODetailedTimingInformationV2{};
    out->signalConfig = kIODigitalSignal;
    out->pixelClock = out->minPixelClock = out->maxPixelClock = t.pixelClockHz;
    out->horizontalActive = t.hActive;
    out->horizontalBlanking = t.hBlank;
    out->horizontalSyncOffset = t.hFrontPorch;
    out->horizontalSyncPulseWidth = t.hSyncWidth;
    out->horizontalSyncConfig = t.hSyncPositive ? kIOSyncPositivePolarity : 0u;
    out->verticalActive = t.vActive;
    out->verticalBlanking = t.vBlank;
    out->verticalSyncOffset = t.vFrontPorch;
    out->verticalSyncPulseWidth = t.vSyncWidth;
    out->verticalSyncConfig = t.vSyncPositive ? kIOSyncPositivePolarity : 0u;
    out->numLinks = 1;
    out->verticalBlankingExtension = mode.blankingExtension;
    out->pixelEncoding = a.pixelEncoding;
    out->bitsPerColorComponent = a.bitsPerComponent;
    out->colorimetry = a.colorimetry;
    out->dynamicRange = a.dynamicRange;
    // The DSC fields stay 0: the driver chooses DSC, and what CoreDisplay does with them isn't verified.
}

void fillTimingRange(const TimingLimits &l, IODisplayTimingRangeV2 *out)
{
    *out = IODisplayTimingRangeV2{};
    out->version = kIOTimingRangeV2;
    out->minPixelClock = l.minPixelClockHz;
    out->maxPixelClock = l.maxPixelClockHz;
    out->supportedSyncFlags = l.syncFlags;
    out->minFrameRate = l.minRefreshHz;
    out->maxFrameRate = l.maxRefreshHz;
    out->minLineRate = l.minLineRateHz;
    out->maxLineRate = l.maxLineRateHz;
    out->maxHorizontalTotal = l.maxHTotal;
    out->maxVerticalTotal = l.maxVTotal;
    out->charSizeHorizontalActive = out->charSizeHorizontalBlanking = out->charSizeHorizontalSyncOffset = 1;
    out->charSizeHorizontalSyncPulse = out->charSizeVerticalActive = out->charSizeVerticalBlanking = 1;
    out->charSizeVerticalSyncOffset = out->charSizeVerticalSyncPulse = 1;
    out->charSizeHorizontalTotal = out->charSizeVerticalTotal = 1;
    out->minHorizontalActiveClocks = l.minHActive;
    out->maxHorizontalActiveClocks = l.maxHActive;
    out->minHorizontalBlankingClocks = l.minHBlanking;
    out->maxHorizontalBlankingClocks = l.maxHBlanking;
    out->minHorizontalSyncOffsetClocks = l.minHSyncOffset;
    out->maxHorizontalSyncOffsetClocks = l.maxHSyncOffset;
    out->minHorizontalPulseWidthClocks = l.minHSyncWidth;
    out->maxHorizontalPulseWidthClocks = l.maxHSyncWidth;
    out->minVerticalActiveClocks = l.minVActive;
    out->maxVerticalActiveClocks = l.maxVActive;
    out->minVerticalBlankingClocks = l.minVBlanking;
    out->maxVerticalBlankingClocks = l.maxVBlanking;
    out->minVerticalSyncOffsetClocks = l.minVSyncOffset;
    out->maxVerticalSyncOffsetClocks = l.maxVSyncOffset;
    out->minVerticalPulseWidthClocks = l.minVSyncWidth;
    out->maxVerticalPulseWidthClocks = l.maxVSyncWidth;
    out->maxNumLinks = 1;
    out->supportedPixelEncoding = l.pixelEncoding;
    out->supportedBitsPerColorComponent = l.bitsPerComponent;
    out->supportedColorimetryModes = l.colorimetry;
    out->supportedDynamicRangeModes = l.dynamicRange;
}

} // namespace rgpu
