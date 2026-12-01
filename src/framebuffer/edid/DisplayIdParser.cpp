// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// DisplayID 1.x and 2.x sections carried in an EDID extension block.

#include "EdidInternal.h"
#include "TimingFormulas.h"
#include "TimingTables.h"

namespace rgpu {
namespace {

// Type I (10 kHz units) and Type VII (1 kHz units) detailed timings, 20 bytes each.
void parseDetailed20(const uint8_t *p, size_t length, uint32_t clockUnitHz, DisplayInfo *info)
{
    for (size_t i = 0; i + 20 <= length; i += 20) {
        const uint8_t *d = p + i;
        const uint32_t hActive = le16(d + 4) + 1u, hBlank = le16(d + 6) + 1u;
        const uint32_t hFront = (le16(d + 8) & 0x7fffu) + 1u, hSync = le16(d + 10) + 1u;
        const uint32_t vActive = le16(d + 12) + 1u, vBlank = le16(d + 14) + 1u;
        const uint32_t vFront = (le16(d + 16) & 0x7fffu) + 1u, vSync = le16(d + 18) + 1u;
        if (hActive > 0xffff || hBlank > 0xffff || hSync > 0xffff || vActive > 0xffff || vBlank > 0xffff
            || vSync > 0xffff) {
            info->warnings |= kWarnUnusableTiming;
            continue;
        }
        Timing t{};
        t.pixelClockHz = (static_cast<uint64_t>(le24(d)) + 1u) * clockUnitHz;
        t.hActive = static_cast<uint16_t>(hActive);
        t.hBlank = static_cast<uint16_t>(hBlank);
        t.hFrontPorch = static_cast<uint16_t>(hFront);
        t.hSyncWidth = static_cast<uint16_t>(hSync);
        t.vActive = static_cast<uint16_t>(vActive);
        t.vBlank = static_cast<uint16_t>(vBlank);
        t.vFrontPorch = static_cast<uint16_t>(vFront);
        t.vSyncWidth = static_cast<uint16_t>(vSync);
        t.hSyncPositive = (le16(d + 8) & 0x8000u) != 0;
        t.vSyncPositive = (le16(d + 16) & 0x8000u) != 0;
        if (d[3] & 0x10) { // interlaced: whether the vertical fields count fields or frames isn't settled, so it's skipped
            info->warnings |= kWarnUnsupportedBlock;
            continue;
        }
        addTiming(info, t, kSourceDisplayId, (d[3] & 0x80) ? uint16_t{kTimingPreferred} : uint16_t{0}, 0);
    }
}

// Type II detailed timings (DisplayID 1.x), 11 bytes each, in units of 8 pixels.
void parseDetailed11(const uint8_t *p, size_t length, DisplayInfo *info)
{
    for (size_t i = 0; i + 11 <= length; i += 11) {
        const uint8_t *d = p + i;
        Timing t{};
        t.pixelClockHz = (static_cast<uint64_t>(le24(d)) + 1u) * 10000u;
        t.hActive = static_cast<uint16_t>((((d[5] & 1u) << 8 | d[4]) + 1u) * 8u);
        t.hBlank = static_cast<uint16_t>(((d[5] >> 1) + 1u) * 8u);
        t.hFrontPorch = static_cast<uint16_t>(((d[6] >> 4) + 1u) * 8u);
        t.hSyncWidth = static_cast<uint16_t>(((d[6] & 0xfu) + 1u) * 8u);
        t.vActive = static_cast<uint16_t>(((d[8] & 0xfu) << 8 | d[7]) + 1u);
        t.vBlank = static_cast<uint16_t>(d[9] + 1u);
        t.vFrontPorch = static_cast<uint16_t>((d[10] >> 4) + 1u);
        t.vSyncWidth = static_cast<uint16_t>((d[10] & 0xfu) + 1u);
        t.hSyncPositive = (d[3] & 0x08) != 0;
        t.vSyncPositive = (d[3] & 0x04) != 0;
        if (d[3] & 0x10) {
            info->warnings |= kWarnUnsupportedBlock;
            continue;
        }
        addTiming(info, t, kSourceDisplayId, (d[3] & 0x80) ? uint16_t{kTimingPreferred} : uint16_t{0}, 0);
    }
}

// Type IX formula timings (DisplayID 2.x), 6 bytes each.
void parseFormula6(const uint8_t *p, size_t length, DisplayInfo *info)
{
    for (size_t i = 0; i + 6 <= length; i += 6) {
        const uint8_t *d = p + i;
        const uint32_t hActive = le16(d + 1) + 1u, vActive = le16(d + 3) + 1u, refresh = d[5] + 1u;
        CvtBlanking blanking = CvtBlanking::Standard;
        switch (d[0] & 0x07) {
        case 0: break;
        case 1: blanking = CvtBlanking::Reduced; break;
        case 2: blanking = CvtBlanking::ReducedV2; break;
        default: info->warnings |= kWarnUnsupportedBlock; continue;
        }
        Timing t{};
        if (hActive <= 0xffff && vActive <= 0xffff
            && cvtTiming(static_cast<uint16_t>(hActive), static_cast<uint16_t>(vActive), refresh * 1000, blanking,
                         (d[0] & 0x10) != 0, &t))
            addTiming(info, t, kSourceDisplayId, 0, 0);
        else
            info->warnings |= kWarnUnusableTiming;
    }
}

// Type IV (DisplayID 1.x): one code per byte. Bits 6-7 of the block's revision byte say which list they index.
void parseTimingCodes(const uint8_t *p, size_t length, uint8_t revision, DisplayInfo *info)
{
    for (size_t i = 0; i < length; i++) {
        Timing t{};
        switch (revision >> 6) {
        case 0: // DMT id
            if (lookupDmt(p[i], &t))
                addTiming(info, t, kSourceDisplayId, 0, 0);
            else
                info->warnings |= kWarnUnusableTiming;
            break;
        case 1: addVic(info, p[i], kSourceDisplayId, 0); break;
        case 2: { // HDMI VIC
            const uint8_t vic = hdmiVicToVic(p[i]);
            if (vic != 0)
                addVic(info, vic, kSourceDisplayId, 0);
            else
                info->warnings |= kWarnUnknownVic;
            break;
        }
        default: info->warnings |= kWarnUnsupportedBlock; return;
        }
    }
}

void parseDynamicRange(const uint8_t *p, size_t length, uint8_t revision, DisplayInfo *info)
{
    if (length < 9) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    DynamicRange &r = info->displayId.dynamicRange;
    r.minPixelClockHz = (static_cast<uint64_t>(le24(p)) + 1u) * 1000u;
    r.maxPixelClockHz = (static_cast<uint64_t>(le24(p + 3)) + 1u) * 1000u;
    r.minVerticalHz = p[6];
    r.maxVerticalHz = static_cast<uint16_t>(p[7] + ((revision & 7) != 0 ? (p[8] & 3) << 8 : 0));
    r.seamless = (p[8] & 0x80) != 0;
    r.present = r.minVerticalHz != 0 && r.minVerticalHz <= r.maxVerticalHz;
}

void parseBlock(uint8_t tag, uint8_t revision, const uint8_t *p, size_t length, DisplayInfo *info)
{
    DisplayIdInfo &id = info->displayId;
    switch (tag) {
    case 0x01:
    case 0x21: // display parameters
        if (length >= 8) {
            id.nativeWidth = le16(p + 4);
            id.nativeHeight = le16(p + 6);
        }
        break;
    case 0x03: parseDetailed20(p, length, 10000, info); break;
    case 0x22: parseDetailed20(p, length, 1000, info); break;
    case 0x04: parseDetailed11(p, length, info); break;
    case 0x06: parseTimingCodes(p, length, revision, info); break;
    case 0x08: // CTA-861 timings as a bitmap of VICs 1..64
        for (size_t i = 0; i < length * 8 && i < 64; i++)
            if (p[i / 8] & (1u << (i % 8)))
                addVic(info, static_cast<uint8_t>(i + 1), kSourceDisplayId, 0);
        break;
    case 0x24: parseFormula6(p, length, info); break;
    case 0x25: parseDynamicRange(p, length, revision, info); break;
    case 0x2b: id.adaptiveSyncBlock = true; break;
    case 0x12:
    case 0x28: id.tiledBlock = true; break;
    case 0x81: // CTA-861 data blocks inside DisplayID
        info->ctaPresent = true;
        parseCtaDataBlocks(p, length, info);
        break;
    case 0x00: case 0x20: // product identification: carries the serial number, not wanted
    case 0x02: case 0x0a: case 0x0b: case 0x0c: case 0x0d: case 0x0e: case 0x0f: case 0x10:
    case 0x26: case 0x27: case 0x29: case 0x2e: case 0x7e: case 0x7f:
        break; // not needed for modes, HDR or VRR
    default: info->warnings |= kWarnUnsupportedBlock; break;
    }
}

} // namespace

void parseDisplayIdExtension(const uint8_t *block, DisplayInfo *info)
{
    const uint8_t *section = block + 1; // version, length, product type, extension count, data, checksum
    const size_t length = section[1];
    if (4 + length + 1 > 126) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    uint8_t sum = 0;
    for (size_t i = 0; i < 5 + length; i++)
        sum = static_cast<uint8_t>(sum + section[i]);
    if (sum != 0) {
        info->warnings |= kWarnExtensionChecksum;
        return;
    }
    info->displayId.present = true;
    info->displayId.version = section[0];
    info->displayId.productType = section[2];
    const uint8_t *data = section + 4;
    for (size_t i = 0; i + 3 <= length;) {
        const uint8_t tag = data[i], revision = data[i + 1];
        const size_t n = data[i + 2];
        if (tag == 0 && revision == 0 && n == 0)
            break; // padding
        if (i + 3 + n > length) {
            info->warnings |= kWarnBadDataBlock;
            return;
        }
        parseBlock(tag, revision, data + i + 3, n, info);
        i += 3 + n;
    }
}

} // namespace rgpu
