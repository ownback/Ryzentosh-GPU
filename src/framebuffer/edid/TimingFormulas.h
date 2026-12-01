// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// VESA CVT 1.2 and GTF timing generation in integer arithmetic.

#ifndef RYZENTOSH_GPU_TIMING_FORMULAS_H
#define RYZENTOSH_GPU_TIMING_FORMULAS_H

#include "EdidTypes.h"

namespace rgpu {

enum class CvtBlanking : uint8_t { Standard, Reduced, ReducedV2 };

// False if the inputs are outside what the formula can express. videoOptimized selects 1000/1001 of the rate and
// applies to ReducedV2 only.
bool cvtTiming(uint16_t hActive, uint16_t vActive, uint32_t refreshMilliHz, CvtBlanking blanking, bool videoOptimized,
               Timing *out);

// Default GTF parameters (C' 30, M' 300).
bool gtfTiming(uint16_t hActive, uint16_t vActive, uint32_t refreshMilliHz, Timing *out);

} // namespace rgpu

#endif
