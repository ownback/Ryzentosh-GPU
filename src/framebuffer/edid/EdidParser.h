// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) 2026 ownback and the Ryzentosh contributors.
//
// EDID 1.3/1.4 parser with CTA-861 and DisplayID 1.x/2.x extensions.

#ifndef RYZENTOSH_GPU_EDID_PARSER_H
#define RYZENTOSH_GPU_EDID_PARSER_H

#include "EdidTypes.h"

namespace rgpu {

constexpr size_t kEdidBlockSize = 128;
constexpr size_t kMaxEdidBlocks = 256;

enum class EdidError : uint8_t {
    None,
    TooShort,    // less than one block
    BadHeader,   // not an EDID
    BadChecksum, // base block checksum
    Unsupported, // EDID 2.x
};

enum ParseOptions : uint32_t {
    kParseDefault = 0,
    kAllowBadBaseChecksum = 1u << 0, // recovery path only; the caller must have retried the read first
};

// Parses as much as it can. Damaged or missing extensions are skipped and reported in info->warnings. *info is
// overwritten completely. The input is untrusted: every read is bounds-checked.
EdidError parseEdid(const uint8_t *bytes, size_t length, uint32_t options, DisplayInfo *info);

// How many 128-byte blocks to read, from the base block and, when it's already there, the first extension block:
// HDMI 2.1 displays may override the count in an HF-EEODB (HDMI Forum EDID Extension Override data block).
size_t edidBlocksToRead(const uint8_t *bytes, size_t length);

bool edidBlockChecksumOk(const uint8_t *block);

} // namespace rgpu

#endif
