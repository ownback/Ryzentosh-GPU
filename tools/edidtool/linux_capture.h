// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// Reads the files a bridge capture (RB-0006) leaves behind, and compares them with our mode list. Host only.

#ifndef RYZENTOSH_GPU_LINUX_CAPTURE_H
#define RYZENTOSH_GPU_LINUX_CAPTURE_H

#include "../../src/framebuffer/edid/ModeList.h"

#include <memory>
#include <string>
#include <vector>

namespace capture {

struct LinuxMode { // one line of modetest's mode list
    uint32_t clockKHz;
    uint16_t hActive, hSyncStart, hSyncEnd, hTotal;
    uint16_t vActive, vSyncStart, vSyncEnd, vTotal;
    bool hPositive, vPositive;
    bool preferred;
    std::string text; // "2560x1440 239.97"
};

struct LinuxLink { // the link the driver used for one mode, or for one row of the feature matrix
    std::string mode; // "2560x1440@239.97"
    bool vrr = false;
    bool hdr = false;
    bool isDp = false;
    int dpLanes = 0;
    int dpRate = 0;
    bool dsc = false;
    bool tmdsScrambled = false;
    int frlRate = 0; // SCDC FRL_Rate code
    std::string check;
};

std::vector<uint8_t> readFile(const std::string &path);
std::vector<std::string> readLines(const std::string &path);
std::vector<LinuxMode> readModes(const std::string &path);
std::vector<LinuxLink> readTestedModes(const std::string &path); // modes-tested.csv
std::vector<LinuxLink> readMatrix(const std::string &path);      // matrix/matrix.csv

bool same(const LinuxMode &linux, const rgpu::Timing &ours);
std::string describe(const rgpu::Timing &t); // "1920x1080@119.88"

// Our builder run with Linux's two rules that differ from ours: it adds the 1000/1001 partner of every timing that
// equals a CTA-861 format, and its DMT table gives 0x52 (1920x1080@60) negative sync polarities.
std::unique_ptr<rgpu::ModeList> buildWithLinuxRules(const rgpu::DisplayInfo &info);

struct Comparison {
    int identical = 0;
    bool sameOrder = false;
    std::vector<std::string> onlyLinux;
    std::vector<std::string> onlyOurs;
    bool exact() const { return onlyLinux.empty() && onlyOurs.empty(); }
};
Comparison compare(const std::vector<LinuxMode> &linux, const rgpu::ModeList &ours);

} // namespace capture

#endif
