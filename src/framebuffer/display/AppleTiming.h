// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Fills Apple's IODetailedTimingInformationV2 and IODisplayTimingRangeV2 from our structures. Includes only Apple's
// type header, which is the same for the kernel and for the host tests.

#ifndef RYZENTOSH_GPU_APPLE_TIMING_H
#define RYZENTOSH_GPU_APPLE_TIMING_H

#include "PublishedModes.h"

#include <IOKit/graphics/IOGraphicsTypes.h>

namespace rgpu {

// CoreDisplay on 25G241 reads these two layouts (RB-0007 section 3).
static_assert(sizeof(IODetailedTimingInformationV2) == 160, "IODetailedTimingInformationV2");
static_assert(sizeof(IODisplayTimingRangeV2) == 312, "IODisplayTimingRangeV2");

void fillDetailedTiming(const PublishedMode &mode, IODetailedTimingInformationV2 *out);

// The range is a box around the offered modes. A timing inside it can still exceed the link, so the driver must also
// run the link planner when macOS proposes a timing of its own.
void fillTimingRange(const TimingLimits &limits, IODisplayTimingRangeV2 *out);

} // namespace rgpu

#endif
