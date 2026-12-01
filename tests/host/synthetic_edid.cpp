// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "synthetic_edid.h"

#include <cstring>

namespace synthetic {
namespace {

uint8_t lo(uint32_t v) { return static_cast<uint8_t>(v & 0xff); }
uint8_t hi(uint32_t v) { return static_cast<uint8_t>((v >> 8) & 0xff); }

void push16(Bytes *b, uint32_t v)
{
    b->push_back(lo(v));
    b->push_back(hi(v));
}

const rgpu::Timing k1440p60 = timing(241500, 2560, 48, 32, 2720, 1440, 3, 5, 1481, true, false);
const rgpu::Timing k1440p144 = timing(593750, 2560, 48, 32, 2720, 1440, 3, 5, 1516, true, false);
const rgpu::Timing k1440p120 = timing(497750, 2560, 48, 32, 2720, 1440, 3, 5, 1525, true, false);
const rgpu::Timing k1440p240 = timing(1056750, 2560, 48, 32, 2720, 1440, 3, 5, 1619, true, false);

const Bytes kHdrBlock = {0x05, 0x01, 115, 79, 1};          // SDR gamma + PQ, type 1, 604 / 277 nits
const Bytes kAmdBlock = {0x1a, 0x00, 0x00, 0x03, 0x03, 48, 240, 0x00, 0xa0, 115, 1, 115, 1, 240, 0x00, 0, 0, 0, 0, 0};
const Bytes kColorimetry = {0xc0, 0x00};                   // BT.2020 YCC and RGB
const Bytes kVideoCapability = {0x4a};
const Bytes kAudio = {0x0f, 0x7f, 0x07};
const Bytes kSpeakers = {0x01, 0x00, 0x00};

} // namespace

rgpu::Timing timing(uint32_t clockKHz, uint16_t ha, uint16_t hf, uint16_t hs, uint16_t ht, uint16_t va, uint16_t vf,
                    uint16_t vs, uint16_t vt, bool hp, bool vp)
{
    rgpu::Timing t{};
    t.pixelClockHz = static_cast<uint64_t>(clockKHz) * 1000;
    t.hActive = ha;
    t.hFrontPorch = hf;
    t.hSyncWidth = hs;
    t.hBlank = static_cast<uint16_t>(ht - ha);
    t.vActive = va;
    t.vFrontPorch = vf;
    t.vSyncWidth = vs;
    t.vBlank = static_cast<uint16_t>(vt - va);
    t.hSyncPositive = hp;
    t.vSyncPositive = vp;
    return t;
}

void fixChecksum(Bytes *block, size_t offset)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < 127; i++)
        sum = static_cast<uint8_t>(sum + (*block)[offset + i]);
    (*block)[offset + 127] = static_cast<uint8_t>(0u - sum);
}

Bytes join(const std::vector<Bytes> &parts)
{
    Bytes all;
    for (const Bytes &p : parts)
        all.insert(all.end(), p.begin(), p.end());
    return all;
}

Bytes detailed(const rgpu::Timing &t)
{
    Bytes d(18, 0);
    const uint32_t clock = static_cast<uint32_t>(t.pixelClockHz / 10000);
    // Interlaced descriptors hold one field.
    const uint16_t va = t.interlaced ? t.vActive / 2 : t.vActive;
    const uint16_t vb = t.interlaced ? (t.vBlank - 1) / 2 : t.vBlank;
    const uint16_t vf = t.interlaced ? t.vFrontPorch / 2 : t.vFrontPorch;
    const uint16_t vs = t.interlaced ? t.vSyncWidth / 2 : t.vSyncWidth;
    d[0] = lo(clock);
    d[1] = hi(clock);
    d[2] = lo(t.hActive);
    d[3] = lo(t.hBlank);
    d[4] = static_cast<uint8_t>((hi(t.hActive) << 4) | hi(t.hBlank));
    d[5] = lo(va);
    d[6] = lo(vb);
    d[7] = static_cast<uint8_t>((hi(va) << 4) | hi(vb));
    d[8] = lo(t.hFrontPorch);
    d[9] = lo(t.hSyncWidth);
    d[10] = static_cast<uint8_t>(((vf & 0xf) << 4) | (vs & 0xf));
    d[11] = static_cast<uint8_t>((hi(t.hFrontPorch) << 6) | (hi(t.hSyncWidth) << 4) | ((vf >> 4) << 2) | (vs >> 4));
    d[17] = static_cast<uint8_t>(0x18 | (t.vSyncPositive ? 4 : 0) | (t.hSyncPositive ? 2 : 0)
                                 | (t.interlaced ? 0x80 : 0));
    return d;
}

Bytes nameDescriptor(const char *name)
{
    Bytes d = {0, 0, 0, 0xfc, 0};
    for (size_t i = 0; i < 13; i++)
        d.push_back(i < std::strlen(name) ? static_cast<uint8_t>(name[i]) : (i == std::strlen(name) ? 0x0a : 0x20));
    return d;
}

Bytes rangeDescriptor(uint8_t minV, uint8_t maxV, uint8_t minH, uint8_t maxH, uint8_t clock10MHz, uint8_t offsets,
                      uint8_t support)
{
    return {0, 0, 0, 0xfd, offsets, minV, maxV, minH, maxH, clock10MHz, support, 0x0a, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20};
}

Bytes base(const BaseOptions &o)
{
    Bytes b = {0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00};
    b.push_back(0x4a); // "RYZ": R=18, Y=25, Z=26
    b.push_back(0x3a);
    b[8] = static_cast<uint8_t>((18 << 2) | (25 >> 3));
    b[9] = static_cast<uint8_t>((25 << 5) | 26);
    push16(&b, 0x1234);
    for (int i = 0; i < 4; i++)
        b.push_back(0); // no serial number
    b.push_back(1);
    b.push_back(36); // 2026
    b.push_back(1);
    b.push_back(o.revision);
    b.push_back(o.input);
    b.push_back(59);
    b.push_back(33);
    b.push_back(120);
    b.push_back(o.features);
    const Bytes chroma = {0xee, 0x91, 0xa3, 0x54, 0x4c, 0x99, 0x26, 0x0f, 0x50, 0x54};
    b.insert(b.end(), chroma.begin(), chroma.end());
    b.insert(b.end(), o.established, o.established + 3);
    for (size_t i = 0; i < 16; i++)
        b.push_back(i < o.standard.size() ? o.standard[i] : 0x01);
    for (size_t i = 0; i < 4; i++) {
        Bytes d = i < o.descriptors.size() ? o.descriptors[i] : Bytes{0, 0, 0, 0x10};
        d.resize(18, 0);
        b.insert(b.end(), d.begin(), d.end());
    }
    b.push_back(o.extensions);
    b.push_back(0);
    fixChecksum(&b, 0);
    return b;
}

Bytes dataBlock(uint8_t tag, const Bytes &payload)
{
    Bytes b = {static_cast<uint8_t>((tag << 5) | payload.size())};
    b.insert(b.end(), payload.begin(), payload.end());
    return b;
}

Bytes extendedBlock(uint8_t extendedTag, const Bytes &payload)
{
    Bytes p = {extendedTag};
    p.insert(p.end(), payload.begin(), payload.end());
    return dataBlock(7, p);
}

Bytes cta(uint8_t flags, const std::vector<Bytes> &dataBlocks, const std::vector<Bytes> &timings)
{
    Bytes b = {0x02, 0x03, 0x00, flags};
    for (const Bytes &d : dataBlocks)
        b.insert(b.end(), d.begin(), d.end());
    b[2] = static_cast<uint8_t>(b.size());
    for (const Bytes &t : timings)
        b.insert(b.end(), t.begin(), t.end());
    b.resize(128, 0);
    fixChecksum(&b, 0);
    return b;
}

Bytes displayIdBlock(uint8_t tag, uint8_t revision, const Bytes &payload)
{
    Bytes b = {tag, revision, static_cast<uint8_t>(payload.size())};
    b.insert(b.end(), payload.begin(), payload.end());
    return b;
}

Bytes displayIdDetailed(const rgpu::Timing &t, bool preferred, uint32_t clockUnitHz)
{
    const uint32_t clock = static_cast<uint32_t>(t.pixelClockHz / clockUnitHz) - 1;
    Bytes b = {lo(clock), hi(clock), static_cast<uint8_t>(clock >> 16), static_cast<uint8_t>(preferred ? 0x84 : 0x04)};
    push16(&b, t.hActive - 1u);
    push16(&b, t.hBlank - 1u);
    push16(&b, (t.hFrontPorch - 1u) | (t.hSyncPositive ? 0x8000u : 0u));
    push16(&b, t.hSyncWidth - 1u);
    push16(&b, t.vActive - 1u);
    push16(&b, t.vBlank - 1u);
    push16(&b, (t.vFrontPorch - 1u) | (t.vSyncPositive ? 0x8000u : 0u));
    push16(&b, t.vSyncWidth - 1u);
    return b;
}

Bytes displayId(uint8_t version, const std::vector<Bytes> &blocks)
{
    const Bytes data = join(blocks);
    Bytes b = {0x70, version, static_cast<uint8_t>(data.size()), 0x03, 0x00};
    b.insert(b.end(), data.begin(), data.end());
    uint8_t sum = 0;
    for (size_t i = 1; i < b.size(); i++)
        sum = static_cast<uint8_t>(sum + b[i]);
    b.push_back(static_cast<uint8_t>(0u - sum));
    b.resize(128, 0);
    fixChecksum(&b, 0);
    return b;
}

Bytes referenceDisplayPort()
{
    BaseOptions o;
    o.input = 0xc5; // 12 bpc, DisplayPort
    o.features = 0x01;
    o.established[0] = 0x21; // 640x480@60, 800x600@60
    o.established[1] = 0x09; // 1024x768@60, 1280x1024@75
    o.standard = {0xd1, 0xc0, 0x61, 0x40, 0x45, 0x40, 0x31, 0x40};
    o.descriptors = {detailed(k1440p60), rangeDescriptor(48, 240, 135, 135, 106, 0x0c, 0x01), nameDescriptor("SYNTH DP")};
    o.extensions = 2;
    const Bytes ext = cta(0x73,
                          {dataBlock(1, kAudio), dataBlock(4, kSpeakers), dataBlock(2, {63}),
                           extendedBlock(0, kVideoCapability), extendedBlock(5, kColorimetry),
                           extendedBlock(6, kHdrBlock), dataBlock(3, kAmdBlock)},
                          {detailed(k1440p144), detailed(k1440p120)});
    const Bytes did = displayId(0x12, {displayIdBlock(0x01, 0, {0x10, 0x17, 0x09, 0x0d, 0x00, 0x0a, 0xa0, 0x05, 0, 0, 0, 0}),
                                       displayIdBlock(0x03, 0, displayIdDetailed(k1440p240, true, 10000))});
    return join({base(o), ext, did});
}

Bytes referenceHdmi()
{
    BaseOptions o;
    o.revision = 3;
    o.input = 0x80;
    o.features = 0x08;
    o.established[0] = 0x21;
    o.established[1] = 0x09;
    o.standard = {0xd1, 0xc0, 0x81, 0xc0, 0x61, 0x40};
    o.descriptors = {detailed(k1440p60), rangeDescriptor(48, 240, 30, 255, 106, 0, 0), nameDescriptor("SYNTH HDMI")};
    o.extensions = 3;
    Bytes blockMap(128, 0);
    blockMap[0] = 0xf0;
    blockMap[1] = 0x02;
    blockMap[2] = 0x70;
    fixChecksum(&blockMap, 0);
    const Bytes ext = cta(
        0x73,
        {dataBlock(2, {97, 96, 95, 94, 93, 31, 18, 16, 4, 3, 1, 19, 63, 118}),
         dataBlock(1, kAudio), dataBlock(4, kSpeakers),
         dataBlock(3, {0x03, 0x0c, 0x00, 0x10, 0x00, 0xb8, 68, 0x20, 0x00, 0x60, 1, 2, 3}),
         dataBlock(3, {0xd8, 0x5d, 0xc4, 0x01, 120, 0x80, 0x63, 0x00, 48, 240}),
         extendedBlock(15, {0x03}), extendedBlock(0, kVideoCapability), extendedBlock(5, kColorimetry),
         extendedBlock(6, kHdrBlock)},
        {});
    // The second CTA block carries what no longer fits into the first.
    Bytes second = cta(0x00, {dataBlock(3, kAmdBlock)}, {detailed(k1440p144), detailed(k1440p120)});
    const Bytes did = displayId(0x12, {displayIdBlock(0x03, 0, displayIdDetailed(k1440p240, true, 10000))});
    o.extensions = 4;
    return join({base(o), blockMap, ext, second, did});
}

} // namespace synthetic
