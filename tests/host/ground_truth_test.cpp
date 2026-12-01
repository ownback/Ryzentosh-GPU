// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Against the real EDIDs and the Linux mode lists of bridge 0005. The captures hold the monitor's serial number, so
// they stay outside the repository: RYZENTOSH_BRIDGE_DIR names their directory, and without it these tests skip.

#include "check.h"

#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../src/framebuffer/link/LinkPlan.h"
#include "../../tools/edidtool/linux_capture.h"

#include <cmath>
#include <cstdlib>

using namespace rgpu;

namespace {

std::string bridge(const char *path)
{
    const char *dir = std::getenv("RYZENTOSH_BRIDGE_DIR");
    if (!dir || !*dir) {
        recordSkip("RYZENTOSH_BRIDGE_DIR is not set");
        return {};
    }
    return std::string(dir) + "/" + path;
}

std::unique_ptr<DisplayInfo> load(const std::string &path)
{
    const auto bytes = capture::readFile(path);
    auto info = std::make_unique<DisplayInfo>();
    CHECK(parseEdid(bytes.data(), bytes.size(), 0, info.get()) == EdidError::None);
    return info;
}

const Mode *findMode(const ModeList &list, const std::string &name)
{
    unsigned w = 0, h = 0;
    double hz = 0;
    if (std::sscanf(name.c_str(), "%ux%u@%lf", &w, &h, &hz) != 3)
        return nullptr;
    for (uint16_t i = 0; i < list.count; i++)
        if (list.modes[i].timing.hActive == w && list.modes[i].timing.vActive == h
            && std::fabs(list.modes[i].refreshMilliHz / 1000.0 - hz) < 0.012)
            return &list.modes[i];
    return nullptr;
}

// DPCD of the reference monitor, from bridge 0005 A-dgpu-dp/link-caps.txt.
constexpr DpSink kSink = {DpRate::Hbr3, 4, true, true, 0x3b, 340, 2560, 12};

void checkModes(const char *edid, const char *modesFile, int expectedLinux, int expectedOurs)
{
    const std::string path = bridge(edid);
    if (path.empty())
        return;
    const auto info = load(path);
    CHECK_EQ(info->warnings & ~static_cast<uint32_t>(kWarnUnlistedVic), 0u);
    const auto linux = capture::readModes(bridge(modesFile));
    CHECK_EQ(static_cast<int>(linux.size()), expectedLinux);
    const auto list = capture::buildWithLinuxRules(*info);
    const capture::Comparison c = capture::compare(linux, *list);
    for (const auto &m : c.onlyLinux)
        std::printf("    only Linux: %s\n", m.c_str());
    for (const auto &m : c.onlyOurs)
        std::printf("    only ours: %s\n", m.c_str());
    CHECK(c.exact());
    CHECK_EQ(c.identical, expectedLinux);

    ModeList *product = new ModeList;
    buildModeList(*info, ModePolicy{0, 0}, product);
    CHECK_EQ(product->count, expectedOurs);
    CHECK_EQ(product->modes[product->preferredIndex].refreshMilliHz, 239970u);
    delete product;
    CHECK(supportsHdr10(*info));
    CHECK_EQ(info->hdr.maxLuminanceMilliNits / 1000, 603u);
}

} // namespace

TEST(ground_truth_displayport_modes) { checkModes("A-dgpu-dp/edid.bin", "A-dgpu-dp/modes.txt", 12, 11); }
TEST(ground_truth_hdmi_modes) { checkModes("B-dgpu-hdmi/edid.bin", "B-dgpu-hdmi/modes.txt", 31, 30); }
TEST(ground_truth_igpu_hdmi_modes) { checkModes("C-igpu-hdmi/edid.bin", "B-dgpu-hdmi/modes.txt", 31, 30); }

TEST(ground_truth_vrr_range)
{
    if (bridge("").empty())
        return;
    const auto dp = load(bridge("A-dgpu-dp/edid.bin"));
    const auto hdmi = load(bridge("B-dgpu-hdmi/edid.bin"));
    const VrrRange a = declaredVrrRange(*dp, Transport::DisplayPort), b = declaredVrrRange(*hdmi, Transport::Hdmi);
    CHECK(a.supported && a.minHz == 48 && a.maxHz == 240); // debugfs vrr_range says the same
    CHECK(b.supported && b.minHz == 48 && b.maxHz == 240 && b.source == VrrSource::HdmiForum);
}

TEST(ground_truth_displayport_links)
{
    if (bridge("").empty())
        return;
    const auto info = load(bridge("A-dgpu-dp/edid.bin"));
    const auto list = capture::buildWithLinuxRules(*info);
    int rows = 0;
    for (const char *file : {"A-dgpu-dp/modes-tested.csv", "A-dgpu-dp/matrix/matrix.csv"}) {
        const bool matrix = std::string(file).find("matrix") != std::string::npos;
        const auto links = matrix ? capture::readMatrix(bridge(file)) : capture::readTestedModes(bridge(file));
        for (const auto &l : links) {
            const Mode *m = findMode(*list, l.mode);
            CHECK(m != nullptr);
            if (!m)
                continue;
            const DpLinkPlan p = planDpLink(kSink, m->timing, l.hdr ? 10 : 8);
            rows++;
            const bool ok = p.ok && static_cast<int>(p.rate) == l.dpRate && p.lanes == l.dpLanes && p.dsc == l.dsc;
            if (!ok)
                std::printf("    %s hdr=%d: ours %ux0x%x dsc=%d, Linux %dx0x%x dsc=%d\n", l.mode.c_str(), l.hdr, p.lanes,
                            static_cast<unsigned>(p.rate), p.dsc, l.dpLanes, static_cast<unsigned>(l.dpRate), l.dsc);
            CHECK(ok);
        }
    }
    CHECK_EQ(rows, 26);
}

TEST(ground_truth_hdmi_links)
{
    if (bridge("").empty())
        return;
    const auto info = load(bridge("B-dgpu-hdmi/edid.bin"));
    const auto list = capture::buildWithLinuxRules(*info);
    const HdmiSink sink = hdmiSink(*info);
    int rows = 0;
    for (const char *file : {"B-dgpu-hdmi/modes-tested.csv", "B-dgpu-hdmi/matrix/matrix.csv", "C-igpu-hdmi/matrix/matrix.csv"}) {
        const bool matrix = std::string(file).find("matrix") != std::string::npos;
        const auto links = matrix ? capture::readMatrix(bridge(file)) : capture::readTestedModes(bridge(file));
        for (const auto &l : links) {
            const Mode *m = findMode(*list, l.mode);
            CHECK(m != nullptr);
            if (!m)
                continue;
            const HdmiLinkPlan p = planHdmiLink(sink, m->timing, l.hdr ? 10 : 8);
            const HdmiMode expected = l.frlRate != 0 ? HdmiMode::Frl : l.tmdsScrambled ? HdmiMode::TmdsScrambled : HdmiMode::Tmds;
            rows++;
            CHECK(p.ok);
            CHECK(p.mode == expected);
            CHECK_EQ(static_cast<int>(p.mode == HdmiMode::Frl ? p.frl : FrlRate::None), l.frlRate);
        }
    }
    CHECK_EQ(rows, 60);
}
