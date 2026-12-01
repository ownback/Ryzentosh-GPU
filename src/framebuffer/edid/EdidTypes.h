// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Display description types shared by the EDID parser and the mode-list builder.
//
// Everything under src/framebuffer/edid and src/framebuffer/link is kext-safe: no IOKit, no allocation, no
// exceptions, no RTTI, no STL, no floating point. Structures are plain data owned by the caller. DisplayInfo and
// ModeList are several KiB, so kernel callers must allocate them on the heap, never on the stack.
//
// Serial numbers are deliberately not extracted: macOS reads them from the raw EDID itself, and nothing in this
// driver needs one.

#ifndef RYZENTOSH_GPU_EDID_TYPES_H
#define RYZENTOSH_GPU_EDID_TYPES_H

#include <stddef.h>
#include <stdint.h>

namespace rgpu {

// One video timing. Vertical values are per frame, so interlaced formats hold both fields.
struct Timing {
    uint64_t pixelClockHz;
    uint16_t hActive;
    uint16_t hFrontPorch;
    uint16_t hSyncWidth;
    uint16_t hBlank;
    uint16_t vActive;
    uint16_t vFrontPorch;
    uint16_t vSyncWidth;
    uint16_t vBlank;
    bool hSyncPositive;
    bool vSyncPositive;
    bool interlaced;
};

constexpr uint32_t hTotal(const Timing &t) { return static_cast<uint32_t>(t.hActive) + t.hBlank; }
constexpr uint32_t vTotal(const Timing &t) { return static_cast<uint32_t>(t.vActive) + t.vBlank; }

// Vertical refresh in mHz, rounded to nearest. Interlaced formats report the field rate. 0 if the timing is unusable.
uint32_t refreshMilliHz(const Timing &t);

// Line rate in Hz, rounded to nearest. 0 if the timing is unusable.
uint32_t lineRateHz(const Timing &t);

// Internally consistent: a nonzero clock, nonzero active and blanking, and sync pulses inside the blanking interval.
bool isUsable(const Timing &t);

// Same signal: equal geometry, sync and scan type, and pixel clocks within 1 kHz of each other.
bool sameTiming(const Timing &a, const Timing &b);

// Where a timing was declared. One mode can have several sources after deduplication.
enum TimingSource : uint16_t {
    kSourceEstablished = 1u << 0,  // base block, established timings I/II/III
    kSourceStandard = 1u << 1,     // base block, standard timings
    kSourceBaseDetailed = 1u << 2, // base block, detailed timing descriptor
    kSourceCvtCode = 1u << 3,      // base block, CVT 3-byte code
    kSourceCtaVic = 1u << 4,       // CTA-861 short video descriptor
    kSourceCtaDetailed = 1u << 5,  // CTA-861 detailed timing descriptor
    kSourceHdmiVic = 1u << 6,      // HDMI 1.4 vendor block
    kSourceDisplayId = 1u << 7,    // DisplayID timing
    kSourceAlternate = 1u << 8,    // 1000/1001 partner of a CTA-861 format, not declared by itself
};

enum TimingFlags : uint16_t {
    kTimingPreferred = 1u << 0,      // the display marks it preferred
    kTimingNative = 1u << 1,         // CTA-861 native bit
    kTimingYcbcr420Only = 1u << 2,   // listed in the YCbCr 4:2:0 video block
    kTimingYcbcr420Also = 1u << 3,   // listed in the YCbCr 4:2:0 capability map
    kTimingFractionalRate = 1u << 4, // the 1000/1001 variant of a CTA-861 format
};

struct DeclaredTiming {
    Timing timing;
    uint16_t sources; // TimingSource bits
    uint16_t flags;   // TimingFlags bits
    uint8_t vic;      // CTA-861 VIC, or 0
};

// HDR static metadata block (CTA-861). The raw codes are kept because the HDR infoframe needs the same values.
enum HdrEotf : uint8_t {
    kEotfSdrGamma = 1u << 0,
    kEotfHdrGamma = 1u << 1,
    kEotfPq = 1u << 2,
    kEotfHlg = 1u << 3,
};

struct HdrStaticMetadata {
    bool present;
    uint8_t eotfs;         // HdrEotf bits
    uint8_t metadataTypes; // bit 0: static metadata type 1
    uint8_t maxLuminanceCode;
    uint8_t maxFrameAverageCode;
    uint8_t minLuminanceCode;
    uint32_t maxLuminanceMilliNits; // 0 = not stated
    uint32_t maxFrameAverageMilliNits;
    uint32_t minLuminanceMicroNits;
};

// Colorimetry block (CTA-861), first payload byte, plus DCI-P3 from the second.
enum ColorimetryFlags : uint16_t {
    kColorXvYcc601 = 1u << 0,
    kColorXvYcc709 = 1u << 1,
    kColorSYcc601 = 1u << 2,
    kColorOpYcc601 = 1u << 3,
    kColorOpRgb = 1u << 4,
    kColorBt2020cYcc = 1u << 5,
    kColorBt2020Ycc = 1u << 6,
    kColorBt2020Rgb = 1u << 7,
    kColorDciP3 = 1u << 15,
};

struct VideoCapability {
    bool present;
    bool rgbQuantSelectable;
    bool yccQuantSelectable;
    uint8_t ptScan; // 0 no data, 1 always overscanned, 2 always underscanned, 3 both
    uint8_t itScan;
    uint8_t ceScan;
};

enum DeepColorFlags : uint8_t {
    kDeepColor30 = 1u << 0,
    kDeepColor36 = 1u << 1,
    kDeepColor48 = 1u << 2,
    kDeepColorYcbcr444 = 1u << 3,
};

// HDMI 1.4 vendor block (OUI 00-0C-03).
struct HdmiVendor {
    bool present;
    bool supportsAi;
    uint8_t deepColor; // DeepColorFlags bits
    uint16_t maxTmdsMHz;
};

// FRL rates as HDMI 2.1 numbers them (Max_FRL_Rate and SCDC FRL_Rate).
enum class FrlRate : uint8_t {
    None = 0,
    R3x3 = 1,
    R6x3 = 2,
    R6x4 = 3,
    R8x4 = 4,
    R10x4 = 5,
    R12x4 = 6,
};

// HDMI Forum block (OUI C4-5D-D8, HF-VSDB or HF-SCDB).
struct HdmiForum {
    bool present;
    uint8_t version;
    uint16_t maxTmdsMHz; // 0 = no more than HDMI 1.4
    bool scdcPresent;
    bool readRequestCapable;
    bool scrambleBelow340; // LTE_340Mcsc_scramble
    FrlRate maxFrlRate;
    uint8_t ycbcr420DeepColor; // DeepColorFlags bits (30, 36, 48)
    bool fastVactive;
    bool allm;
    bool negativeMvrr;
    bool cinemaVrr;
    uint16_t vrrMinHz; // 0 = no HDMI VRR
    uint16_t vrrMaxHz;
    bool dsc12;
    bool dscNative420;
    bool dscAllBpp;
    bool dsc10bpc;
    bool dsc12bpc;
    uint8_t dscMaxSlicesCode;
    FrlRate dscMaxFrlRate;
    uint8_t dscTotalChunkKBytes;
};

// AMD vendor block (OUI 00-00-1A).
struct AmdVendor {
    bool present;
    uint8_t version;
    uint8_t featureCaps;
    bool freeSync; // feature bit 0: the display varies its refresh rate
    uint16_t minRefreshHz;
    uint16_t maxRefreshHz;
};

struct RangeLimits {
    bool present;
    uint16_t minVerticalHz;
    uint16_t maxVerticalHz;
    uint16_t minHorizontalKHz;
    uint16_t maxHorizontalKHz;
    uint16_t maxPixelClockMHz;
    uint8_t timingSupport; // byte 10: 0 default GTF, 1 range limits only, 2 secondary GTF, 4 CVT
};

// DisplayID dynamic video timing range limits (DisplayID 2.x block 0x25).
struct DynamicRange {
    bool present;
    bool seamless;
    uint16_t minVerticalHz;
    uint16_t maxVerticalHz;
    uint64_t minPixelClockHz;
    uint64_t maxPixelClockHz;
};

struct DisplayIdInfo {
    bool present;
    uint8_t version; // 0x12 = 1.2, 0x20 = 2.0
    uint8_t productType;
    uint16_t nativeWidth;
    uint16_t nativeHeight;
    bool adaptiveSyncBlock; // block 0x2B seen (not decoded yet)
    bool tiledBlock;        // block 0x12 or 0x28 seen (not decoded yet)
    DynamicRange dynamicRange;
};

struct AudioFormat {
    uint8_t code; // CTA-861 audio format code, 1 = LPCM
    uint8_t maxChannels;
    uint8_t sampleRates; // bit 0: 32 kHz ... bit 6: 192 kHz
    uint8_t detail;      // LPCM: bit 0: 16 bit, bit 1: 20 bit, bit 2: 24 bit
};

struct Chromaticity { // 10-bit fractions, value / 1024
    uint16_t redX, redY, greenX, greenY, blueX, blueY, whiteX, whiteY;
};

enum class DigitalInterface : uint8_t { Undefined = 0, Dvi = 1, HdmiA = 2, HdmiB = 3, Mddi = 4, DisplayPort = 5 };

enum ParseWarnings : uint32_t {
    kWarnTruncated = 1u << 0,          // fewer blocks than the EDID declares
    kWarnExtensionChecksum = 1u << 1,  // an extension block was skipped for its checksum
    kWarnUnknownExtension = 1u << 2,   // an extension tag this parser doesn't know
    kWarnBadDataBlock = 1u << 3,       // a malformed CTA-861 or DisplayID data block was skipped
    kWarnUnusableTiming = 1u << 4,     // a timing failed isUsable()
    kWarnTooManyTimings = 1u << 5,     // timings were dropped for space
    kWarnUnknownVic = 1u << 6,         // a VIC without a timing in our table
    kWarnUnlistedVic = 1u << 7,        // a pixel-repeated SD VIC, which is never offered as a mode
    kWarnUnsupportedBlock = 1u << 8,   // a block type this parser doesn't decode
    kWarnBaseChecksum = 1u << 9,       // the base block checksum was wrong (only with kAllowBadBaseChecksum)
};

constexpr size_t kMaxDeclaredTimings = 192;
constexpr size_t kMaxAudioFormats = 16;
constexpr size_t kMaxSvds = 128; // more than one 128-byte extension can hold

struct DisplayInfo {
    // Base block
    uint8_t edidVersion;
    uint8_t edidRevision;
    char manufacturer[4]; // three-letter PNP id
    uint16_t productCode;
    uint8_t manufactureWeek;
    uint16_t manufactureYear;
    bool digital;
    uint8_t bitsPerColor; // 0 = undefined
    DigitalInterface interface;
    uint8_t widthCm;
    uint8_t heightCm;
    uint16_t gammaX100; // 0 = not stated
    bool continuousFrequency;
    bool preferredIsNative; // EDID 1.4: the first detailed timing is native and preferred; 1.3: it is preferred
    bool srgbDefault;
    Chromaticity chromaticity;
    char productName[14];
    RangeLimits range;

    // CTA-861 extension
    bool ctaPresent;
    uint8_t ctaRevision;
    bool basicAudio;
    bool ycbcr444;
    bool ycbcr422;
    bool underscanIt;
    uint8_t audioCount;
    AudioFormat audio[kMaxAudioFormats];
    uint32_t speakerAllocation;
    HdrStaticMetadata hdr;
    uint16_t colorimetry; // ColorimetryFlags bits
    VideoCapability videoCapability;
    HdmiVendor hdmi;
    HdmiForum hdmiForum;
    AmdVendor amd;
    bool dolbyVision;
    bool hdr10Plus;

    // DisplayID extension
    DisplayIdInfo displayId;

    // Every timing the display declares, in declaration order, not deduplicated.
    uint16_t timingCount;
    DeclaredTiming timings[kMaxDeclaredTimings];

    uint32_t warnings; // ParseWarnings bits
    uint8_t blocksParsed;
    uint8_t extensionsDeclared;
};

} // namespace rgpu

#endif
