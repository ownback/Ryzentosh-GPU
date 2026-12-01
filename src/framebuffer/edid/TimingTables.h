// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Standard timings as published: VESA DMT 1.13, CTA-861-I video formats, the EDID established timings, and the HDMI
// 1.4 extended formats. Facts from the standards, written for this repository.

#ifndef RYZENTOSH_GPU_TIMING_TABLES_H
#define RYZENTOSH_GPU_TIMING_TABLES_H

#include "EdidTypes.h"

namespace rgpu {

enum class LookupResult : uint8_t {
    Found,
    Unknown,  // reserved or not in our table
    Unlisted, // a pixel-repeated SD format that is never a display mode
};

// CTA-861 video format. The returned clock is the integer-rate one (60.00, 24.00, ...). hasFractional says whether
// the code also covers the 1000/1001 rate.
LookupResult lookupVic(uint8_t vic, Timing *out, bool *hasFractional);

// The VIC with exactly this timing (either rate of the pair), or 0. *isFractional tells which rate matched.
uint8_t findVic(const Timing &timing, bool *isFractional);

// Rescales a clock to or from the 1000/1001 rate.
uint64_t toFractionalClock(uint64_t clockHz);

bool lookupDmt(uint8_t dmtId, Timing *out);
// Two-byte standard timing identification. False if DMT doesn't define it (then it's a formula timing).
bool lookupDmtStandardCode(uint8_t byte0, uint8_t byte1, Timing *out);
// Three-byte CVT code, as used in the 0xF8 descriptor.
bool lookupDmtCvtCode(const uint8_t code[3], Timing *out);

// Established timings I and II plus the manufacturer bit, index 0..16 in EDID byte order (35 bit 7 first).
// False for unassigned bits and for interlaced 1024x768, which isn't a display mode here.
bool lookupEstablished(uint8_t index, Timing *out);
// Established timings III (descriptor 0xF7), index 0..43. Returns the DMT id or 0.
uint8_t establishedIiiDmtId(uint8_t index);

// HDMI 1.4 extended resolution formats 1..4, as VICs. 0 if reserved.
uint8_t hdmiVicToVic(uint8_t hdmiVic);

// The scan over a whole table, for tests.
size_t dmtCount();
uint8_t dmtIdAt(size_t index);

} // namespace rgpu

#endif
