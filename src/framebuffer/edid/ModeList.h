// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Turns a parsed EDID into the list of modes to offer, and into the VRR and HDR capabilities the framebuffer reports.

#ifndef RYZENTOSH_GPU_MODE_LIST_H
#define RYZENTOSH_GPU_MODE_LIST_H

#include "EdidTypes.h"

namespace rgpu {

enum ModePolicyFlags : uint32_t {
    // Offer interlaced formats (kIOInterlacedCEATiming). Off: they are parsed but not listed.
    kPolicyInterlaced = 1u << 0,
    // Also add the 1000/1001 partner of a timing that equals a CTA-861 format but wasn't declared through a VIC.
    // Linux does this. CTA-861 promises both rates only for declared VICs, so it's off by default.
    kPolicyPartnerOfMatchingTimings = 1u << 1,
};

struct ModePolicy {
    uint32_t flags;
    uint64_t maxPixelClockHz; // 0 = no limit
};

struct Mode {
    Timing timing;
    uint32_t refreshMilliHz;
    uint16_t sources; // TimingSource bits
    uint16_t flags;   // TimingFlags bits
    uint8_t vic;
};

constexpr size_t kMaxModes = 256;

struct ModeList {
    uint16_t count;
    uint16_t preferredIndex; // meaningful when count > 0
    bool truncated;
    Mode modes[kMaxModes]; // preferred first, then larger area, then higher refresh
};

// The caller owns *list and must not put it on a kernel stack.
void buildModeList(const DisplayInfo &info, const ModePolicy &policy, ModeList *list);

enum class Transport : uint8_t { DisplayPort, Hdmi };

enum class VrrSource : uint8_t { None, HdmiForum, DisplayIdDynamicRange, AmdVendor, RangeLimits };

// HDMI: the display names no maximum, so the mode's own rate is the limit.
constexpr uint16_t kVrrNoMaximum = 0xffff;
// Limits of an HDMI 2.1 VRR declaration: the minimum is 1 to 48 Hz, and the maximum 0 (none) or at least 100 Hz.
constexpr uint16_t kHdmiVrrMaximumMin = 48, kHdmiVrrMinimumMax = 100;

struct VrrRange {
    bool supported;
    uint16_t minHz;
    uint16_t maxHz;
    VrrSource source;
};

// What the display declares. On DisplayPort the link must also report MSA_TIMING_PAR_IGNORED (DPCD 0x007 bit 6).
VrrRange declaredVrrRange(const DisplayInfo &info, Transport transport);

// Raises the floor. Unsupported if nothing useful is left.
VrrRange withFloor(const VrrRange &range, uint16_t floorHz);

// IODetailedTimingInformationV2::verticalBlankingExtension: how many lines the blanking may grow so that the frame
// takes as long as at minHz. 0 = the timing can't vary.
uint32_t verticalBlankingExtension(const Timing &timing, uint16_t minHz);

// HDR10: PQ, static metadata type 1 and a BT.2020 colorimetry.
bool supportsHdr10(const DisplayInfo &info);

// A component depth the display accepts for RGB on this transport, from what the EDID says. 6, 8, 10, 12 or 16.
bool supportsRgbDepth(const DisplayInfo &info, Transport transport, uint8_t bitsPerComponent);

} // namespace rgpu

#endif
