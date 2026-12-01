// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// The expected links are what Linux 7.2 amdgpu used on the reference machine (RB-0006).

#include "check.h"
#include "synthetic_edid.h"

#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../src/framebuffer/link/LinkPlan.h"

#include <memory>

using namespace rgpu;

namespace {

// The reference monitor's DPCD: HBR3 x4, FEC, DSC 1.2 with 1/2/4/8 slices, 340 MPixel/s per slice, 2560 wide slices.
constexpr DpSink kSink = {DpRate::Hbr3, 4, true, true, 0x3b, 340, 2560, 12};

Timing rate1440(uint32_t clockKHz, uint16_t vt) { return synthetic::timing(clockKHz, 2560, 48, 32, 2720, 1440, 3, 5, vt, true, false); }

} // namespace

TEST(dp_links_match_linux)
{
    const Timing p60 = rate1440(241500, 1481), p120 = rate1440(497750, 1525), p144 = rate1440(593750, 1516),
                 p240 = rate1440(1056750, 1619);
    const Timing fhd60 = synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    const Timing fhd120 = synthetic::timing(297000, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    const Timing sxga75 = synthetic::timing(135000, 1280, 16, 144, 1688, 1024, 1, 3, 1066, true, true);
    const Timing xga = synthetic::timing(65000, 1024, 24, 136, 1344, 768, 3, 6, 806, false, false);
    const Timing svga = synthetic::timing(40000, 800, 40, 128, 1056, 600, 1, 4, 628, true, true);
    const Timing vga = synthetic::timing(25175, 640, 16, 96, 800, 480, 10, 2, 525, false, false);
    const struct {
        const Timing &t;
        uint8_t bpc;
        DpRate rate;
        uint8_t lanes;
        bool dsc;
    } rows[] = {
        {p60, 8, DpRate::Hbr, 4, false},    {p120, 8, DpRate::Hbr2, 4, false},  {p144, 8, DpRate::Hbr2, 4, false},
        {p240, 8, DpRate::Hbr3, 4, true},   {fhd60, 8, DpRate::Rbr, 4, false},  {fhd120, 8, DpRate::Hbr, 4, false},
        {sxga75, 8, DpRate::Rbr, 4, false}, {xga, 8, DpRate::Rbr, 2, false},    {svga, 8, DpRate::Rbr, 1, false},
        {vga, 8, DpRate::Rbr, 1, false},    {p60, 10, DpRate::Hbr, 4, false},   {p120, 10, DpRate::Hbr2, 4, false},
        {p240, 10, DpRate::Hbr3, 4, true},  {fhd60, 10, DpRate::Rbr, 4, false}, {fhd120, 10, DpRate::Hbr2, 4, false},
    };
    for (const auto &r : rows) {
        const DpLinkPlan plan = planDpLink(kSink, r.t, r.bpc);
        CHECK(plan.ok);
        CHECK(plan.rate == r.rate);
        CHECK_EQ(plan.lanes, r.lanes);
        CHECK_EQ(plan.dsc, r.dsc);
        CHECK(plan.availableBps >= plan.requiredBps);
    }
    const DpLinkPlan dsc = planDpLink(kSink, p240, 8);
    CHECK_EQ(dsc.dscBppX16, 256);
    CHECK_EQ(dsc.dscSlices, 4); // 4 slices of 640 pixels, as captured
}

TEST(fec_overhead_forces_dsc_at_240_hz)
{
    const Timing p240 = rate1440(1056750, 1619);
    DpSink sink = kSink;
    sink.fec = false; // without FEC the uncompressed 8 bpc mode fits HBR3 x4 (25.36 of 25.92 Gbit/s)
    const DpLinkPlan plan = planDpLink(sink, p240, 8);
    CHECK(plan.ok && !plan.dsc);
    CHECK(!planDpLink(sink, p240, 10).ok); // and DSC needs FEC
}

TEST(dp_sink_limits)
{
    const Timing p240 = rate1440(1056750, 1619);
    DpSink sink = kSink;
    sink.dsc = false;
    CHECK(!planDpLink(sink, p240, 8).ok);
    sink = kSink;
    sink.maxLanes = 2;
    const DpLinkPlan two = planDpLink(sink, p240, 8); // 12.57 Gbit/s leaves 11.9 bpp
    CHECK(two.ok && two.dsc);
    CHECK_EQ(two.dscBppX16, 190);
    sink.maxRate = DpRate::Hbr;
    CHECK(!planDpLink(sink, p240, 8).ok); // under 8 bpp
    sink = kSink;
    sink.dscMaxBpc = 8;
    CHECK(!planDpLink(sink, p240, 10).ok);
    sink = kSink;
    sink.dscSliceCaps = 0x01;
    CHECK(!planDpLink(sink, p240, 8).ok); // one slice can't carry 1056 MPixel/s
}

TEST(dsc_slices_divide_the_line)
{
    // 2560 wide needs 4 of the sink's 1/2/4/6/8 slices at 340 MPixel/s each; a 3840 line takes 4 at 1.2 GPixel/s.
    const Timing p240 = rate1440(1056750, 1619);
    CHECK_EQ(planDpLink(kSink, p240, 8).dscSlices, 4);
    DpSink sink = kSink;
    sink.dscSliceCaps = 0x30; // 6 and 8 only
    CHECK_EQ(planDpLink(sink, p240, 8).dscSlices, 8); // 2560 isn't divisible by 6
    const Timing wide = synthetic::timing(1200000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    CHECK_EQ(planDpLink(sink, wide, 8).dscSlices, 6);
    sink.dscSliceCaps = 0x10; // 6 only, and 2560 isn't divisible by it
    CHECK(!planDpLink(sink, p240, 8).ok);
    Timing interlaced = p240;
    interlaced.interlaced = true;
    CHECK(!planDpLink(kSink, interlaced, 8).ok);
}

TEST(dp_fec_margin)
{
    // Between 97 % (amdgpu) and 97.6 % (the standard) of HBR3 x4, 8 bpc: compressed, as amdgpu does.
    const DpLinkPlan between = planDpLink(kSink, rate1440(1050000, 1619), 8);
    CHECK(between.ok && between.dsc);
    const DpLinkPlan below = planDpLink(kSink, rate1440(1047000, 1619), 8);
    CHECK(below.ok && !below.dsc);
}

TEST(hdmi_links_match_linux)
{
    const auto edid = synthetic::referenceHdmi();
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(edid.data(), edid.size(), 0, info.get()) == EdidError::None);
    const HdmiSink sink = hdmiSink(*info);
    CHECK_EQ(sink.maxTmdsMHz, 600);
    CHECK(sink.scdc);
    const Timing uhd60 = synthetic::timing(594000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    const Timing uhd30 = synthetic::timing(297000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    const Timing uhd120 = synthetic::timing(1188000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    const Timing fhd120 = synthetic::timing(297000, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true);
    const struct {
        Timing t;
        uint8_t bpc;
        HdmiMode mode;
    } rows[] = {
        {rate1440(241500, 1481), 8, HdmiMode::Tmds},          {rate1440(497750, 1525), 8, HdmiMode::TmdsScrambled},
        {rate1440(593750, 1516), 8, HdmiMode::TmdsScrambled}, {rate1440(1056750, 1619), 8, HdmiMode::Frl},
        {uhd30, 8, HdmiMode::Tmds},                           {uhd60, 8, HdmiMode::TmdsScrambled},
        {uhd120, 8, HdmiMode::Frl},                           {rate1440(241500, 1481), 10, HdmiMode::Tmds},
        {rate1440(497750, 1525), 10, HdmiMode::Frl},          {rate1440(1056750, 1619), 10, HdmiMode::Frl},
        {fhd120, 10, HdmiMode::TmdsScrambled},                {fhd120, 8, HdmiMode::Tmds},
    };
    for (const auto &r : rows) {
        const HdmiLinkPlan plan = planHdmiLink(sink, r.t, r.bpc);
        CHECK(plan.mode == r.mode);
        CHECK(plan.ok);
    }
}

// A display that declares no TMDS limit gets single-link DVI's 165 MHz.
TEST(hdmi_default_tmds_limit)
{
    auto info = std::make_unique<DisplayInfo>();
    CHECK_EQ(hdmiSink(*info).maxTmdsMHz, 165);
    info->hdmi.maxTmdsMHz = 170;
    CHECK_EQ(hdmiSink(*info).maxTmdsMHz, 170);
}

TEST(hdmi_planner_says_no)
{
    // HDMI 1.4: 300 MHz TMDS, no HDMI Forum block. 1440p144 (594 MHz) must not be offered, even though it looks like FRL.
    HdmiSink old{300, false, FrlRate::None};
    const Timing p144 = rate1440(593750, 1516);
    CHECK(!planHdmiLink(old, p144, 8).ok);
    const Timing uhd30 = synthetic::timing(297000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    CHECK(planHdmiLink(old, uhd30, 8).ok);
    CHECK(!planHdmiLink(old, uhd30, 10).ok); // 371 Mcsc
    // A vendor block that claims 600 MHz without an HDMI Forum block: scrambling can't be set up.
    old.maxTmdsMHz = 600;
    CHECK(!planHdmiLink(old, p144, 8).ok);

    // hdmiSink() limits what such a display declares. 1920x1080@60 fits; 4K60 and 1440p144 don't.
    synthetic::BaseOptions o;
    o.revision = 3;
    o.extensions = 1;
    const synthetic::Bytes vendor = {0x03, 0x0c, 0x00, 0x10, 0x00, 0xb8, 120}; // 600 MHz, deep colour 30/36
    const synthetic::Bytes edid = synthetic::join({synthetic::base(o), synthetic::cta(0, {synthetic::dataBlock(3, vendor)}, {})});
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(edid.data(), edid.size(), 0, info.get()) == EdidError::None);
    const HdmiSink sink = hdmiSink(*info);
    CHECK_EQ(sink.maxTmdsMHz, 340);
    CHECK(!sink.scdc);
    CHECK(sink.maxFrl == FrlRate::None);
    CHECK(planHdmiLink(sink, synthetic::timing(148500, 1920, 88, 44, 2200, 1080, 4, 5, 1125, true, true), 8).ok);
    CHECK(!planHdmiLink(sink, p144, 8).ok);
    CHECK(!planHdmiLink(sink, synthetic::timing(594000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true), 8).ok);
}

// The four FRL rows of bridge 0005 (RB-0006 section 4), and where each one stops fitting.
TEST(frl_rates_match_linux)
{
    const auto edid = synthetic::referenceHdmi();
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(edid.data(), edid.size(), 0, info.get()) == EdidError::None);
    const HdmiSink sink = hdmiSink(*info);
    CHECK_EQ(static_cast<int>(sink.maxFrl), static_cast<int>(FrlRate::R12x4));
    const Timing uhd120 = synthetic::timing(1188000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    const struct {
        Timing t;
        uint8_t bpc;
        FrlRate rate;
        uint16_t borrowed;
    } rows[] = {
        {rate1440(1056750, 1619), 8, FrlRate::R8x4, 0},
        {uhd120, 8, FrlRate::R8x4, 116}, // only with 116 tri-bytes borrowed from the blanking
        {rate1440(497750, 1525), 10, FrlRate::R6x3, 0},
        {rate1440(1056750, 1619), 10, FrlRate::R10x4, 0},
        {uhd120, 10, FrlRate::R10x4, 145},
    };
    for (const auto &r : rows) {
        const HdmiLinkPlan plan = planHdmiLink(sink, r.t, r.bpc);
        CHECK(plan.ok && plan.mode == HdmiMode::Frl);
        CHECK_EQ(static_cast<int>(plan.frl), static_cast<int>(r.rate));
        CHECK_EQ(plan.frlBorrowed, r.borrowed);
        for (int rate = 1; rate < static_cast<int>(r.rate); rate++)
            CHECK(!frlFits(static_cast<FrlRate>(rate), r.t, r.bpc, kFrlAudioPacketsPerSecond).ok);
        HdmiSink limited = sink;
        limited.maxFrl = static_cast<FrlRate>(static_cast<int>(r.rate) - 1);
        CHECK(!planHdmiLink(limited, r.t, r.bpc).ok);
        limited = sink;
        limited.scdc = false;
        CHECK(!planHdmiLink(limited, r.t, r.bpc).ok);
    }
    // TMDS scrambling needs SCDC, plain TMDS doesn't.
    HdmiSink noScdc = sink;
    noScdc.scdc = false;
    CHECK(!planHdmiLink(noScdc, rate1440(497750, 1525), 8).ok);
    CHECK(planHdmiLink(noScdc, rate1440(241500, 1481), 8).ok);
}

TEST(frl_rules)
{
    const Timing uhd60 = synthetic::timing(594000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    // 10 bpc over 6G x3 would have to borrow 692 tri-bytes; the limit is 400.
    CHECK(!frlFits(FrlRate::R6x3, uhd60, 10, kFrlAudioPacketsPerSecond).ok);
    CHECK(frlFits(FrlRate::R6x4, uhd60, 10, kFrlAudioPacketsPerSecond).ok);
    // The blanking must hold 32 tri-bytes plus 32 for each audio packet.
    Timing narrow = uhd60;
    narrow.hBlank = 63;
    CHECK(!frlFits(FrlRate::R12x4, narrow, 8, 0).ok);
    narrow.hBlank = 64;
    CHECK(frlFits(FrlRate::R12x4, narrow, 8, 0).ok);
    CHECK(!frlFits(FrlRate::R12x4, narrow, 8, 768000).ok);
    // One rule decides each of these. 192,000 audio packets a second everywhere.
    const auto line = [](uint64_t clockHz, uint16_t hActive, uint16_t hBlank) {
        Timing t = synthetic::timing(100000, hActive, 8, 8, static_cast<uint16_t>(hActive + hBlank), 1440, 3, 5, 1481, true, false);
        t.pixelClockHz = clockHz;
        return t;
    };
    // Borrowing: 760 tri-bytes, the limit is 400 (capacity alone would allow it).
    CHECK(!frlFits(FrlRate::R6x4, line(950400000, 7680, 1120), 8, kFrlAudioPacketsPerSecond).ok);
    // Compression savings: without them this doesn't fit. 62 tri-bytes are borrowed.
    const FrlFit saving = frlFits(FrlRate::R6x3, line(664672800, 2560, 160), 8, kFrlAudioPacketsPerSecond);
    CHECK(saving.ok);
    CHECK_EQ(saving.borrowed, 62);
    // Capacity: nothing is borrowed beyond the limit, but the payload doesn't fit.
    CHECK(!frlFits(FrlRate::R6x4, line(966796800, 2560, 160), 8, kFrlAudioPacketsPerSecond).ok);
    // Frozen edges: the margin of 4 characters in the savings, the 7 in the reserve, the 1001/1000 audio tolerance. Each
    // of these fits if that one constant is dropped. (The blanking-time check is in frl_rule_edges.)
    CHECK(!frlFits(FrlRate::R6x3, line(680275899, 1920, 152), 8, kFrlAudioPacketsPerSecond).ok);
    CHECK(!frlFits(FrlRate::R6x3, line(538699698, 2560, 144), 10, kFrlAudioPacketsPerSecond).ok);
    CHECK(!frlFits(FrlRate::R3x3, line(77838136, 5120, 496), 8, kFrlAudioPacketsPerSecond).ok);
    // A clock that would overflow the arithmetic is refused.
    for (const uint64_t clock : {uint64_t{1} << 63, (uint64_t{1} << 40) + 1, ~uint64_t{0}}) {
        Timing t = uhd60;
        t.pixelClockHz = clock;
        CHECK(!frlFits(FrlRate::R12x4, t, 8, kFrlAudioPacketsPerSecond).ok);
    }
    // Nothing to send, unknown depths, unknown rates and interlaced timings don't fit.
    Timing none = uhd60;
    none.pixelClockHz = 0;
    CHECK(!frlFits(FrlRate::R12x4, none, 8, 0).ok);
    none = uhd60;
    none.hActive = 0;
    CHECK(!frlFits(FrlRate::R12x4, none, 8, 0).ok);
    none = uhd60;
    none.interlaced = true;
    CHECK(!frlFits(FrlRate::R12x4, none, 8, 0).ok);
    CHECK(!frlFits(FrlRate::R12x4, uhd60, 9, 0).ok);
    CHECK(!frlFits(FrlRate::None, uhd60, 8, 0).ok);
    CHECK(!frlFits(static_cast<FrlRate>(7), uhd60, 8, 0).ok);
}

// The fastest clock a rule allows, and that the next one up is refused. The numbers were computed with exact fractions
// in a separate script, not with frlFits. 192,000 audio packets a second everywhere.
TEST(frl_rule_edges)
{
    const struct {
        FrlRate rate;
        uint16_t hActive, hBlank;
        uint8_t bpc;
        uint64_t fastest;
        uint16_t borrowed;
        uint64_t stillRefused; // a clock that a weaker version of the rule would accept
    } rows[] = {
        // 1366 pixels at 10 bpc are 1707.5 tri-bytes. Counted as 1707, 532,928,614 to 533,126,140 Hz would fit.
        {FrlRate::R6x3, 1366, 80, 10, 532928613, 46, 533126140},
        // 154 blanking pixels at 10 bpc are 192.5 bytes: 193 are sent, 192 can be compressed away. Counted as 192 and 193,
        // 546,796,313 to 546,941,274 Hz would fit with either one.
        {FrlRate::R6x3, 1920, 154, 10, 546796312, 128, 546941274},
        // The blanking is 200 bytes at 10 bpc and 240 at 12. Counted as 160 (one per pixel), the limits would be
        // 537,369,557 and 595,303,789 Hz.
        {FrlRate::R6x3, 2560, 160, 10, 541239392, 136, 541239393},
        {FrlRate::R6x4, 2560, 160, 12, 602461750, 173, 602461751},
        // Half the compression savings would only allow 667,898,227 and 347,034,254 Hz.
        {FrlRate::R6x3, 2560, 160, 8, 674222706, 100, 674222707},
        {FrlRate::R3x3, 1920, 280, 8, 355721393, 185, 355721394},
        // The blanking's own time. Nothing else refuses these before 501,542,707 and 1,337,447,218 Hz.
        {FrlRate::R3x3, 320, 280, 8, 486741814, 160, 501542706},
        {FrlRate::R6x4, 320, 280, 8, 1297341206, 160, 1337447217},
        // 1366 pixels at 12 bpc are 2049 tri-bytes, 3073.5 characters. Counted as 3073, 468,503,838 Hz would fit.
        {FrlRate::R6x3, 1366, 160, 12, 468359283, 170, 468503838},
        // 400 tri-bytes may be borrowed, 401 may not. Nothing else refuses the next clock.
        {FrlRate::R6x4, 3840, 560, 10, 749574919, 400, 749574920},
        // The faster rates.
        {FrlRate::R8x4, 2560, 160, 10, 961626272, 136, 961626273},
        {FrlRate::R10x4, 2560, 160, 10, 1202032840, 136, 1202032841},
        {FrlRate::R12x4, 2560, 160, 10, 1442439408, 136, 1442439409},
    };
    for (const auto &r : rows) {
        Timing t = synthetic::timing(100000, r.hActive, 8, 8, static_cast<uint16_t>(r.hActive + r.hBlank), 1440, 3, 5, 1481, true, false);
        t.pixelClockHz = r.fastest;
        const FrlFit fit = frlFits(r.rate, t, r.bpc, kFrlAudioPacketsPerSecond);
        CHECK(fit.ok);
        CHECK_EQ(fit.borrowed, r.borrowed);
        for (const uint64_t clock : {r.fastest + 1, r.stillRefused}) {
            t.pixelClockHz = clock;
            CHECK(!frlFits(r.rate, t, r.bpc, kFrlAudioPacketsPerSecond).ok);
        }
    }
}

// At 390,390,000 Hz this line takes exactly one audio packet, at 1 Hz less a second one, and the blanking holds one.
TEST(frl_audio_packets_round_up)
{
    Timing t = synthetic::timing(390390, 1946, 8, 8, 2010, 1440, 3, 5, 1481, true, false);
    CHECK(frlFits(FrlRate::R6x3, t, 8, kFrlAudioPacketsPerSecond).ok);
    t.pixelClockHz--;
    CHECK(!frlFits(FrlRate::R6x3, t, 8, kFrlAudioPacketsPerSecond).ok);
    CHECK(frlFits(FrlRate::R6x3, t, 8, 0).ok);
    // The planner counts the audio: this mode would fit 6G x3 without it.
    t = synthetic::timing(400000, 2560, 8, 8, 2624, 1440, 3, 5, 1481, true, false);
    CHECK(frlFits(FrlRate::R6x3, t, 8, 0).ok);
    CHECK(!planHdmiLink(HdmiSink{300, true, FrlRate::R12x4}, t, 8).ok);
}

TEST(frl_depths)
{
    // A timing that would fit 12G x4 at any depth up to 255 bits, and whose blanking holds the audio at 1 bit.
    const Timing t = synthetic::timing(25000, 640, 16, 96, 1664, 480, 10, 2, 525, false, false);
    for (unsigned bits = 0; bits < 256; bits++)
        CHECK_EQ(frlFits(FrlRate::R12x4, t, static_cast<uint8_t>(bits), 0).ok, bits == 8 || bits == 10 || bits == 12 || bits == 16);
}

// A sink whose TMDS limit is low uses the slowest FRL rate, 3G x3, when that is enough.
TEST(frl_starts_at_the_slowest_rate)
{
    const HdmiSink sink{165, true, FrlRate::R12x4};
    const HdmiLinkPlan plan = planHdmiLink(sink, rate1440(241500, 1481), 8);
    CHECK(plan.ok && plan.mode == HdmiMode::Frl);
    CHECK_EQ(static_cast<int>(plan.frl), static_cast<int>(FrlRate::R3x3));
    CHECK_EQ(plan.frlBorrowed, 0);
    const HdmiSink only3{165, true, FrlRate::R3x3};
    CHECK(planHdmiLink(only3, rate1440(241500, 1481), 8).ok);
    CHECK(!planHdmiLink(only3, rate1440(497750, 1525), 8).ok); // needs 6G x3
}

TEST(frl_ends_at_the_fastest_rate)
{
    HdmiSink sink{600, true, FrlRate::R12x4};
    const Timing uhd120 = synthetic::timing(1188000, 3840, 176, 88, 4400, 2160, 8, 10, 2250, true, true);
    const HdmiLinkPlan plan = planHdmiLink(sink, uhd120, 12);
    CHECK(plan.ok);
    CHECK_EQ(static_cast<int>(plan.frl), static_cast<int>(FrlRate::R12x4));
    CHECK_EQ(plan.frlBorrowed, 174);
    CHECK(!planHdmiLink(sink, uhd120, 16).ok); // would have to borrow more than 400
    sink.maxFrl = FrlRate::R10x4;
    CHECK(!planHdmiLink(sink, uhd120, 12).ok);
    sink.maxFrl = static_cast<FrlRate>(255); // no such rate: the search ends at 12G x4
    CHECK(planHdmiLink(sink, uhd120, 12).frl == FrlRate::R12x4);
    CHECK(!planHdmiLink(sink, uhd120, 16).ok);
}

// The sink's TMDS maximum is inclusive, and scrambling starts above 340 Mcsc (HDMI 2.0), not at it.
TEST(tmds_limits_are_inclusive)
{
    Timing t = rate1440(241500, 1481);
    const auto plan = [&t](const HdmiSink &sink, uint64_t clockHz, uint8_t bpc) {
        t.pixelClockHz = clockHz;
        return planHdmiLink(sink, t, bpc);
    };
    const HdmiSink hdmi14{300, false, FrlRate::None};
    CHECK(plan(hdmi14, 300000000, 8).ok && plan(hdmi14, 300000000, 8).mode == HdmiMode::Tmds);
    CHECK(!plan(hdmi14, 300000001, 8).ok && plan(hdmi14, 300000001, 8).mode == HdmiMode::Frl);
    CHECK(plan(hdmi14, 240000000, 10).ok); // the same 300 Mcsc
    CHECK(!plan(hdmi14, 240000001, 10).ok);
    const HdmiSink hdmi20{600, true, FrlRate::None};
    CHECK(plan(hdmi20, 340000000, 8).ok && plan(hdmi20, 340000000, 8).mode == HdmiMode::Tmds);
    CHECK(plan(hdmi20, 340000001, 8).ok && plan(hdmi20, 340000001, 8).mode == HdmiMode::TmdsScrambled);
    CHECK(plan(hdmi20, 600000000, 8).ok && plan(hdmi20, 600000000, 8).mode == HdmiMode::TmdsScrambled);
    CHECK(!plan(hdmi20, 600000001, 8).ok);
    // At 12 bpc, 226,666,667 Hz are half a hertz above 340 Mcsc.
    CHECK(plan(hdmi20, 226666666, 12).mode == HdmiMode::Tmds);
    CHECK(plan(hdmi20, 226666667, 12).mode == HdmiMode::TmdsScrambled);
    CHECK_EQ(plan(hdmi20, 226666667, 12).tmdsCharacterHz, 340000001u);
    const HdmiSink unscrambled{600, false, FrlRate::None};
    CHECK(plan(unscrambled, 340000000, 8).ok);
    CHECK(!plan(unscrambled, 340000001, 8).ok);
}

// macOS can propose a timing that no EDID declared. An absurd clock is refused instead of overflowing.
TEST(absurd_clocks_are_not_planned)
{
    Timing t = rate1440(241500, 1481);
    HdmiSink hdmi{600, true, FrlRate::R12x4};
    for (const uint64_t clock : {uint64_t{0}, (uint64_t{1} << 40) + 1, uint64_t{1} << 61, uint64_t{1} << 63, ~uint64_t{0}}) {
        t.pixelClockHz = clock;
        for (const uint8_t bits : {uint8_t{8}, uint8_t{10}, uint8_t{16}}) {
            CHECK(!planDpLink(kSink, t, bits).ok);
            CHECK(!planHdmiLink(hdmi, t, bits).ok);
        }
    }
    t.pixelClockHz = uint64_t{1} << 40; // the largest clock that is still looked at: too fast for any link, but no overflow
    for (const unsigned bits : {1u, 8u, 16u, 255u}) {
        const auto bpc = static_cast<uint8_t>(bits);
        CHECK(!planDpLink(kSink, t, bpc).ok);
        CHECK(!planHdmiLink(hdmi, t, bpc).ok);
        CHECK_EQ(planDpLink(kSink, t, bpc).requiredBps, (uint64_t{1} << 40) * 3 * bits);
        CHECK_EQ(planHdmiLink(hdmi, t, bpc).payloadBps, (uint64_t{1} << 40) * 3 * bits);
    }
    t.pixelClockHz++;
    CHECK_EQ(planDpLink(kSink, t, 8).requiredBps, 0u);
    CHECK_EQ(planHdmiLink(hdmi, t, 8).payloadBps, 0u);
}

TEST(a_depth_of_zero_bits_is_not_planned)
{
    const Timing t = rate1440(241500, 1481);
    const HdmiSink hdmi{600, true, FrlRate::R12x4};
    CHECK(planDpLink(kSink, t, 8).ok && planHdmiLink(hdmi, t, 8).ok);
    CHECK(!planDpLink(kSink, t, 0).ok);
    CHECK(!planHdmiLink(hdmi, t, 0).ok);
    CHECK(frlFits(FrlRate::R12x4, t, 8, kFrlAudioPacketsPerSecond).ok);
    CHECK(!frlFits(FrlRate::R12x4, t, 0, kFrlAudioPacketsPerSecond).ok);
}
