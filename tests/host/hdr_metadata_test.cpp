// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The expected payload is the HDR_OUTPUT_METADATA property that KWin set on the reference monitor in bridge 0005
// (RB-0006 section 8): the same bytes on DisplayPort and on HDMI. The packet framing is from CTA-861 and DisplayPort.

#include "check.h"
#include "synthetic_edid.h"

#include "../../src/framebuffer/color/HdrMetadata.h"
#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../tools/edidtool/linux_capture.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <utility>

using namespace rgpu;

namespace {

// Without the property's leading 32-bit type and its trailing padding.
constexpr uint8_t kLinuxPayload[kHdrPayloadSize] = {
    0x02, 0x00, 0x48, 0x8a, 0x08, 0x39, 0x34, 0x21, 0xaa, 0x9b, 0x96, 0x19, 0xfc,
    0x08, 0x13, 0x3d, 0x42, 0x40, 0x5b, 0x02, 0x00, 0x00, 0x5b, 0x02, 0x14, 0x01,
};

HdrMetadata linuxMetadata()
{
    DisplayInfo info{};
    info.hdr.present = true;
    info.hdr.maxLuminanceMilliNits = 603666;
    info.hdr.maxFrameAverageMilliNits = 276800;
    return hdrMetadataForDisplay(info, Eotf::Pq);
}

bool equal(const HdrMetadata &a, const HdrMetadata &b)
{
    uint8_t x[kHdmiHdrPacketSize], y[kHdmiHdrPacketSize];
    buildHdmiHdrInfoframe(a, x);
    buildHdmiHdrInfoframe(b, y);
    return std::memcmp(x, y, sizeof(x)) == 0;
}

} // namespace

TEST(hdr_hdmi_infoframe)
{
    uint8_t p[kHdmiHdrPacketSize];
    buildHdmiHdrInfoframe(linuxMetadata(), p);
    CHECK_EQ(p[0], 0x87);
    CHECK_EQ(p[1], 1);
    CHECK_EQ(p[2], 26);
    CHECK(std::memcmp(p + 4, kLinuxPayload, kHdrPayloadSize) == 0);
    uint8_t sum = 0;
    for (const uint8_t b : p)
        sum = static_cast<uint8_t>(sum + b);
    CHECK_EQ(sum, 0);
    CHECK(p[3] != 0);
}

TEST(hdr_dp_sdp)
{
    uint8_t p[kDpHdrSdpSize];
    buildDpHdrSdp(linuxMetadata(), p);
    const uint8_t header[] = {0x00, 0x87, 0x1d, 0x4c, 0x01, 0x1a};
    CHECK(std::memcmp(p, header, sizeof(header)) == 0);
    CHECK(std::memcmp(p + 6, kLinuxPayload, kHdrPayloadSize) == 0);
    for (size_t i = 6 + kHdrPayloadSize; i < kDpHdrSdpSize; i++)
        CHECK_EQ(p[i], 0);
}

TEST(hdr_round_trip)
{
    HdrMetadata m{};
    m.eotf = Eotf::Hlg;
    for (unsigned i = 0; i < 3; i++) {
        m.primaryX[i] = static_cast<uint16_t>(0x1234 + 0x1111 * i);
        m.primaryY[i] = static_cast<uint16_t>(0xfedc - 0x1111 * i);
    }
    m.whiteX = 0x0102;
    m.whiteY = 0x0304;
    m.maxMasteringNits = 0xffff;
    m.minMasteringTenThousandthNits = 1;
    m.maxContentLightNits = 0x00ff;
    m.maxFrameAverageNits = 0xff00;
    uint8_t hdmi[kHdmiHdrPacketSize], dp[kDpHdrSdpSize];
    buildHdmiHdrInfoframe(m, hdmi);
    buildDpHdrSdp(m, dp);
    HdrMetadata a{}, b{};
    CHECK(parseHdmiHdrInfoframe(hdmi, sizeof(hdmi), &a));
    CHECK(parseDpHdrSdp(dp, sizeof(dp), &b));
    CHECK(a.eotf == Eotf::Hlg && a.maxMasteringNits == 0xffff && a.minMasteringTenThousandthNits == 1);
    CHECK(a.primaryX[2] == m.primaryX[2] && a.primaryY[1] == m.primaryY[1] && a.whiteY == 0x0304);
    CHECK(a.maxContentLightNits == 0x00ff && a.maxFrameAverageNits == 0xff00);
    CHECK(equal(a, m) && equal(b, m));
}

TEST(hdr_parse_rejects_damage)
{
    uint8_t good[kHdmiHdrPacketSize], dp[kDpHdrSdpSize];
    buildHdmiHdrInfoframe(linuxMetadata(), good);
    buildDpHdrSdp(linuxMetadata(), dp);
    HdrMetadata m{};
    CHECK(!parseHdmiHdrInfoframe(good, kHdmiHdrPacketSize - 1, &m));
    CHECK(!parseHdmiHdrInfoframe(nullptr, kHdmiHdrPacketSize, &m));
    CHECK(!parseDpHdrSdp(dp, kDpHdrSdpSize - 1, &m));
    CHECK(!parseDpHdrSdp(nullptr, kDpHdrSdpSize, &m));
    for (size_t i = 0; i < kHdmiHdrPacketSize; i++) { // any single changed byte breaks the checksum or the header
        uint8_t bad[kHdmiHdrPacketSize];
        std::memcpy(bad, good, sizeof(bad));
        bad[i] ^= 0x10;
        CHECK(!parseHdmiHdrInfoframe(bad, sizeof(bad), &m));
    }
    for (size_t i = 0; i < 6; i++) {
        uint8_t bad[kDpHdrSdpSize];
        std::memcpy(bad, dp, sizeof(bad));
        bad[i] ^= 0x01;
        CHECK(!parseDpHdrSdp(bad, sizeof(bad), &m));
    }
    CHECK(!parseHdmiHdrInfoframe(good, sizeof(good), nullptr));
    CHECK(!parseDpHdrSdp(dp, sizeof(dp), nullptr));
    // A wrong header with a checksum that fits it: type, version or length.
    for (size_t i = 0; i < 3; i++) {
        uint8_t bad[kHdmiHdrPacketSize];
        std::memcpy(bad, good, sizeof(bad));
        bad[i] = static_cast<uint8_t>(bad[i] + 1);
        bad[3] = static_cast<uint8_t>(bad[3] - 1);
        CHECK(!parseHdmiHdrInfoframe(bad, sizeof(bad), &m));
    }
    // A payload this code doesn't know: EOTF above 3, or another metadata type. Reserved bits are rejected alike.
    uint8_t other[kDpHdrSdpSize];
    std::memcpy(other, dp, sizeof(other));
    other[6] = 4;
    CHECK(!parseDpHdrSdp(other, sizeof(other), &m));
    other[6] = 2;
    other[7] = 1;
    CHECK(!parseDpHdrSdp(other, sizeof(other), &m));
    other[7] = 8; // a reserved bit of the descriptor id byte
    CHECK(!parseDpHdrSdp(other, sizeof(other), &m));
    other[7] = 0;
    CHECK(parseDpHdrSdp(other, sizeof(other), &m)); // the packet is fine again
    other[6] = 2 | 8;
    CHECK(!parseDpHdrSdp(other, sizeof(other), &m));
}

TEST(hdr_values_saturate_and_default)
{
    DisplayInfo info{};
    HdrMetadata m = hdrMetadataForDisplay(info, Eotf::Pq);
    CHECK_EQ(m.maxMasteringNits, 0); // nothing stated: unknown
    CHECK_EQ(m.maxFrameAverageNits, 0);
    CHECK(m.eotf == Eotf::Pq);
    CHECK(hdrMetadataForDisplay(info, Eotf::Hlg).eotf == Eotf::Hlg); // the caller's choice, not always PQ
    info.hdr.maxLuminanceMilliNits = 600000; // without the block its fields mean nothing
    info.hdr.maxFrameAverageMilliNits = 300000;
    info.hdr.minLuminanceMicroNits = 500;
    m = hdrMetadataForDisplay(info, Eotf::Pq);
    CHECK_EQ(m.maxMasteringNits, 0);
    CHECK_EQ(m.maxContentLightNits, 0);
    CHECK_EQ(m.maxFrameAverageNits, 0);
    CHECK_EQ(m.minMasteringTenThousandthNits, 0);
    info.hdr.present = true;
    info.hdr.maxLuminanceMilliNits = 0xffffffff;
    info.hdr.minLuminanceMicroNits = 500; // 0.0005 nits
    m = hdrMetadataForDisplay(info, Eotf::Pq);
    CHECK_EQ(m.maxMasteringNits, 65535); // 4294967 nits saturates
    CHECK_EQ(m.minMasteringTenThousandthNits, 5);
    // Every field is 16 bits wide and clamps instead of wrapping.
    info.hdr.minLuminanceMicroNits = 6553600; // 65536 ten-thousandths, one too many
    info.hdr.maxFrameAverageMilliNits = 65536000; // 65536 nits
    m = hdrMetadataForDisplay(info, Eotf::Pq);
    CHECK_EQ(m.minMasteringTenThousandthNits, 65535);
    CHECK_EQ(m.maxFrameAverageNits, 65535);
    info.hdr.minLuminanceMicroNits = 6553500;
    info.hdr.maxFrameAverageMilliNits = 65535999;
    m = hdrMetadataForDisplay(info, Eotf::Pq);
    CHECK_EQ(m.minMasteringTenThousandthNits, 65535);
    CHECK_EQ(m.maxFrameAverageNits, 65535);
    // Below one unit the minimum is cut, not rounded.
    for (const auto &[micro, units] : {std::pair<uint32_t, int>{0, 0}, {49, 0}, {50, 0}, {99, 0}, {100, 1}, {199, 1}, {200, 2}}) {
        info.hdr.minLuminanceMicroNits = micro;
        CHECK_EQ(hdrMetadataForDisplay(info, Eotf::Pq).minMasteringTenThousandthNits, units);
    }
    info.hdr.minLuminanceMicroNits = 6553400;
    m = hdrMetadataForDisplay(info, Eotf::Pq);
    CHECK_EQ(m.minMasteringTenThousandthNits, 65534);
}

TEST(hdr_ground_truth)
{
    const char *dir = std::getenv("RYZENTOSH_BRIDGE_DIR");
    if (!dir || !*dir) {
        recordSkip("RYZENTOSH_BRIDGE_DIR is not set");
        return;
    }
    const std::string root = dir;
    for (const char *edid : {"/A-dgpu-dp/edid.bin", "/B-dgpu-hdmi/edid.bin"}) {
        const auto bytes = capture::readFile(root + edid);
        auto info = std::make_unique<DisplayInfo>();
        CHECK(parseEdid(bytes.data(), bytes.size(), 0, info.get()) == EdidError::None);
        uint8_t p[kHdmiHdrPacketSize];
        buildHdmiHdrInfoframe(hdrMetadataForDisplay(*info, Eotf::Pq), p);
        for (size_t i = 0; i < kHdrPayloadSize; i++)
            CHECK_EQ(p[4 + i], kLinuxPayload[i]);
    }
}
