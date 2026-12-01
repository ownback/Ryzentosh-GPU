// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "HdrMetadata.h"

namespace rgpu {
namespace {

constexpr uint8_t kInfoframeType = 0x87, kInfoframeVersion = 1;
// DisplayPort: the infoframe type in HB1, the payload size code in HB2 and INFOFRAME SDP version 1.3 in HB3.
constexpr uint8_t kSdpHb2 = 0x1d, kSdpHb3 = 0x13 << 2;

void putU16(uint8_t *p, uint16_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xff);
    p[1] = static_cast<uint8_t>(v >> 8);
}

uint16_t getU16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }

uint16_t saturate(uint32_t v) { return v > 0xffff ? uint16_t{0xffff} : static_cast<uint16_t>(v); }

void packPayload(const HdrMetadata &m, uint8_t p[kHdrPayloadSize])
{
    p[0] = static_cast<uint8_t>(m.eotf) & 7;
    p[1] = 0; // static metadata type 1
    for (unsigned i = 0; i < 3; i++) {
        putU16(p + 2 + 4 * i, m.primaryX[i]);
        putU16(p + 4 + 4 * i, m.primaryY[i]);
    }
    putU16(p + 14, m.whiteX);
    putU16(p + 16, m.whiteY);
    putU16(p + 18, m.maxMasteringNits);
    putU16(p + 20, m.minMasteringTenThousandthNits);
    putU16(p + 22, m.maxContentLightNits);
    putU16(p + 24, m.maxFrameAverageNits);
}

bool unpackPayload(const uint8_t *p, HdrMetadata *out)
{
    if (p[0] > 3 || p[1] != 0) // reserved bits set, an unknown EOTF, or a metadata type other than 1
        return false;
    out->eotf = static_cast<Eotf>(p[0]);
    for (unsigned i = 0; i < 3; i++) {
        out->primaryX[i] = getU16(p + 2 + 4 * i);
        out->primaryY[i] = getU16(p + 4 + 4 * i);
    }
    out->whiteX = getU16(p + 14);
    out->whiteY = getU16(p + 16);
    out->maxMasteringNits = getU16(p + 18);
    out->minMasteringTenThousandthNits = getU16(p + 20);
    out->maxContentLightNits = getU16(p + 22);
    out->maxFrameAverageNits = getU16(p + 24);
    return true;
}

} // namespace

HdrMetadata hdrMetadataForDisplay(const DisplayInfo &info, Eotf eotf)
{
    HdrMetadata m{};
    m.eotf = eotf;
    m.primaryX[0] = 35400; // BT.2020
    m.primaryY[0] = 14600;
    m.primaryX[1] = 8500;
    m.primaryY[1] = 39850;
    m.primaryX[2] = 6550;
    m.primaryY[2] = 2300;
    m.whiteX = 15635; // D65
    m.whiteY = 16450;
    const HdrStaticMetadata &h = info.hdr;
    if (!h.present)
        return m;
    m.maxMasteringNits = saturate(h.maxLuminanceMilliNits / 1000);
    m.minMasteringTenThousandthNits = saturate(h.minLuminanceMicroNits / 100);
    m.maxContentLightNits = m.maxMasteringNits;
    m.maxFrameAverageNits = saturate(h.maxFrameAverageMilliNits / 1000);
    return m;
}

void buildHdmiHdrInfoframe(const HdrMetadata &m, uint8_t out[kHdmiHdrPacketSize])
{
    out[0] = kInfoframeType;
    out[1] = kInfoframeVersion;
    out[2] = kHdrPayloadSize;
    out[3] = 0;
    packPayload(m, out + 4);
    uint8_t sum = 0;
    for (size_t i = 0; i < kHdmiHdrPacketSize; i++)
        sum = static_cast<uint8_t>(sum + out[i]);
    out[3] = static_cast<uint8_t>(0u - sum);
}

void buildDpHdrSdp(const HdrMetadata &m, uint8_t out[kDpHdrSdpSize])
{
    for (size_t i = 0; i < kDpHdrSdpSize; i++)
        out[i] = 0;
    out[1] = kInfoframeType;
    out[2] = kSdpHb2;
    out[3] = kSdpHb3;
    out[4] = kInfoframeVersion;
    out[5] = kHdrPayloadSize;
    packPayload(m, out + 6);
}

bool parseHdmiHdrInfoframe(const uint8_t *bytes, size_t length, HdrMetadata *out)
{
    if (bytes == nullptr || out == nullptr || length < kHdmiHdrPacketSize || bytes[0] != kInfoframeType || bytes[1] != kInfoframeVersion
        || bytes[2] != kHdrPayloadSize)
        return false;
    uint8_t sum = 0;
    for (size_t i = 0; i < kHdmiHdrPacketSize; i++)
        sum = static_cast<uint8_t>(sum + bytes[i]);
    return sum == 0 && unpackPayload(bytes + 4, out);
}

bool parseDpHdrSdp(const uint8_t *bytes, size_t length, HdrMetadata *out)
{
    if (bytes == nullptr || out == nullptr || length < kDpHdrSdpSize || bytes[0] != 0 || bytes[1] != kInfoframeType
        || bytes[2] != kSdpHb2 || bytes[3] != kSdpHb3 || bytes[4] != kInfoframeVersion || bytes[5] != kHdrPayloadSize)
        return false;
    return unpackPayload(bytes + 6, out);
}

} // namespace rgpu
