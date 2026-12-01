// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Prints what the display code makes of an EDID: modes, links, VRR and HDR. With a bridge capture it prints the Linux
// ground truth next to it. Read-only. Serial numbers are never printed.
//
//   edid-modes <edid.bin> [--hdmi]   one EDID file
//   edid-modes --bridge <dir>        the three outputs of bridge 0005 against Linux
//   edid-modes --live                the EDID macOS has now, and the modes macOS lists

#include "linux_capture.h"

#include "../../src/framebuffer/edid/EdidParser.h"
#include "../../src/framebuffer/link/LinkPlan.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <IOKit/IOKitLib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

using namespace rgpu;

namespace {

constexpr uint16_t kProductVrrFloor = 60; // owner's wish; the display's own minimum is printed next to it

// The reference monitor's DPCD (bridge 0005, A-dgpu-dp/link-caps.txt). A driver reads it over AUX.
constexpr DpSink kReferenceDpSink = {DpRate::Hbr3, 4, true, true, 0x3b, 340, 2560, 12};

bool color() { return isatty(STDOUT_FILENO) != 0; }
const char *bold() { return color() ? "\033[1m" : ""; }
const char *green() { return color() ? "\033[32m" : ""; }
const char *red() { return color() ? "\033[31m" : ""; }
const char *dim() { return color() ? "\033[2m" : ""; }
const char *reset() { return color() ? "\033[0m" : ""; }

const char *rateName(int code)
{
    switch (code) {
    case 0x06: return "RBR";
    case 0x0a: return "HBR";
    case 0x14: return "HBR2";
    case 0x1e: return "HBR3";
    default: return "?";
    }
}

const char *frlName(int code)
{
    constexpr const char *kNames[] = {"none", "3G x3", "6G x3", "6G x4", "8G x4", "10G x4", "12G x4"};
    return code >= 0 && code <= 6 ? kNames[code] : "?";
}

std::string dpText(int rate, int lanes, bool dsc)
{
    return std::string(rateName(rate)) + " x" + std::to_string(lanes) + (dsc ? " + DSC" : "");
}

std::string linkText(const DisplayInfo &info, Transport transport, const Timing &t, uint8_t bpc, bool *isFrl = nullptr)
{
    if (isFrl)
        *isFrl = false;
    if (transport == Transport::DisplayPort) {
        const DpLinkPlan p = planDpLink(kReferenceDpSink, t, bpc);
        return p.ok ? dpText(static_cast<int>(p.rate), p.lanes, p.dsc) : "no link";
    }
    const HdmiLinkPlan p = planHdmiLink(hdmiSink(info), t, bpc);
    if (p.mode != HdmiMode::Frl)
        return !p.ok ? "no link" : p.mode == HdmiMode::Tmds ? "TMDS" : "TMDS scrambled";
    if (isFrl)
        *isFrl = true;
    return "FRL, not planned";
}

std::string linuxLinkText(const capture::LinuxLink &l)
{
    if (l.isDp)
        return dpText(l.dpRate, l.dpLanes, l.dsc);
    if (l.frlRate != 0)
        return std::string("FRL ") + frlName(l.frlRate);
    return l.tmdsScrambled ? "TMDS scrambled" : "TMDS";
}

bool linksAgree(const DisplayInfo &info, Transport transport, const Timing &t, const capture::LinuxLink &l)
{
    bool frl = false;
    const std::string ours = linkText(info, transport, t, l.hdr ? 10 : 8, &frl);
    return !frl && ours == linuxLinkText(l); // an FRL row agrees only once the rate is planned (issue #21)
}

const char *vrrSourceName(VrrSource s)
{
    switch (s) {
    case VrrSource::HdmiForum: return "HDMI Forum block";
    case VrrSource::DisplayIdDynamicRange: return "DisplayID dynamic range";
    case VrrSource::AmdVendor: return "AMD FreeSync block";
    case VrrSource::RangeLimits: return "range limits";
    case VrrSource::None: break;
    }
    return "none";
}

void printCapabilities(const DisplayInfo &info, Transport transport)
{
    std::printf("  Display   %s, %s %04x, EDID %u.%u%s%s, %u blocks\n", info.productName, info.manufacturer,
                info.productCode, info.edidVersion, info.edidRevision, info.ctaPresent ? " + CTA-861" : "",
                info.displayId.present ? " + DisplayID" : "", info.blocksParsed);
    if (supportsHdr10(info))
        std::printf("  HDR       HDR10 yes: PQ, BT.2020%s, peak %.0f nits, full-screen %.0f nits, black %.4f nits\n",
                    (info.colorimetry & kColorBt2020Rgb) ? " RGB" : "", info.hdr.maxLuminanceMilliNits / 1000.0,
                    info.hdr.maxFrameAverageMilliNits / 1000.0, info.hdr.minLuminanceMicroNits / 1e6);
    else
        std::printf("  HDR       not declared\n");
    const VrrRange range = declaredVrrRange(info, transport);
    if (range.supported) {
        const VrrRange product = withFloor(range, kProductVrrFloor);
        std::printf("  VRR       display %u-%u Hz (%s); with our %u Hz floor: %u-%u Hz\n", range.minHz, range.maxHz,
                    vrrSourceName(range.source), kProductVrrFloor, product.minHz, product.maxHz);
    } else {
        std::printf("  VRR       not declared\n");
    }
    if (transport == Transport::Hdmi && info.hdmiForum.present)
        std::printf("  HDMI      TMDS to %u MHz, FRL to %s, DSC %s, ALLM %s\n", hdmiSink(info).maxTmdsMHz,
                    frlName(static_cast<int>(info.hdmiForum.maxFrlRate)), info.hdmiForum.dsc12 ? "yes" : "no",
                    info.hdmiForum.allm ? "yes" : "no");
    if (info.warnings & kWarnTruncated)
        std::printf("  %sNote      the EDID is incomplete: %u extension blocks declared, %u blocks here%s\n", red(),
                    info.extensionsDeclared, info.blocksParsed, reset());
}

const capture::LinuxLink *findLink(const std::vector<capture::LinuxLink> &links, const Timing &t)
{
    char name[32];
    for (int cents = -1; cents <= 1; cents++) {
        std::snprintf(name, sizeof(name), "%ux%u@%.2f", t.hActive, t.vActive, refreshMilliHz(t) / 1000.0 + cents * 0.01);
        for (const auto &l : links)
            if (l.mode == name)
                return &l;
    }
    return nullptr;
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

void printModes(const DisplayInfo &info, Transport transport, const ModeList &list,
                const std::vector<capture::LinuxMode> *linuxModes, const std::vector<capture::LinuxLink> *links)
{
    std::printf("\n  %s%-17s %9s %10s  %-9s  %-16s%s%s\n", bold(), "Mode", "Hz", "MHz", "VRR", "Our link (SDR)",
                linuxModes ? "  Linux" : "", reset());
    const VrrRange range = withFloor(declaredVrrRange(info, transport), kProductVrrFloor);
    for (uint16_t i = 0; i < list.count; i++) {
        const Mode &m = list.modes[i];
        char mode[32], vrr[32] = "-";
        std::snprintf(mode, sizeof(mode), "%ux%u%s", m.timing.hActive, m.timing.vActive, i == list.preferredIndex ? " *" : "");
        if (range.supported && m.refreshMilliHz >= (range.minHz + 1u) * 1000u
            && verticalBlankingExtension(m.timing, range.minHz) > 0)
            std::snprintf(vrr, sizeof(vrr), "%u-%u", range.minHz, (m.refreshMilliHz + 500) / 1000);
        std::printf("  %-17s %9.3f %10.3f  %-9s  %-16s", mode, m.refreshMilliHz / 1000.0,
                    static_cast<double>(m.timing.pixelClockHz) / 1e6, vrr, linkText(info, transport, m.timing, 8).c_str());
        if (linuxModes) {
            const bool listed = std::any_of(linuxModes->begin(), linuxModes->end(), [&m](const capture::LinuxMode &l) {
                return capture::same(l, m.timing);
            });
            const capture::LinuxLink *l = links ? findLink(*links, m.timing) : nullptr;
            const bool agree = l && linksAgree(info, transport, m.timing, *l);
            const bool otherSync = std::any_of(linuxModes->begin(), linuxModes->end(), [&m](capture::LinuxMode l) {
                l.hPositive = m.timing.hSyncPositive;
                l.vPositive = m.timing.vSyncPositive;
                return capture::same(l, m.timing);
            });
            const char *verdict = listed ? "same timing" : otherSync ? "other sync" : "not in Linux";
            std::printf("  %s%-13s%s", listed ? green() : dim(), verdict, reset());
            if (l)
                std::printf("  %s%s%s", agree ? green() : red(), linuxLinkText(*l).c_str(), reset());
        }
        std::printf("\n");
    }
    std::printf("  %s* preferred by the display. VRR: the range we would offer from that mode.%s\n", dim(), reset());
}

// The rows the owner watched or Linux checked with HDR and VRR on.
void printMatrix(const DisplayInfo &info, Transport transport, const std::vector<capture::LinuxLink> &matrix)
{
    const auto list = capture::buildWithLinuxRules(info);
    std::printf("\n  %s%-18s %-4s %-4s  %-16s  %-16s%s\n", bold(), "HDR / VRR as tested", "HDR", "VRR", "Our link", "Linux", reset());
    for (const auto &l : matrix) {
        if (!l.hdr && !l.vrr)
            continue;
        const Mode *m = findMode(*list, l.mode);
        if (!m)
            continue;
        const bool agree = linksAgree(info, transport, m->timing, l);
        std::printf("  %-18s %-4s %-4s  %-16s  %s%-16s%s\n", l.mode.c_str(), l.hdr ? "10b" : "-", l.vrr ? "on" : "-",
                    linkText(info, transport, m->timing, l.hdr ? 10 : 8).c_str(), agree ? green() : red(),
                    linuxLinkText(l).c_str(), reset());
    }
}

bool printVerdict(const DisplayInfo &info, const std::vector<capture::LinuxMode> &linux, const ModeList &product,
                  std::string *summary)
{
    const auto list = capture::buildWithLinuxRules(info);
    const capture::Comparison c = capture::compare(linux, *list);
    std::printf("\n  %s%s%s  %d of %zu Linux modes reproduced in every field (clock, porches, sync, polarity)%s\n", bold(),
                c.exact() ? green() : red(), c.exact() ? "MATCH" : "MISMATCH", c.identical, linux.size(), reset());
    *summary += (summary->empty() ? "" : ", ") + std::to_string(c.identical) + "/" + std::to_string(linux.size());
    for (const auto &m : c.onlyLinux)
        std::printf("    only in Linux: %s\n", m.c_str());
    for (const auto &m : c.onlyOurs)
        std::printf("    only in ours:  %s\n", m.c_str());
    const capture::Comparison p = capture::compare(linux, product);
    std::printf("  Our own list has %u modes. Linux lists %zu because of two Linux rules we don't copy:\n", product.count,
                linux.size());
    for (const auto &m : p.onlyLinux)
        std::printf("    Linux adds %s\n", m.c_str());
    for (const auto &m : p.onlyOurs)
        std::printf("    we have    %s\n", m.c_str());
    std::printf("  %s(Linux adds the 59.94/60 partner of timings the display only declares at one rate, and its DMT table\n"
                "   has the wrong sync polarity for 1920x1080@60, so it can list that mode twice.)%s\n",
                dim(), reset());
    return c.exact();
}

bool load(const std::string &path, DisplayInfo *info)
{
    const auto bytes = capture::readFile(path);
    if (bytes.empty()) {
        std::fprintf(stderr, "edid-modes: can't read %s\n", path.c_str());
        return false;
    }
    const EdidError error = parseEdid(bytes.data(), bytes.size(), 0, info);
    if (error != EdidError::None)
        std::fprintf(stderr, "edid-modes: %s isn't a usable EDID (error %d)\n", path.c_str(), static_cast<int>(error));
    return error == EdidError::None;
}

int showBridge(const std::string &dir)
{
    struct Output {
        const char *title, *folder, *modesFolder;
        Transport transport;
    };
    const Output outputs[] = {{"RX 7900 XTX, DisplayPort", "A-dgpu-dp", "A-dgpu-dp", Transport::DisplayPort},
                              {"RX 7900 XTX, HDMI", "B-dgpu-hdmi", "B-dgpu-hdmi", Transport::Hdmi},
                              {"Raphael iGPU, motherboard HDMI", "C-igpu-hdmi", "B-dgpu-hdmi", Transport::Hdmi}};
    bool ok = true;
    std::string summary;
    for (const Output &o : outputs) {
        auto info = std::make_unique<DisplayInfo>();
        auto product = std::make_unique<ModeList>();
        std::printf("\n%s=== %s ===%s\n", bold(), o.title, reset());
        if (!load(dir + "/" + o.folder + "/edid.bin", info.get()))
            return 1;
        buildModeList(*info, ModePolicy{0, 0}, product.get());
        printCapabilities(*info, o.transport);
        const auto linux = capture::readModes(dir + "/" + o.modesFolder + "/modes.txt");
        const auto matrix = capture::readMatrix(dir + "/" + o.folder + "/matrix/matrix.csv");
        if (std::strcmp(o.folder, o.modesFolder) == 0) {
            const auto links = capture::readTestedModes(dir + "/" + o.folder + "/modes-tested.csv");
            printModes(*info, o.transport, *product, &linux, &links);
        } else {
            std::printf("  Same EDID as the dGPU's HDMI output, so the same mode list (its own Linux list was lost).\n");
        }
        printMatrix(*info, o.transport, matrix);
        ok = printVerdict(*info, linux, *product, &summary) && ok;
        std::printf("\n  %sWhat the owner saw (matrix/RESULT.txt):%s\n", bold(), reset());
        for (const std::string &line : capture::readLines(dir + "/" + o.folder + "/matrix/RESULT.txt"))
            if (line.find("HDR") != std::string::npos && line.find("state (") == std::string::npos)
                std::printf("    %s\n", line.c_str());
    }
    std::printf("\n%s%sSummary: %s (dGPU DP, dGPU HDMI, iGPU HDMI: %s Linux modes, with Linux's two extra rules)%s\n", bold(),
                ok ? green() : red(), ok ? "MATCH" : "MISMATCH", summary.c_str(), reset());
    std::printf("%sLink colours: green = our planner picks the link Linux used (not that a picture appeared). FRL rates aren't planned yet, so FRL rows aren't green.%s\n",
                dim(), reset());
    return ok ? 0 : 1;
}

std::vector<uint8_t> liveEdid()
{
    std::vector<uint8_t> bytes;
    for (const char *name : {"AppleDisplay", "IODisplay"}) {
        io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(name));
        if (service == IO_OBJECT_NULL)
            continue;
        CFTypeRef value = IORegistryEntryCreateCFProperty(service, CFSTR("IODisplayEDID"), kCFAllocatorDefault, 0);
        if (value && CFGetTypeID(value) == CFDataGetTypeID()) {
            const CFDataRef data = static_cast<CFDataRef>(value);
            bytes.assign(CFDataGetBytePtr(data), CFDataGetBytePtr(data) + CFDataGetLength(data));
        }
        if (value)
            CFRelease(value);
        IOObjectRelease(service);
        if (!bytes.empty())
            break;
    }
    return bytes;
}

void printMacModes()
{
    const CGDirectDisplayID display = CGMainDisplayID();
    const void *keys[] = {kCGDisplayShowDuplicateLowResolutionModes};
    const void *values[] = {kCFBooleanTrue};
    CFDictionaryRef options = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, options);
    CFRelease(options);
    if (!modes)
        return;
    std::vector<std::string> lines;
    for (CFIndex i = 0; i < CFArrayGetCount(modes); i++) {
        auto *mode = static_cast<CGDisplayModeRef>(const_cast<void *>(CFArrayGetValueAtIndex(modes, i)));
        char line[96];
        std::snprintf(line, sizeof(line), "%zux%zu pixels @ %.2f Hz (looks like %zux%zu)", CGDisplayModeGetPixelWidth(mode),
                      CGDisplayModeGetPixelHeight(mode), CGDisplayModeGetRefreshRate(mode), CGDisplayModeGetWidth(mode),
                      CGDisplayModeGetHeight(mode));
        lines.emplace_back(line);
    }
    CFRelease(modes);
    std::sort(lines.begin(), lines.end());
    lines.erase(std::unique(lines.begin(), lines.end()), lines.end());
    std::printf("\n  %sModes macOS lists for the main display now (legacy stack): %zu%s\n", bold(), lines.size(), reset());
    for (const std::string &line : lines)
        std::printf("    %s\n", line.c_str());
}

int showLive()
{
    const auto bytes = liveEdid();
    auto info = std::make_unique<DisplayInfo>();
    if (bytes.empty() || parseEdid(bytes.data(), bytes.size(), 0, info.get()) != EdidError::None) {
        std::fprintf(stderr, "edid-modes: macOS has no usable EDID for the main display\n");
        return 1;
    }
    const Transport transport = info->hdmiForum.present || info->hdmi.present ? Transport::Hdmi : Transport::DisplayPort;
    auto list = std::make_unique<ModeList>();
    buildModeList(*info, ModePolicy{0, 0}, list.get());
    std::printf("\n%s=== EDID macOS has right now (%zu bytes) ===%s\n", bold(), bytes.size(), reset());
    printCapabilities(*info, transport);
    printModes(*info, transport, *list, nullptr, nullptr);
    printMacModes();
    std::printf("\n  %sThis view needs no capture. For the comparison with Linux: make show%s\n", dim(),
                std::getenv("RYZENTOSH_BRIDGE_DIR") && *std::getenv("RYZENTOSH_BRIDGE_DIR")
                    ? ""
                    : " (the bridge 0005 captures were not found; set RYZENTOSH_BRIDGE_DIR)");
    std::printf("%s", reset());
    return 0;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc >= 3 && std::strcmp(argv[1], "--bridge") == 0) {
        if (!*argv[2]) {
            std::fprintf(stderr, "edid-modes: set RYZENTOSH_BRIDGE_DIR to the bridge 0005 directory\n");
            return 2;
        }
        return showBridge(argv[2]);
    }
    if (argc == 2 && std::strcmp(argv[1], "--live") == 0)
        return showLive();
    if (argc >= 2 && argv[1][0] != '-') {
        auto info = std::make_unique<DisplayInfo>();
        auto list = std::make_unique<ModeList>();
        if (!load(argv[1], info.get()))
            return 1;
        const Transport transport = argc >= 3 && std::strcmp(argv[2], "--hdmi") == 0 ? Transport::Hdmi : Transport::DisplayPort;
        buildModeList(*info, ModePolicy{0, 0}, list.get());
        printCapabilities(*info, transport);
        printModes(*info, transport, *list, nullptr, nullptr);
        return 0;
    }
    std::fprintf(stderr, "usage: edid-modes <edid.bin> [--hdmi] | --bridge <dir> | --live\n");
    return 2;
}
