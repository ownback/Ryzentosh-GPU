// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Shared by the parser's translation units; not part of the interface.

#ifndef RYZENTOSH_GPU_EDID_INTERNAL_H
#define RYZENTOSH_GPU_EDID_INTERNAL_H

#include "EdidTypes.h"

namespace rgpu {

constexpr uint16_t le16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
constexpr uint32_t le24(const uint8_t *p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16);
}

void addTiming(DisplayInfo *info, const Timing &timing, uint16_t source, uint16_t flags, uint8_t vic);
void addVic(DisplayInfo *info, uint8_t vic, uint16_t source, uint16_t flags);

// An 18-byte EDID detailed timing. False if it isn't one (zero clock) or isn't usable.
bool parseDetailedTiming(const uint8_t *d, Timing *out);

void parseCtaExtension(const uint8_t *block, DisplayInfo *info);
void parseDisplayIdExtension(const uint8_t *block, DisplayInfo *info);

// CTA-861 data block collection, shared by the CTA extension and the DisplayID CTA block (0x81).
void parseCtaDataBlocks(const uint8_t *blocks, size_t length, DisplayInfo *info);

} // namespace rgpu

#endif
