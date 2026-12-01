// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.

#include "linux_capture.h"

#include "../../src/framebuffer/edid/TimingTables.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>

namespace capture {
namespace {

std::vector<std::string> splitCsv(const std::string &line)
{
    std::vector<std::string> fields(1);
    bool quoted = false;
    for (char c : line) {
        if (c == '"')
            quoted = !quoted;
        else if (c == ',' && !quoted)
            fields.emplace_back();
        else
            fields.back() += c;
    }
    return fields;
}

// The value after "key" in a string such as "lanes=4 rate=0x1e dsc_clock_en=1".
bool valueOf(const std::string &text, const std::string &key, long *value)
{
    const size_t at = text.find(key);
    if (at == std::string::npos)
        return false;
    *value = std::strtol(text.c_str() + at + key.size(), nullptr, 0);
    return true;
}

void parseHdmi(const std::string &text, LinuxLink *link)
{
    long v = 0;
    if (valueOf(text, "scdc31=", &v))
        link->frlRate = static_cast<int>(v & 0xf);
    if (valueOf(text, "scdc20=", &v))
        link->tmdsScrambled = (v & 1) != 0;
}

} // namespace

std::vector<uint8_t> readFile(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::string> readLines(const std::string &path)
{
    std::ifstream in(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);)
        lines.push_back(line);
    return lines;
}

std::vector<LinuxMode> readModes(const std::string &path)
{
    std::vector<LinuxMode> modes;
    for (const std::string &line : readLines(path)) {
        const size_t hash = line.find('#');
        if (hash == std::string::npos)
            continue;
        LinuxMode m{};
        int index = 0;
        char name[32] = {}, refresh[16] = {};
        unsigned t[8] = {};
        if (std::sscanf(line.c_str() + hash, "#%d %31s %15s %u %u %u %u %u %u %u %u %u", &index, name, refresh, &t[0],
                        &t[1], &t[2], &t[3], &t[4], &t[5], &t[6], &t[7], &m.clockKHz)
            != 12)
            continue;
        uint16_t *fields[] = {&m.hActive, &m.hSyncStart, &m.hSyncEnd, &m.hTotal,
                              &m.vActive, &m.vSyncStart, &m.vSyncEnd, &m.vTotal};
        for (size_t i = 0; i < 8; i++)
            *fields[i] = static_cast<uint16_t>(t[i]);
        m.hPositive = line.find("phsync") != std::string::npos;
        m.vPositive = line.find("pvsync") != std::string::npos;
        m.preferred = line.find("preferred") != std::string::npos;
        m.text = std::string(name) + "@" + refresh;
        modes.push_back(m);
    }
    return modes;
}

std::vector<LinuxLink> readTestedModes(const std::string &path)
{
    std::vector<LinuxLink> links;
    for (const std::string &line : readLines(path)) {
        const auto f = splitCsv(line);
        if (f.size() < 4 || f[0] == "mode")
            continue;
        LinuxLink link;
        link.mode = f[0];
        link.check = f[2];
        long lanes = 0, rate = 0, dsc = 0;
        if (valueOf(f[3], "lanes=", &lanes) && valueOf(f[3], "rate=0x", &rate)) {
            valueOf(f[3], "rate=", &rate);
            valueOf(f[3], "dsc_clock_en=", &dsc);
            link.isDp = true;
            link.dpLanes = static_cast<int>(lanes);
            link.dpRate = static_cast<int>(rate);
            link.dsc = dsc != 0;
        } else {
            parseHdmi(f[3], &link);
        }
        links.push_back(link);
    }
    return links;
}

std::vector<LinuxLink> readMatrix(const std::string &path)
{
    std::vector<LinuxLink> links;
    for (const std::string &line : readLines(path)) {
        const auto f = splitCsv(line); // time,conn,label,mode_req,vrr_req,hdr_req,check,...,link,eval
        if (f.size() < 17 || f[0] == "time")
            continue;
        LinuxLink link;
        link.mode = f[3];
        link.vrr = f[4] == "1";
        link.hdr = f[5] == "1";
        link.check = f[6];
        int lanes = 0, dsc = 0;
        unsigned rate = 0;
        if (std::sscanf(f[16].c_str(), "DP %dx%x dsc=%d", &lanes, &rate, &dsc) == 3) {
            link.isDp = true;
            link.dpLanes = lanes;
            link.dpRate = static_cast<int>(rate);
            link.dsc = dsc != 0;
        } else {
            parseHdmi(f[16], &link);
        }
        links.push_back(link);
    }
    return links;
}

bool same(const LinuxMode &l, const rgpu::Timing &t)
{
    return (t.pixelClockHz + 500) / 1000 == l.clockKHz && t.hActive == l.hActive
        && t.hActive + t.hFrontPorch == l.hSyncStart && t.hActive + t.hFrontPorch + t.hSyncWidth == l.hSyncEnd
        && rgpu::hTotal(t) == l.hTotal && t.vActive == l.vActive && t.vActive + t.vFrontPorch == l.vSyncStart
        && t.vActive + t.vFrontPorch + t.vSyncWidth == l.vSyncEnd && rgpu::vTotal(t) == l.vTotal
        && t.hSyncPositive == l.hPositive && t.vSyncPositive == l.vPositive;
}

std::string describe(const rgpu::Timing &t)
{
    char text[64];
    std::snprintf(text, sizeof(text), "%ux%u@%.2f%s", t.hActive, t.vActive, rgpu::refreshMilliHz(t) / 1000.0,
                  t.hSyncPositive == t.vSyncPositive ? (t.hSyncPositive ? " (+h +v)" : " (-h -v)") : "");
    return text;
}

std::unique_ptr<rgpu::ModeList> buildWithLinuxRules(const rgpu::DisplayInfo &info)
{
    auto copy = std::make_unique<rgpu::DisplayInfo>(info);
    rgpu::Timing dmt52{};
    rgpu::lookupDmt(0x52, &dmt52);
    for (uint16_t i = 0; i < copy->timingCount; i++) {
        rgpu::DeclaredTiming &d = copy->timings[i];
        if ((d.sources & rgpu::kSourceStandard) && rgpu::sameTiming(d.timing, dmt52)) {
            d.timing.hSyncPositive = false;
            d.timing.vSyncPositive = false;
        }
    }
    auto list = std::make_unique<rgpu::ModeList>();
    rgpu::buildModeList(*copy, rgpu::ModePolicy{rgpu::kPolicyPartnerOfMatchingTimings, 0}, list.get());
    return list;
}

Comparison compare(const std::vector<LinuxMode> &linux, const rgpu::ModeList &ours)
{
    Comparison result;
    std::vector<bool> used(ours.count, false);
    std::vector<int> order;
    for (const LinuxMode &l : linux) {
        bool found = false;
        for (uint16_t i = 0; i < ours.count && !found; i++)
            if (!used[i] && same(l, ours.modes[i].timing)) {
                used[i] = true;
                found = true;
                order.push_back(i);
            }
        if (found)
            result.identical++;
        else
            result.onlyLinux.push_back(l.text + (l.hPositive == l.vPositive ? (l.hPositive ? " (+h +v)" : " (-h -v)") : ""));
    }
    for (uint16_t i = 0; i < ours.count; i++)
        if (!used[i])
            result.onlyOurs.push_back(describe(ours.modes[i].timing));
    result.sameOrder = result.exact();
    for (size_t i = 0; i < order.size(); i++)
        result.sameOrder = result.sameOrder && order[i] == static_cast<int>(i);
    return result;
}

} // namespace capture
