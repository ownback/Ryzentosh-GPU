// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// CTA-861 extension block and data block collection.

#include "EdidInternal.h"
#include "TimingTables.h"

namespace rgpu {
namespace {

constexpr uint32_t kOuiHdmi = 0x000c03;
constexpr uint32_t kOuiHdmiForum = 0xc45dd8;
constexpr uint32_t kOuiAmd = 0x00001a;
constexpr uint32_t kOuiDolby = 0x00d046;
constexpr uint32_t kOuiHdr10Plus = 0x90848b;
constexpr size_t kMaxYcbcr420Maps = 4; // this parser's limit per extension block; further maps only set a warning

// Short video descriptors in order, for the YCbCr 4:2:0 capability map, which indexes them.
struct SvdList {
    uint8_t count;
    uint8_t vics[kMaxSvds];
};

// 2^(n/32) in Q16.
constexpr uint32_t kPow2Q16[32] = {
    65536,  66971,  68438,  69936,  71468,  73032,  74632,  76266,  77936,  79642,  81386,
    83169,  84990,  86851,  88752,  90696,  92682,  94711,  96785,  98905,  101070, 103283,
    105545, 107856, 110218, 112631, 115098, 117618, 120194, 122825, 125515, 128263,
};

// CTA-861.3: luminance = 50 * 2^(code / 32) cd/m2, code 0 = not stated.
uint32_t luminanceMilliNits(uint8_t code)
{
    if (code == 0)
        return 0;
    const uint64_t base = 50000ull << (code >> 5);
    return static_cast<uint32_t>((base * kPow2Q16[code & 31] + 32768) >> 16);
}

// CTA-861.3: minimum = maximum * (code / 255)^2 / 100.
uint32_t minLuminanceMicroNits(uint32_t maxMilliNits, uint8_t code)
{
    const uint64_t numerator = static_cast<uint64_t>(maxMilliNits) * 10u * code * code;
    return static_cast<uint32_t>((numerator + 65025 / 2) / 65025);
}

FrlRate frlRate(uint8_t code) { return code <= 6 ? static_cast<FrlRate>(code) : FrlRate::None; }

void parseAudio(const uint8_t *p, size_t length, DisplayInfo *info)
{
    for (size_t i = 0; i + 3 <= length && info->audioCount < kMaxAudioFormats; i += 3) {
        AudioFormat &a = info->audio[info->audioCount++];
        a.code = (p[i] >> 3) & 0x0f;
        a.maxChannels = static_cast<uint8_t>((p[i] & 7) + 1);
        a.sampleRates = p[i + 1] & 0x7f;
        a.detail = p[i + 2];
    }
}

void parseVideo(const uint8_t *p, size_t length, DisplayInfo *info, SvdList *svds)
{
    for (size_t i = 0; i < length; i++) {
        const uint8_t b = p[i];
        // 1..64 and 129..192 (native) name VICs 1..64. 65..127 and 193..253 are the VIC itself. The rest is reserved.
        uint8_t vic = b;
        uint16_t flags = 0;
        if (b >= 129 && b <= 192) {
            vic = b & 0x7f;
            flags = kTimingNative;
        }
        if (svds->count < kMaxSvds)
            svds->vics[svds->count++] = vic;
        if (b == 0 || b == 128 || b >= 254) {
            info->warnings |= kWarnUnknownVic;
            continue;
        }
        addVic(info, vic, kSourceCtaVic, flags);
    }
}

void parseHdmi(const uint8_t *p, size_t length, DisplayInfo *info)
{
    HdmiVendor &h = info->hdmi;
    h.present = true;
    if (length >= 6) {
        h.supportsAi = (p[5] & 0x80) != 0;
        h.deepColor = static_cast<uint8_t>(((p[5] & 0x10) ? kDeepColor30 : 0) | ((p[5] & 0x20) ? kDeepColor36 : 0)
                                           | ((p[5] & 0x40) ? kDeepColor48 : 0)
                                           | ((p[5] & 0x08) ? kDeepColorYcbcr444 : 0));
    }
    if (length >= 7)
        h.maxTmdsMHz = static_cast<uint16_t>(p[6] * 5);
    if (length < 8 || !(p[7] & 0x20)) // HDMI_Video_present
        return;
    size_t i = 8;
    if (p[7] & 0x80)
        i += 2; // latency
    if (p[7] & 0x40)
        i += 2; // interlaced latency
    if (i + 2 > length)
        return;
    const size_t count = p[i + 1] >> 5;
    i += 2;
    for (size_t n = 0; n < count; n++) {
        if (i + n >= length) {
            info->warnings |= kWarnBadDataBlock;
            return;
        }
        const uint8_t vic = hdmiVicToVic(p[i + n]);
        if (vic != 0)
            addVic(info, vic, kSourceHdmiVic, 0);
        else
            info->warnings |= kWarnUnknownVic;
    }
}

// HF-VSDB, and HF-SCDB, whose extended tag plus two reserved bytes take the place of the OUI.
void parseHdmiForum(const uint8_t *p, size_t length, DisplayInfo *info)
{
    if (length < 7) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    HdmiForum &h = info->hdmiForum;
    h.present = true;
    h.version = p[3];
    h.maxTmdsMHz = static_cast<uint16_t>(p[4] * 5);
    h.scdcPresent = (p[5] & 0x80) != 0;
    h.readRequestCapable = (p[5] & 0x40) != 0;
    h.scrambleBelow340 = (p[5] & 0x08) != 0;
    h.maxFrlRate = frlRate(p[6] >> 4);
    h.ycbcr420DeepColor = static_cast<uint8_t>(((p[6] & 0x01) ? kDeepColor30 : 0) | ((p[6] & 0x02) ? kDeepColor36 : 0)
                                               | ((p[6] & 0x04) ? kDeepColor48 : 0));
    if (length >= 8) {
        h.allm = (p[7] & 0x02) != 0;
        h.fastVactive = (p[7] & 0x04) != 0;
        h.negativeMvrr = (p[7] & 0x08) != 0;
        h.cinemaVrr = (p[7] & 0x10) != 0;
    }
    if (length >= 9)
        h.vrrMinHz = p[8] & 0x3f; // a block that ends here declares no maximum
    if (length >= 10)
        h.vrrMaxHz = static_cast<uint16_t>(((p[8] & 0xc0) << 2) | p[9]);
    if (length >= 11) {
        h.dsc12 = (p[10] & 0x80) != 0;
        h.dscNative420 = (p[10] & 0x40) != 0;
        h.dscAllBpp = (p[10] & 0x08) != 0;
        h.dsc12bpc = (p[10] & 0x02) != 0;
        h.dsc10bpc = (p[10] & 0x01) != 0;
    }
    if (length >= 12) {
        h.dscMaxFrlRate = frlRate(p[11] >> 4);
        h.dscMaxSlicesCode = p[11] & 0x0f;
    }
    if (length >= 13)
        h.dscTotalChunkKBytes = p[12] & 0x3f;
}

// Versions 1 and 2 have at least 8 and 13 payload bytes. From version 3 on (at least 15) the maximum refresh rate has
// its own field, because byte 6 saturates at 255 Hz.
void parseAmd(const uint8_t *p, size_t length, DisplayInfo *info)
{
    const uint8_t version = length >= 4 ? p[3] : uint8_t{0};
    const size_t needed = version >= 3 ? 15 : version == 2 ? 13 : 8;
    if (version == 0 || length < needed) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    AmdVendor &a = info->amd;
    a.present = true;
    a.version = version;
    a.featureCaps = p[4];
    a.freeSync = (p[4] & 0x01) != 0;
    a.minRefreshHz = p[5];
    a.maxRefreshHz = p[6];
    if (version >= 3) {
        a.maxRefreshHz = static_cast<uint16_t>(p[13] | (p[14] & 3) << 8);
        if (length >= 21)
            a.maxRefreshHz = static_cast<uint16_t>(a.maxRefreshHz | (p[20] & 3) << 10);
    }
}

void parseVendor(const uint8_t *p, size_t length, DisplayInfo *info)
{
    if (length < 3) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    switch (le24(p)) {
    case kOuiHdmi: parseHdmi(p, length, info); break;
    case kOuiHdmiForum: parseHdmiForum(p, length, info); break;
    case kOuiAmd: parseAmd(p, length, info); break;
    default: break;
    }
}

void parseHdr(const uint8_t *p, size_t length, DisplayInfo *info)
{
    if (length < 3) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    HdrStaticMetadata &h = info->hdr;
    h.present = true;
    h.eotfs = p[1] & 0x3f;
    h.metadataTypes = p[2];
    if (length >= 4) {
        h.maxLuminanceCode = p[3];
        h.maxLuminanceMilliNits = luminanceMilliNits(p[3]);
    }
    if (length >= 5) {
        h.maxFrameAverageCode = p[4];
        h.maxFrameAverageMilliNits = luminanceMilliNits(p[4]);
    }
    if (length >= 6) {
        h.minLuminanceCode = p[5];
        h.minLuminanceMicroNits = minLuminanceMicroNits(h.maxLuminanceMilliNits, p[5]);
    }
}

void markYcbcr420(uint8_t vic, DisplayInfo *info)
{
    for (uint16_t i = 0; i < info->timingCount; i++)
        if (info->timings[i].vic == vic && (info->timings[i].sources & kSourceCtaVic))
            info->timings[i].flags |= kTimingYcbcr420Also;
}

void parseYcbcr420Map(const uint8_t *p, size_t length, const SvdList &svds, DisplayInfo *info)
{
    for (uint8_t i = 0; i < svds.count; i++) {
        const size_t byte = 1 + i / 8u;
        // An empty map means every short video descriptor.
        if (length == 1 || (byte < length && (p[byte] & (1u << (i % 8))) != 0))
            markYcbcr420(svds.vics[i], info);
    }
}

} // namespace

void parseCtaDataBlocks(const uint8_t *blocks, size_t length, DisplayInfo *info)
{
    SvdList svds{};
    // Capability maps refer to short video descriptors that may come later, so they wait for the end.
    struct Map {
        const uint8_t *data;
        size_t length;
    } maps[kMaxYcbcr420Maps];
    size_t mapCount = 0;
    for (size_t i = 0; i < length;) {
        const uint8_t tag = blocks[i] >> 5;
        const size_t n = blocks[i] & 0x1f;
        const uint8_t *p = blocks + i + 1;
        if (i + 1 + n > length) {
            info->warnings |= kWarnBadDataBlock;
            break;
        }
        i += 1 + n;
        switch (tag) {
        case 1: parseAudio(p, n, info); continue;
        case 2: parseVideo(p, n, info, &svds); continue;
        case 3: parseVendor(p, n, info); continue;
        case 4:
            if (n >= 3)
                info->speakerAllocation = le24(p);
            continue;
        case 7: break; // extended tag, below
        case 0: continue;
        default: info->warnings |= kWarnUnsupportedBlock; continue;
        }
        if (n == 0) {
            info->warnings |= kWarnBadDataBlock;
            continue;
        }
        switch (p[0]) {
        case 0: // video capability
            if (n >= 2) {
                VideoCapability &v = info->videoCapability;
                v.present = true;
                v.yccQuantSelectable = (p[1] & 0x80) != 0;
                v.rgbQuantSelectable = (p[1] & 0x40) != 0;
                v.ptScan = (p[1] >> 4) & 3;
                v.itScan = (p[1] >> 2) & 3;
                v.ceScan = p[1] & 3;
            }
            break;
        case 1: // vendor-specific video
            if (n >= 4) {
                const uint32_t oui = le24(p + 1);
                info->dolbyVision = info->dolbyVision || oui == kOuiDolby;
                info->hdr10Plus = info->hdr10Plus || oui == kOuiHdr10Plus;
            }
            break;
        case 5: // colorimetry
            if (n >= 2)
                info->colorimetry = static_cast<uint16_t>(p[1] | (n >= 3 && (p[2] & 0x80) ? kColorDciP3 : 0));
            break;
        case 6: parseHdr(p, n, info); break;
        case 14: // YCbCr 4:2:0 only
            for (size_t k = 1; k < n; k++)
                addVic(info, p[k], kSourceCtaVic, kTimingYcbcr420Only);
            break;
        case 15:
            if (mapCount < kMaxYcbcr420Maps)
                maps[mapCount++] = {p, n};
            else
                info->warnings |= kWarnUnsupportedBlock;
            break;
        case 121: parseHdmiForum(p, n, info); break;
        case 120: break; // HF-EEODB, handled when counting blocks
        case 2: case 7: case 13: case 17: case 18: case 19: case 20: case 32:
            break; // not needed for modes, HDR or VRR
        default: info->warnings |= kWarnUnsupportedBlock; break;
        }
    }
    for (size_t i = 0; i < mapCount; i++)
        parseYcbcr420Map(maps[i].data, maps[i].length, svds, info);
}

void parseCtaExtension(const uint8_t *block, DisplayInfo *info)
{
    const uint8_t revision = block[1];
    const size_t detailedOffset = block[2];
    if (!info->ctaPresent) {
        info->ctaPresent = true;
        info->ctaRevision = revision;
    }
    if (revision >= 2) {
        info->underscanIt = info->underscanIt || (block[3] & 0x80) != 0;
        info->basicAudio = info->basicAudio || (block[3] & 0x40) != 0;
        info->ycbcr444 = info->ycbcr444 || (block[3] & 0x20) != 0;
        info->ycbcr422 = info->ycbcr422 || (block[3] & 0x10) != 0;
    }
    if (detailedOffset == 0)
        return; // neither data blocks nor detailed timings
    if (detailedOffset < 4 || detailedOffset > 127) {
        info->warnings |= kWarnBadDataBlock;
        return;
    }
    if (revision >= 3)
        parseCtaDataBlocks(block + 4, detailedOffset - 4, info);
    for (size_t i = detailedOffset; i + 18 <= 127; i += 18) {
        if (block[i] == 0 && block[i + 1] == 0)
            break; // padding
        Timing t{};
        if (parseDetailedTiming(block + i, &t))
            addTiming(info, t, kSourceCtaDetailed, 0, 0);
        else
            info->warnings |= kWarnUnusableTiming;
    }
}

} // namespace rgpu
