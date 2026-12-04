// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Which modes one output offers to macOS, and how each is described: fixed, variable-refresh and HDR10 variants.
// CoreDisplay's rules on 25G241 are in RB-0007 section 3:
//   - a mode with a blanking extension becomes a variable mode, and its HDR10 version is a second mode ID
//   - HDR10 needs a twin with the same timing, a different ID and dynamicRange = HDR10
//   - the timing range declares VRR and the dynamic ranges
// The rules about what may be offered at all come from the link planner and from RB-0006. What the planner says fits is
// not a proven picture: FRL is listed up to the highest rate that has shown one (see hdmiHdrMaxFrl for HDR10).

#ifndef RYZENTOSH_GPU_PUBLISHED_MODES_H
#define RYZENTOSH_GPU_PUBLISHED_MODES_H

#include "../edid/ModeList.h"
#include "../link/LinkPlan.h"

namespace rgpu {

enum class ModeVariant : uint8_t { Fixed, Vrr, Hdr10, VrrHdr10 };

struct PublishPolicy {
    Transport transport;
    bool msaTimingParIgnored;  // DisplayPort: DPCD 0x007 bit 6. The sink ignores MSA timing, so blanking may vary
    uint16_t vrrFloorHz;       // 0 = the display's own minimum
    uint16_t hdmiHdrMaxHz;     // HDMI HDR10 twins above this rate are not offered (RB-0006 section 5)
    FrlRate hdmiHdrMaxFrl;     // HDMI HDR10 twins that need a faster FRL rate are not offered; None = only TMDS ones.
                               // RB-0006: the fastest with an HDR picture the owner saw is 6G x3; 10G x4 was black
    DpSink dp;                 // DisplayPort
    HdmiSink hdmi;             // HDMI
};

// The owner's choices of 2026-12-04 (ADR-0001 Decision 3; ADR-0001 and RB-0006 are on research/m1-display-adr, #19):
// the VRR floor is the display's own minimum, as a Mac uses it. HDMI HDR10 twins go up to 120 Hz and FRL 6G x3, the
// fastest rate that has shown an HDR picture (RB-0006 section 4). That leaves out every HDMI HDR twin above 120 Hz, even
// one TMDS carries (1440p@240 among them, until a capture shows a picture), and those at or below 120 Hz that need more
// than 6G x3 (4K60 and 4K120 HDR).
constexpr uint16_t kDefaultVrrFloorHz = 0;
constexpr uint16_t kDefaultHdmiHdrMaxHz = 120;
constexpr FrlRate kDefaultHdmiHdrMaxFrl = FrlRate::R6x3;

// A policy for this transport with the defaults above. The caller adds what it reads from the sink: dp or hdmi, and
// msaTimingParIgnored.
PublishPolicy defaultPublishPolicy(Transport transport);

struct PublishedMode {
    uint32_t id;               // stable across boots: derived from the timing and the variant
    Timing timing;
    uint32_t refreshMilliHz;
    uint32_t blankingExtension; // lines; nonzero only for Vrr and VrrHdr10
    ModeVariant variant;
    uint8_t bitsPerComponent;
    bool dsc;
    uint16_t dscBppX16;
    uint8_t dscSlices;
};

// The per-mode fields of IODetailedTimingInformationV2, one kIORange* bit each.
struct ModeAttributes {
    uint16_t pixelEncoding;
    uint16_t bitsPerComponent;
    uint16_t colorimetry;
    uint16_t dynamicRange;
};

// What IODisplayTimingRangeV2 is filled from. Masks use Apple's kIORange* values.
struct TimingLimits {
    uint64_t minPixelClockHz, maxPixelClockHz;
    uint32_t minRefreshHz, maxRefreshHz;     // rounded outward; the minimum covers the longest frame of a variable mode
    uint32_t minLineRateHz, maxLineRateHz;
    uint32_t maxHTotal, maxVTotal;           // with the blanking extension
    uint32_t minHActive, maxHActive, minVActive, maxVActive;
    uint32_t minHBlanking, maxHBlanking, minVBlanking, maxVBlanking;
    uint32_t minHSyncOffset, maxHSyncOffset, minHSyncWidth, maxHSyncWidth;
    uint32_t minVSyncOffset, maxVSyncOffset, minVSyncWidth, maxVSyncWidth;
    uint16_t syncFlags;        // kIORangeSupportsSeparateSyncs, kIORangeSupportsVRR
    uint16_t pixelEncoding;    // kIORangePixelEncoding mask
    uint16_t bitsPerComponent; // kIORangeBitsPerColorComponent mask
    uint16_t colorimetry;      // kIORangeColorimetry mask
    uint16_t dynamicRange;     // kIORangeDynamicRange mask
};

// Room for every variant of every mode, so a full mode list never loses a variant.
constexpr size_t kMaxPublishedModes = 4 * kMaxModes;

struct PublishedModes {
    uint16_t count;
    uint16_t preferredIndex; // the preferred fixed mode; meaningful when count > 0
    bool truncated;
    bool vrr;                // at least one variable mode
    bool hdr10;              // at least one HDR10 twin
    TimingLimits limits;
    PublishedMode modes[kMaxPublishedModes];
};

// *out is large: callers keep it on the heap. Reads info and list, writes only *out.
void buildPublishedModes(const DisplayInfo &info, const ModeList &list, const PublishPolicy &policy,
                         PublishedModes *out);

ModeAttributes modeAttributes(const PublishedMode &mode);

// 0 means the current mode, bit 30 marks an alias (IOGraphics then reports success without calling the driver's
// setDisplayMode), and Apple reserves 0x80000000 and up.
constexpr uint32_t kMaxPublishedModeId = 0x3fffffff;

// A mode ID for a timing and variant, in 1..kMaxPublishedModeId. It must stay the same across boots and mode lists:
// CoreDisplay restores a saved mode by matching the saved IODisplayModeID first (INTERFACES.md, "Mode IDs in user space").
uint32_t publishedModeId(const Timing &timing, ModeVariant variant);

// `wanted`, or the next free ID (wrapping to 1) when a listed mode already has it. The result is in
// 1..kMaxPublishedModeId whatever `wanted` is: the bits above are dropped and 0 becomes 1.
uint32_t freePublishedModeId(const PublishedModes &published, uint32_t wanted);

} // namespace rgpu

#endif
