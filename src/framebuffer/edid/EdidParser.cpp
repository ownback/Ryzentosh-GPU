// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "EdidParser.h"

#include "EdidInternal.h"
#include "TimingFormulas.h"
#include "TimingTables.h"

namespace rgpu {

uint32_t refreshMilliHz(const Timing &t)
{
    const uint64_t pixels = static_cast<uint64_t>(hTotal(t)) * vTotal(t);
    if (pixels == 0 || t.hActive == 0 || t.vActive == 0)
        return 0;
    const uint64_t scaled = t.pixelClockHz * 1000u * (t.interlaced ? 2u : 1u);
    return static_cast<uint32_t>((scaled + pixels / 2) / pixels);
}

uint32_t lineRateHz(const Timing &t)
{
    const uint32_t width = hTotal(t);
    return width == 0 ? 0 : static_cast<uint32_t>((t.pixelClockHz + width / 2) / width);
}

bool isUsable(const Timing &t)
{
    // Smaller or faster than any display mode means a corrupt descriptor: at least 320x200, 1 Hz to 1000 Hz.
    constexpr uint16_t kMinActiveWidth = 320, kMinActiveHeight = 200;
    constexpr uint64_t kMaxRefreshHz = 1000;
    const uint64_t framePixels = static_cast<uint64_t>(hTotal(t)) * vTotal(t);
    const uint64_t fieldRateUnits = t.pixelClockHz * (t.interlaced ? 2u : 1u);
    if (t.hActive < kMinActiveWidth || t.vActive < kMinActiveHeight || framePixels == 0
        || fieldRateUnits < framePixels || fieldRateUnits > framePixels * kMaxRefreshHz)
        return false;
    return t.pixelClockHz >= 1000000u && t.hActive != 0 && t.vActive != 0 && t.hBlank != 0 && t.vBlank != 0
        && t.hSyncWidth != 0 && t.vSyncWidth != 0
        && static_cast<uint32_t>(t.hFrontPorch) + t.hSyncWidth <= t.hBlank
        && static_cast<uint32_t>(t.vFrontPorch) + t.vSyncWidth <= t.vBlank && hTotal(t) <= 0xffffu
        && vTotal(t) <= 0xffffu;
}

bool sameTiming(const Timing &a, const Timing &b)
{
    const uint64_t delta =
        a.pixelClockHz > b.pixelClockHz ? a.pixelClockHz - b.pixelClockHz : b.pixelClockHz - a.pixelClockHz;
    return delta <= 1000u && a.hActive == b.hActive && a.hFrontPorch == b.hFrontPorch && a.hSyncWidth == b.hSyncWidth
        && a.hBlank == b.hBlank && a.vActive == b.vActive && a.vFrontPorch == b.vFrontPorch
        && a.vSyncWidth == b.vSyncWidth && a.vBlank == b.vBlank && a.hSyncPositive == b.hSyncPositive
        && a.vSyncPositive == b.vSyncPositive && a.interlaced == b.interlaced;
}

void addTiming(DisplayInfo *info, const Timing &timing, uint16_t source, uint16_t flags, uint8_t vic)
{
    if (!isUsable(timing)) {
        info->warnings |= kWarnUnusableTiming;
        return;
    }
    if (info->timingCount >= kMaxDeclaredTimings) {
        info->warnings |= kWarnTooManyTimings;
        return;
    }
    DeclaredTiming &d = info->timings[info->timingCount++];
    d.timing = timing;
    d.sources = source;
    d.flags = flags;
    d.vic = vic;
}

void addVic(DisplayInfo *info, uint8_t vic, uint16_t source, uint16_t flags)
{
    Timing t{};
    bool fractional = false;
    switch (lookupVic(vic, &t, &fractional)) {
    case LookupResult::Found: addTiming(info, t, source, flags, vic); break;
    case LookupResult::Unlisted: info->warnings |= kWarnUnlistedVic; break;
    case LookupResult::Unknown: info->warnings |= kWarnUnknownVic; break;
    }
}

bool parseDetailedTiming(const uint8_t *d, Timing *out)
{
    const uint32_t clock10kHz = le16(d);
    if (clock10kHz == 0)
        return false;
    Timing t{};
    t.pixelClockHz = static_cast<uint64_t>(clock10kHz) * 10000u;
    t.hActive = static_cast<uint16_t>(d[2] | ((d[4] & 0xf0) << 4));
    t.hBlank = static_cast<uint16_t>(d[3] | ((d[4] & 0x0f) << 8));
    t.vActive = static_cast<uint16_t>(d[5] | ((d[7] & 0xf0) << 4));
    t.vBlank = static_cast<uint16_t>(d[6] | ((d[7] & 0x0f) << 8));
    t.hFrontPorch = static_cast<uint16_t>(d[8] | ((d[11] & 0xc0) << 2));
    t.hSyncWidth = static_cast<uint16_t>(d[9] | ((d[11] & 0x30) << 4));
    t.vFrontPorch = static_cast<uint16_t>((d[10] >> 4) | ((d[11] & 0x0c) << 2));
    t.vSyncWidth = static_cast<uint16_t>((d[10] & 0x0f) | ((d[11] & 0x03) << 4));
    const uint8_t flags = d[17];
    if ((flags & 0x18) == 0x18) { // digital separate sync
        t.vSyncPositive = (flags & 0x04) != 0;
        t.hSyncPositive = (flags & 0x02) != 0;
    } else if ((flags & 0x18) == 0x10) { // digital composite sync
        t.hSyncPositive = (flags & 0x02) != 0;
    }
    if (flags & 0x80) { // interlaced: the descriptor holds one field
        t.interlaced = true;
        t.vActive = static_cast<uint16_t>(t.vActive * 2);
        t.vBlank = static_cast<uint16_t>(t.vBlank * 2 + 1);
        t.vFrontPorch = static_cast<uint16_t>(t.vFrontPorch * 2);
        t.vSyncWidth = static_cast<uint16_t>(t.vSyncWidth * 2);
    }
    *out = t;
    return isUsable(t);
}

bool edidBlockChecksumOk(const uint8_t *block)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < kEdidBlockSize; i++)
        sum = static_cast<uint8_t>(sum + block[i]);
    return sum == 0;
}

namespace {

constexpr uint8_t kHeader[8] = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00};

void clear(void *memory, size_t size)
{
    uint8_t *p = static_cast<uint8_t *>(memory);
    for (size_t i = 0; i < size; i++)
        p[i] = 0;
}

void parseIdentity(const uint8_t *e, DisplayInfo *info)
{
    const uint16_t id = static_cast<uint16_t>((e[8] << 8) | e[9]);
    for (int i = 0; i < 3; i++) {
        const uint8_t letter = (id >> (10 - 5 * i)) & 0x1f;
        info->manufacturer[i] = letter >= 1 && letter <= 26 ? static_cast<char>('A' + letter - 1) : '?';
    }
    info->productCode = le16(e + 10);
    info->manufactureWeek = e[16];
    info->manufactureYear = static_cast<uint16_t>(1990 + e[17]);
    info->edidVersion = e[18];
    info->edidRevision = e[19];
}

void parseDisplayFeatures(const uint8_t *e, DisplayInfo *info)
{
    info->digital = (e[20] & 0x80) != 0;
    if (info->digital && info->edidRevision >= 4) {
        const uint8_t depth = (e[20] >> 4) & 0x7;
        info->bitsPerColor = depth >= 1 && depth <= 6 ? static_cast<uint8_t>(4 + 2 * depth) : uint8_t{0};
        const uint8_t interface = e[20] & 0xf;
        if (interface <= 5)
            info->interface = static_cast<DigitalInterface>(interface);
    }
    info->widthCm = e[21];
    info->heightCm = e[22];
    info->gammaX100 = e[23] == 0xff ? uint16_t{0} : static_cast<uint16_t>(100 + e[23]);
    info->srgbDefault = (e[24] & 0x04) != 0;
    info->preferredIsNative = (e[24] & 0x02) != 0;
    info->continuousFrequency = info->edidRevision >= 4 && (e[24] & 0x01) != 0;

    Chromaticity &c = info->chromaticity;
    c.redX = static_cast<uint16_t>((e[27] << 2) | ((e[25] >> 6) & 3));
    c.redY = static_cast<uint16_t>((e[28] << 2) | ((e[25] >> 4) & 3));
    c.greenX = static_cast<uint16_t>((e[29] << 2) | ((e[25] >> 2) & 3));
    c.greenY = static_cast<uint16_t>((e[30] << 2) | (e[25] & 3));
    c.blueX = static_cast<uint16_t>((e[31] << 2) | ((e[26] >> 6) & 3));
    c.blueY = static_cast<uint16_t>((e[32] << 2) | ((e[26] >> 4) & 3));
    c.whiteX = static_cast<uint16_t>((e[33] << 2) | ((e[26] >> 2) & 3));
    c.whiteY = static_cast<uint16_t>((e[34] << 2) | (e[26] & 3));
}

void parseEstablished(const uint8_t *e, DisplayInfo *info)
{
    for (uint8_t i = 0; i < 17; i++) {
        Timing t{};
        if ((e[35 + i / 8] & (0x80 >> (i % 8))) != 0 && lookupEstablished(i, &t))
            addTiming(info, t, kSourceEstablished, 0, 0);
    }
}

void parseStandardTiming(const uint8_t *p, DisplayInfo *info)
{
    if ((p[0] == 0x01 && p[1] == 0x01) || p[0] == 0x00)
        return;
    Timing t{};
    if (lookupDmtStandardCode(p[0], p[1], &t)) {
        addTiming(info, t, kSourceStandard, 0, 0);
        return;
    }
    const uint32_t h = (static_cast<uint32_t>(p[0]) + 31) * 8;
    uint32_t v = 0;
    switch (p[1] >> 6) {
    case 0: v = info->edidRevision >= 3 ? h * 10 / 16 : h; break;
    case 1: v = h * 3 / 4; break;
    case 2: v = h * 4 / 5; break;
    default: v = h * 9 / 16; break;
    }
    const uint32_t refresh = (p[1] & 0x3fu) + 60u;
    if (h == 1360 && v == 765 && refresh == 60) { // 1366x768 can't be expressed; displays use this code for it
        if (lookupDmt(0x51, &t))
            addTiming(info, t, kSourceStandard, 0, 0);
        return;
    }
    // EDID 1.4 defaults to CVT unless the range descriptor names GTF (0x00 default, 0x02 secondary). Older versions use GTF.
    const bool namesGtf = info->range.present && (info->range.timingSupport == 0x00 || info->range.timingSupport == 0x02);
    const bool cvt = info->edidRevision >= 4 && !namesGtf;
    const uint16_t hActive = static_cast<uint16_t>(h);
    const uint16_t vActive = static_cast<uint16_t>(v);
    if (cvt ? cvtTiming(hActive, vActive, refresh * 1000, CvtBlanking::Standard, false, &t)
            : gtfTiming(hActive, vActive, refresh * 1000, &t))
        addTiming(info, t, kSourceStandard, 0, 0);
    else
        info->warnings |= kWarnUnusableTiming;
}

void parseRangeLimits(const uint8_t *d, DisplayInfo *info)
{
    RangeLimits &r = info->range;
    const uint8_t offsets = info->edidRevision >= 4 ? d[4] : uint8_t{0};
    const uint16_t minVOffset = (offsets & 0x03) == 0x03 ? 255 : 0;
    const uint16_t maxVOffset = (offsets & 0x02) != 0 ? 255 : 0;
    const uint16_t minHOffset = (offsets & 0x0c) == 0x0c ? 255 : 0;
    const uint16_t maxHOffset = (offsets & 0x08) != 0 ? 255 : 0;
    r.minVerticalHz = static_cast<uint16_t>(d[5] + minVOffset);
    r.maxVerticalHz = static_cast<uint16_t>(d[6] + maxVOffset);
    r.minHorizontalKHz = static_cast<uint16_t>(d[7] + minHOffset);
    r.maxHorizontalKHz = static_cast<uint16_t>(d[8] + maxHOffset);
    r.maxPixelClockMHz = static_cast<uint16_t>(d[9] * 10);
    r.timingSupport = d[10];
    r.present = r.minVerticalHz != 0 && r.minVerticalHz <= r.maxVerticalHz;
}

void parseProductName(const uint8_t *d, DisplayInfo *info)
{
    size_t length = 0;
    while (length < 13 && d[5 + length] != 0x0a)
        length++;
    while (length > 0 && d[5 + length - 1] == 0x20)
        length--;
    for (size_t i = 0; i < length; i++) {
        const uint8_t c = d[5 + i];
        info->productName[i] = c >= 0x20 && c < 0x7f ? static_cast<char>(c) : '?';
    }
    info->productName[length] = '\0';
}

void parseCvtCodes(const uint8_t *d, DisplayInfo *info)
{
    struct Rate {
        uint8_t bit;
        uint32_t milliHz;
        CvtBlanking blanking;
    };
    constexpr Rate kRates[] = {
        {0x10, 50000, CvtBlanking::Standard}, {0x08, 60000, CvtBlanking::Standard},
        {0x04, 75000, CvtBlanking::Standard}, {0x02, 85000, CvtBlanking::Standard},
        {0x01, 60000, CvtBlanking::Reduced},
    };
    for (size_t i = 0; i < 4; i++) {
        const uint8_t *c = d + 6 + 3 * i;
        if (c[0] == 0 && c[1] == 0 && c[2] == 0)
            continue;
        Timing t{};
        if (lookupDmtCvtCode(c, &t)) {
            addTiming(info, t, kSourceCvtCode, 0, 0);
            continue;
        }
        const uint32_t v = ((c[0] | ((c[1] & 0xf0u) << 4)) + 1u) * 2u;
        uint32_t h = 0;
        switch ((c[1] >> 2) & 3) {
        case 0: h = v * 4 / 3; break;
        case 1: h = v * 16 / 9; break;
        case 2: h = v * 16 / 10; break;
        default: h = v * 15 / 9; break;
        }
        for (const Rate &r : kRates)
            if ((c[2] & r.bit) != 0
                && cvtTiming(static_cast<uint16_t>(h / 8 * 8), static_cast<uint16_t>(v), r.milliHz, r.blanking, false,
                             &t))
                addTiming(info, t, kSourceCvtCode, 0, 0);
    }
}

void parseEstablishedIii(const uint8_t *d, DisplayInfo *info)
{
    for (uint8_t i = 0; i < 44; i++) {
        Timing t{};
        const uint8_t id = establishedIiiDmtId(i);
        if ((d[6 + i / 8] & (0x80 >> (i % 8))) != 0 && id != 0 && lookupDmt(id, &t))
            addTiming(info, t, kSourceEstablished, 0, 0);
    }
}

// Display descriptors (not timings). The range limits come first because standard timings depend on them.
void parseRangeDescriptors(const uint8_t *e, DisplayInfo *info)
{
    for (size_t i = 0; i < 4; i++) {
        const uint8_t *d = e + 54 + 18 * i;
        if (d[0] == 0 && d[1] == 0 && d[2] == 0 && d[3] == 0xfd)
            parseRangeLimits(d, info);
    }
}

void parseDescriptors(const uint8_t *e, DisplayInfo *info)
{
    for (size_t i = 0; i < 4; i++) {
        const uint8_t *d = e + 54 + 18 * i;
        if (d[0] != 0 || d[1] != 0) {
            Timing t{};
            if (!parseDetailedTiming(d, &t)) {
                info->warnings |= kWarnUnusableTiming;
                continue;
            }
            // EDID 1.4: the first descriptor is always the preferred timing. 1.3: only with the feature bit.
            const bool preferred = i == 0 && (info->edidRevision >= 4 || info->preferredIsNative);
            addTiming(info, t, kSourceBaseDetailed, preferred ? uint16_t{kTimingPreferred} : uint16_t{0}, 0);
            continue;
        }
        switch (d[3]) {
        case 0xfc: parseProductName(d, info); break;
        case 0xfa:
            for (size_t n = 0; n < 6; n++)
                parseStandardTiming(d + 5 + 2 * n, info);
            break;
        case 0xf8: parseCvtCodes(d, info); break;
        case 0xf7: parseEstablishedIii(d, info); break;
        default: break; // range limits (done), serial (not wanted), text, colour points, manufacturer data
        }
    }
}

// CTA-861 counts native detailed timings from the first one in the base block.
void markNativeTimings(uint8_t count, DisplayInfo *info)
{
    for (uint16_t i = 0; i < info->timingCount && count > 0; i++) {
        DeclaredTiming &d = info->timings[i];
        if (d.sources & (kSourceBaseDetailed | kSourceCtaDetailed)) {
            d.flags |= kTimingNative;
            count--;
        }
    }
}

// HF-EEODB: the CTA-861 extended tag 0x78 in the first extension replaces the base block's extension count.
size_t declaredExtensions(const uint8_t *bytes, size_t length)
{
    const size_t declared = bytes[126];
    if (declared == 0 || length < 2 * kEdidBlockSize)
        return declared;
    const uint8_t *x = bytes + kEdidBlockSize;
    if (x[0] != 0x02 || x[1] < 3 || !edidBlockChecksumOk(x))
        return declared;
    const size_t end = x[2] >= 4 && x[2] <= 127 ? x[2] : 0;
    for (size_t i = 4; i < end;) {
        const size_t blockLength = x[i] & 0x1f;
        if (i + 1 + blockLength > end)
            break;
        if ((x[i] >> 5) == 7 && blockLength >= 2 && x[i + 1] == 0x78)
            return x[i + 2] > declared ? x[i + 2] : declared;
        i += 1 + blockLength;
    }
    return declared;
}

} // namespace

size_t edidBlocksToRead(const uint8_t *bytes, size_t length)
{
    return length < kEdidBlockSize ? 1 : 1 + declaredExtensions(bytes, length);
}

EdidError parseEdid(const uint8_t *bytes, size_t length, uint32_t options, DisplayInfo *info)
{
    clear(info, sizeof(*info));
    if (length < kEdidBlockSize)
        return EdidError::TooShort;
    for (size_t i = 0; i < sizeof(kHeader); i++)
        if (bytes[i] != kHeader[i])
            return EdidError::BadHeader;
    if (!edidBlockChecksumOk(bytes)) {
        if (!(options & kAllowBadBaseChecksum))
            return EdidError::BadChecksum;
        info->warnings |= kWarnBaseChecksum;
    }
    if (bytes[18] != 1)
        return EdidError::Unsupported;

    parseIdentity(bytes, info);
    parseDisplayFeatures(bytes, info);
    parseRangeDescriptors(bytes, info);
    parseDescriptors(bytes, info);
    parseEstablished(bytes, info);
    for (size_t i = 0; i < 8; i++)
        parseStandardTiming(bytes + 38 + 2 * i, info);
    info->blocksParsed = 1;

    const size_t extensions = declaredExtensions(bytes, length);
    info->extensionsDeclared = static_cast<uint8_t>(extensions > 255 ? 255 : extensions);
    uint8_t nativeDetailed = 0;
    for (size_t i = 1; i <= extensions; i++) {
        if ((i + 1) * kEdidBlockSize > length) {
            info->warnings |= kWarnTruncated;
            break;
        }
        const uint8_t *x = bytes + i * kEdidBlockSize;
        if (!edidBlockChecksumOk(x)) {
            info->warnings |= kWarnExtensionChecksum;
            continue;
        }
        switch (x[0]) {
        case 0x02:
            if (!info->ctaPresent && x[1] >= 2)
                nativeDetailed = x[3] & 0x0f;
            parseCtaExtension(x, info);
            break;
        case 0x70: parseDisplayIdExtension(x, info); break;
        case 0xf0: break; // block map: carries no information beyond the block order
        default: info->warnings |= kWarnUnknownExtension; break;
        }
        if (info->blocksParsed < 255)
            info->blocksParsed++;
    }
    markNativeTimings(nativeDetailed, info);
    return EdidError::None;
}

} // namespace rgpu
