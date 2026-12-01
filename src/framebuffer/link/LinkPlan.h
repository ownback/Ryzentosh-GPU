// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Which link a timing needs. Pure arithmetic: no register access and no link training.
//
// The DisplayPort rules reproduce every link Linux 7.2 chose in bridge 0005 (RB-0006): the lowest rate that carries
// the mode, then the fewest lanes, with FEC overhead counted whenever both ends support FEC.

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
    uint8_t dscSliceMask;         // bit n: 2^n slices per line (bit 0: 1, bit 1: 2, bit 2: 4, bit 3: 8)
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
};

struct HdmiLinkPlan {
    HdmiMode mode;
    uint64_t tmdsCharacterHz; // the TMDS character rate the mode would need
    uint64_t payloadBps;      // uncompressed video payload, blanking included
};

HdmiSink hdmiSink(const DisplayInfo &info);

// RGB or YCbCr 4:4:4 at bitsPerComponent. FRL rate selection isn't decided here yet: it needs the FRL capacity rules.
HdmiLinkPlan planHdmiLink(const HdmiSink &sink, const Timing &timing, uint8_t bitsPerComponent);

} // namespace rgpu

#endif
