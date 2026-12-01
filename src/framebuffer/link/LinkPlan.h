// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Which link a timing needs. Pure arithmetic: no register access and no link training.
//
// The DisplayPort rules reproduce every link Linux 7.2 chose in bridge 0005 (RB-0006): the lowest rate that carries
// the mode, then the fewest lanes, with FEC overhead counted whenever both ends support FEC. amdgpu counts 3 % for FEC,
// more than the standard's 2.4 %, so a mode between the two is compressed here as it is there.

#ifndef RYZENTOSH_GPU_LINK_PLAN_H
#define RYZENTOSH_GPU_LINK_PLAN_H

#include "../edid/EdidTypes.h"

namespace rgpu {

enum class DpRate : uint8_t { // DPCD MAX_LINK_RATE codes, units of 0.27 Gbit/s
    Rbr = 0x06,
    Hbr = 0x0a,
    Hbr2 = 0x14,
    Hbr3 = 0x1e,
};

struct DpSink {
    DpRate maxRate;
    uint8_t maxLanes;             // 1, 2 or 4
    bool fec;
    bool dsc;
    uint8_t dscSliceCaps;         // DPCD 0x064: slices per line. Bit 0: 1, 1: 2, 3: 4, 4: 6, 5: 8, 6: 10, 7: 12
    uint16_t dscSliceMPixels;     // peak throughput per slice, MPixel/s
    uint16_t dscMaxSliceWidth;
    uint8_t dscMaxBpc;
};

struct DpLinkPlan {
    bool ok;
    DpRate rate;
    uint8_t lanes;
    bool dsc;
    uint16_t dscBppX16;
    uint8_t dscSlices;
    uint64_t requiredBps;  // on the link, after DSC
    uint64_t availableBps; // payload capacity of the chosen link
};

uint64_t dpPayloadBps(DpRate rate, uint8_t lanes, bool fec);

// RGB or YCbCr 4:4:4 at bitsPerComponent.
DpLinkPlan planDpLink(const DpSink &sink, const Timing &timing, uint8_t bitsPerComponent);

enum class HdmiMode : uint8_t { Tmds, TmdsScrambled, Frl };

struct HdmiSink {
    uint16_t maxTmdsMHz;
    bool scdc;
    FrlRate maxFrl; // None: the sink has no FRL. The caller lowers it to what the source and the cable carry
};

struct HdmiLinkPlan {
    bool ok; // false: don't offer the mode. `mode` still says which kind of link it would need
    HdmiMode mode;
    FrlRate frl;                // the slowest rate that fits; meaningful for HdmiMode::Frl when ok
    uint16_t frlBorrowed;       // tri-bytes moved from the blanking to the active period
    uint64_t tmdsCharacterHz; // the TMDS character rate the mode would need, rounded up
    uint64_t payloadBps;      // uncompressed video payload, blanking included
};

HdmiSink hdmiSink(const DisplayInfo &info);

// Whether RGB or YCbCr 4:4:4 at bitsPerComponent (8, 10, 12 or 16) fits uncompressed into an FRL rate: the HDMI 2.1
// data flow metering rules with the specification's clock tolerances. audioPacketsPerSecond is the sample packet rate.
struct FrlFit {
    bool ok;
    uint16_t borrowed; // tri-bytes
};
FrlFit frlFits(FrlRate rate, const Timing &timing, uint8_t bitsPerComponent, uint32_t audioPacketsPerSecond);

// Enough for 8 channels at 192 kHz. A fixed, generous number: a mode with little blanking that Linux would accept with
// its real audio load can be refused here.
constexpr uint32_t kFrlAudioPacketsPerSecond = 192000;

// RGB or YCbCr 4:4:4 at bitsPerComponent. TMDS whenever it fits, otherwise the slowest FRL rate that does. Modes marked
// kTimingYcbcr420Only can't be planned here: 4:2:0 isn't supported.
HdmiLinkPlan planHdmiLink(const HdmiSink &sink, const Timing &timing, uint8_t bitsPerComponent);

} // namespace rgpu

#endif
