// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// HDR static metadata type 1 (CTA-861.3) and the two packets that carry it: the HDMI Dynamic Range and Mastering
// infoframe and the DisplayPort infoframe SDP.

#ifndef RYZENTOSH_GPU_HDR_METADATA_H
#define RYZENTOSH_GPU_HDR_METADATA_H

#include "../edid/EdidTypes.h"

namespace rgpu {

enum class Eotf : uint8_t { SdrGamma = 0, HdrGamma = 1, Pq = 2, Hlg = 3 };

struct HdrMetadata {
    Eotf eotf;
    uint16_t primaryX[3], primaryY[3]; // red, green, blue; units of 0.00002
    uint16_t whiteX, whiteY;           // units of 0.00002
    uint16_t maxMasteringNits;         // 0 = unknown, as for the fields below
    uint16_t minMasteringTenThousandthNits;
    uint16_t maxContentLightNits;
    uint16_t maxFrameAverageNits;
};

// Metadata for content mastered to this display: BT.2020 with a D65 white point and the luminances its EDID states.
// The caller checks that the display accepts the EOTF (supportsHdr10).
HdrMetadata hdrMetadataForDisplay(const DisplayInfo &info, Eotf eotf);

constexpr size_t kHdrPayloadSize = 26;
constexpr size_t kHdmiHdrPacketSize = 3 + 1 + kHdrPayloadSize; // header, checksum, payload
constexpr size_t kDpHdrSdpSize = 4 + 32;                       // header bytes, data bytes

// HB0..HB2, the checksum, then the payload. `out` has room for the whole packet, here and below.
void buildHdmiHdrInfoframe(const HdrMetadata &m, uint8_t out[kHdmiHdrPacketSize]);

// HB0..HB3, then 32 data bytes. The packet carries no checksum of its own.
void buildDpHdrSdp(const HdrMetadata &m, uint8_t out[kDpHdrSdpSize]);

// The reverse, for readback checks. False if the header or the checksum is wrong.
bool parseHdmiHdrInfoframe(const uint8_t *bytes, size_t length, HdrMetadata *out);
bool parseDpHdrSdp(const uint8_t *bytes, size_t length, HdrMetadata *out);

} // namespace rgpu

#endif
