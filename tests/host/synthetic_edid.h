// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Builds EDIDs for the tests. Every byte is made up here: no dump of a real display is in this repository.

#ifndef RYZENTOSH_GPU_SYNTHETIC_EDID_H
#define RYZENTOSH_GPU_SYNTHETIC_EDID_H

#include "../../src/framebuffer/edid/EdidTypes.h"

#include <cstdint>
#include <vector>

namespace synthetic {

using Bytes = std::vector<uint8_t>;

struct BaseOptions {
    uint8_t revision = 4;
    uint8_t input = 0xb5;    // EDID 1.4: digital, 10 bpc, DisplayPort
    uint8_t features = 0x03; // preferred timing includes native format; continuous frequency
    uint8_t established[3] = {0, 0, 0};
    Bytes standard;          // pairs; padded with 01 01
    std::vector<Bytes> descriptors; // up to four 18-byte descriptors, padded with dummy descriptors
    uint8_t extensions = 0;
};

Bytes base(const BaseOptions &options);
Bytes detailed(const rgpu::Timing &t);
Bytes nameDescriptor(const char *name);
Bytes rangeDescriptor(uint8_t minV, uint8_t maxV, uint8_t minH, uint8_t maxH, uint8_t clock10MHz, uint8_t offsets,
                      uint8_t support);

// CTA-861 revision 3 extension from data blocks and 18-byte timings.
Bytes cta(uint8_t flags, const std::vector<Bytes> &dataBlocks, const std::vector<Bytes> &timings);
Bytes dataBlock(uint8_t tag, const Bytes &payload);
Bytes extendedBlock(uint8_t extendedTag, const Bytes &payload);

// DisplayID section in an extension block.
Bytes displayId(uint8_t version, const std::vector<Bytes> &blocks);
Bytes displayIdBlock(uint8_t tag, uint8_t revision, const Bytes &payload);
Bytes displayIdDetailed(const rgpu::Timing &t, bool preferred, uint32_t clockUnitHz);

Bytes join(const std::vector<Bytes> &parts);
void fixChecksum(Bytes *block, size_t offset);

// Two whole displays with the same capabilities as the reference monitor (2560x1440 at up to 240 Hz, HDR10, VRR
// 48-240), as it appears on DisplayPort and on HDMI 2.1. The identity is invented.
Bytes referenceDisplayPort();
Bytes referenceHdmi();

rgpu::Timing timing(uint32_t clockKHz, uint16_t ha, uint16_t hf, uint16_t hs, uint16_t ht, uint16_t va, uint16_t vf,
                    uint16_t vs, uint16_t vt, bool hp, bool vp);

} // namespace synthetic

#endif
