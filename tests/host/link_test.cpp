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
constexpr DpSink kSink = {DpRate::Hbr3, 4, true, true, 0x0f, 340, 2560, 12};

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
    const DpLinkPlan two = planDpLink(sink, p240, 8); // 12.65 Gbit/s leaves 11.97 bpp
    CHECK(two.ok && two.dsc);
    CHECK_EQ(two.dscBppX16, 191);
    sink.maxRate = DpRate::Hbr;
    CHECK(!planDpLink(sink, p240, 8).ok); // under 8 bpp
    sink = kSink;
    sink.dscMaxBpc = 8;
    CHECK(!planDpLink(sink, p240, 10).ok);
    sink = kSink;
    sink.dscSliceMask = 0x01;
    CHECK(!planDpLink(sink, p240, 8).ok); // one slice can't carry 1056 MPixel/s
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
    for (const auto &r : rows)
        CHECK(planHdmiLink(sink, r.t, r.bpc).mode == r.mode);
}
